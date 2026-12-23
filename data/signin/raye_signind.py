"""raye-signind: the root side of PIN sign-in and recovery by security
questions. systemd starts one short process per connection (Accept=yes):
one JSON request line in, one JSON answer line out. The caller is known by
SO_PEERCRED, never by what it says.

Who may ask:
  verify-pin                      root (sddm-helper) or the person
  status, recover                 root, the person, or the greeter (sddm)
  set-pin, clear-pin, set-questions   the person (with their password) or root
"""
import contextlib
import fcntl
import hmac
import json
import os
import re
import subprocess
import sys

# python3 -I leaves the script's own (root-owned) folder out of sys.path
sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import raye_signin as core  # noqa: E402

QUESTIONS = ("pet", "city", "teacher", "street", "friend", "food", "car", "school")
NAME = re.compile(r"^[a-z_][a-z0-9_-]{0,31}$")
FIRST_PERSON_UID = 1000
MAX_REQUEST = 8192
NO = {"ok": False}

PIN_LIMITS = dict(free=5, delays=[30, 60, 300, 900, 3600], suspend_after=15)
# Answers can set a password, which for an administrator is root: few
# tries, long waits, and after 9 wrong ones the questions stop working until
# they are set again in Settings (which needs the password).
ANSWER_LIMITS = dict(free=3, delays=[300, 3600, 86400], suspend_after=9)
PASSWORD_LIMITS = dict(free=5, delays=[30, 60, 300, 900], suspend_after=10**9)


HINT_FOLDER = "/var/lib/AccountsService/users"
HINT_LENGTH = 120  # as Setup cuts it


def password_hint(user, folder=HINT_FOLDER):
    """The hint Setup saved for the sign-in screen, "" when there is none.
    AccountsService keeps it in a file only root reads."""
    try:
        with open(os.path.join(folder, user), encoding="utf-8") as f:
            lines = f.read(65536).splitlines()
    except (OSError, UnicodeDecodeError):
        return ""
    group = ""
    for line in lines:
        if line.startswith("["):
            group = line.strip()
        elif group == "[User]" and line.startswith("PasswordHint="):
            text = re.sub(r"\\(.)", lambda m: {"s": " ", "n": " ", "t": " ", "r": " ", "\\": "\\"}.get(m[1], m[0]), line.split("=", 1)[1])
            return " ".join("".join(c if c.isprintable() else " " for c in text).split())[:HINT_LENGTH]
    return ""


def _bad_password(secret):
    return not secret or any(c in secret for c in "\n\r\x00")


class Service:
    def __init__(self, state_dir, uid_of, check_password, set_password,
                 greeter_uids=(), cost=core.DEFAULT, now=None, account_locked=lambda user: False,
                 disk_encrypted=lambda: False, hint_of=lambda user: "",
                 password_mark=lambda user: ""):
        self.state_dir = os.fspath(state_dir)
        self.uid_of, self.check_password, self.set_password = uid_of, check_password, set_password
        self.account_locked = account_locked
        self.disk_encrypted = disk_encrypted
        self.hint_of, self.password_mark = hint_of, password_mark
        self.greeter_uids, self.cost = set(greeter_uids), cost
        self.now = now or __import__("time").time

    # -- files ------------------------------------------------------------
    def _dir(self, uid):
        path = os.path.join(self.state_dir, str(uid))
        os.makedirs(path, mode=0o700, exist_ok=True)
        os.chmod(path, 0o700)
        return path

    def _claim(self, uid, user):
        """The folder belongs to the person by name AND uid. A folder left by
        someone whose uid was given to a new account is emptied."""
        folder = self._dir(uid)
        owner = os.path.join(folder, "owner")
        try:
            with open(owner, encoding="utf-8") as f:
                if f.read().strip() == user:
                    return
        except (FileNotFoundError, UnicodeDecodeError):
            pass
        for name in ("pin", "questions", "limits.json", "hint-for"):
            with contextlib.suppress(FileNotFoundError):
                os.unlink(os.path.join(folder, name))
        core.write_private(owner, user + "\n")

    def _read(self, uid, name):
        try:
            with open(os.path.join(self._dir(uid), name), encoding="utf-8") as f:
                return f.read()
        except (FileNotFoundError, UnicodeDecodeError):
            return None

    def _limiter(self, uid, limits):
        return core.Limiter(os.path.join(self._dir(uid), "limits.json"), now=self.now, **limits)

    def _questions(self, uid):
        try:
            q = json.loads(self._read(uid, "questions") or "")
            if isinstance(q, dict) and isinstance(q.get("ids"), list) and isinstance(q.get("verifier"), str):
                return q
        except ValueError:
            pass
        return None

    # -- requests ---------------------------------------------------------
    def handle_bytes(self, caller, data):
        try:
            req = json.loads(data[:MAX_REQUEST].decode("utf-8"))
        except (UnicodeDecodeError, ValueError):
            return NO
        return self.handle(caller, req) if isinstance(req, dict) else NO

    def handle(self, caller, req):
        user = req.get("user")
        if not isinstance(user, str) or not NAME.fullmatch(user):
            return NO
        uid = self.uid_of(user)
        if not isinstance(uid, int) or uid < FIRST_PERSON_UID:
            return NO
        op = req.get("op")
        own = caller in (0, uid)
        allowed = {
            "verify-pin": own,
            "status": own or caller in self.greeter_uids,
            "recover": own or caller in self.greeter_uids,
            "set-pin": own, "clear-pin": own, "set-questions": own,
        }
        if not allowed.get(op, False):
            return NO
        try:
            with self._locked(uid):
                self._claim(uid, user)
                return getattr(self, "op_" + op.replace("-", "_"))(uid, user, req)
        except OSError:
            # cannot save a try (full disk...): no check, a plain no; the
            # password path in PAM is not affected
            return NO

    @contextlib.contextmanager
    def _locked(self, uid):
        fd = os.open(os.path.join(self._dir(uid), ".lock"), os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX)
            yield
        finally:
            os.close(fd)

    def op_verify_pin(self, uid, user, req):
        pin = req.get("pin")
        stored = self._read(uid, "pin")
        if not isinstance(pin, str) or core.pin_problem(pin) in ("length", "digits") or not stored:
            return NO
        lim = self._limiter(uid, PIN_LIMITS)
        if lim.wait("pin") or lim.suspended("pin"):
            core.verify_secret(stored, "")  # same time as a real check
            return NO
        before = lim.failed("pin")  # saved first: no saving, no check
        if core.verify_secret(stored.strip(), pin):
            lim.succeeded("pin")
            return {"ok": True}
        # Digits that are the person's password: PAM signs them in with it
        # right after this "no", so it is not a wrong PIN.
        if self.check_password(user, pin):
            lim.forgive("pin", before)
        return NO

    def op_status(self, uid, user, req):
        q = self._questions(uid)
        lim = self._limiter(uid, ANSWER_LIMITS)
        return {"ok": True, "pin": bool(self._read(uid, "pin")),
                "questions": list(q["ids"]) if q else [],
                "wait": lim.wait("answers"),
                "blocked": lim.suspended("answers"),
                "encrypted": bool(self.disk_encrypted()),
                "hint": self._hint(uid, user)}

    def _hint(self, uid, user):
        """The hint, until the password it was written for is changed, here
        or with any other program."""
        try:
            hint = self.hint_of(user)
            if not hint:
                return ""
            mark, seen = self.password_mark(user), self._read(uid, "hint-for")
            if not seen:
                core.write_private(os.path.join(self._dir(uid), "hint-for"), mark)
            return hint if not seen or seen.strip() == mark else ""
        except OSError:
            return ""  # the rest of the answer does not wait for a hint

    def op_recover(self, uid, user, req):
        kind, secret, answers = req.get("kind"), req.get("secret"), req.get("answers")
        if kind not in ("pin", "password") or not isinstance(secret, str) or not isinstance(answers, list):
            return NO
        if kind == "pin" and core.pin_problem(secret):
            return {"ok": False, "error": core.pin_problem(secret)}
        if kind == "password" and _bad_password(secret):
            return {"ok": False, "error": "password-rule"}
        if kind == "password" and self.account_locked(user):
            return NO
        lim = self._limiter(uid, ANSWER_LIMITS)
        if lim.suspended("answers"):
            return NO
        if lim.wait("answers"):
            return {"ok": False, "error": "wait", "wait": lim.wait("answers")}
        q = self._questions(uid)
        texts = [a if isinstance(a, str) else "" for a in answers]
        before = lim.failed("answers")  # saved first: no saving, no check
        if not q or not core.verify_answers(q["verifier"], texts):
            return {"ok": False, "error": "answers", "wait": lim.wait("answers")}
        if kind == "pin":
            core.write_private(os.path.join(self._dir(uid), "pin"), core.hash_secret(secret, self.cost))
        else:
            try:
                self.set_password(user, secret)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                # the system's own password rules said no: not a wrong answer
                lim.forgive("answers", before)
                return {"ok": False, "error": "password-rule"}
        lim.succeeded("answers")
        lim.succeeded("pin")
        return {"ok": True}

    def _password_ok(self, uid, user, req):
        lim = self._limiter(uid, PASSWORD_LIMITS)
        password = req.get("password")
        if lim.wait("password") or not isinstance(password, str):
            return False
        lim.failed("password")  # saved first: no saving, no check
        if not self.check_password(user, password):
            return False
        lim.succeeded("password")
        return True

    def op_set_pin(self, uid, user, req):
        if not self._password_ok(uid, user, req):
            return {"ok": False, "error": "password"}
        pin = req.get("pin")
        problem = core.pin_problem(pin) if isinstance(pin, str) else "digits"
        if problem:
            return {"ok": False, "error": problem}
        core.write_private(os.path.join(self._dir(uid), "pin"), core.hash_secret(pin, self.cost))
        self._limiter(uid, PIN_LIMITS).succeeded("pin")
        return {"ok": True}

    def op_clear_pin(self, uid, user, req):
        if not self._password_ok(uid, user, req):
            return {"ok": False, "error": "password"}
        with contextlib.suppress(FileNotFoundError):
            os.unlink(os.path.join(self._dir(uid), "pin"))
        return {"ok": True}

    def op_set_questions(self, uid, user, req):
        if not self._password_ok(uid, user, req):
            return {"ok": False, "error": "password"}
        ids = req.get("ids")
        if not isinstance(ids, list) or len(ids) != core.ANSWER_COUNT or len(set(ids)) != len(ids) \
                or not all(i in QUESTIONS for i in ids):
            return {"ok": False, "error": "questions"}
        if "verifier" in req:
            verifier = req["verifier"]
            if not core.acceptable_hash(verifier):
                return {"ok": False, "error": "questions"}
        else:
            answers = req.get("answers")
            try:
                verifier = core.hash_answers([a if isinstance(a, str) else "" for a in answers or []], self.cost)
            except ValueError:
                return {"ok": False, "error": "answers"}
        core.write_private(os.path.join(self._dir(uid), "questions"), json.dumps({"ids": ids, "verifier": verifier}))
        self._limiter(uid, ANSWER_LIMITS).succeeded("answers")
        # the caller typed the password: the same hash goes to their Raye account
        return {"ok": True, "verifier": verifier}


# -- the real system ------------------------------------------------------
def system_uid(user):
    import pwd
    try:
        return pwd.getpwnam(user).pw_uid
    except KeyError:
        return None


def system_password_mark(user, shadow="/etc/shadow"):
    """Changes when the password does, and tells nothing about it."""
    import hashlib
    with open(shadow, encoding="utf-8") as f:
        for line in f:
            parts = line.rstrip("\n").split(":")
            if parts[0] == user and len(parts) > 1:
                return hashlib.sha256(parts[1].encode("utf-8")).hexdigest()
    return "none"


def system_check_password(user, password, shadow="/etc/shadow"):
    import ctypes
    import ctypes.util
    stored = None
    with open(shadow, encoding="utf-8") as f:
        for line in f:
            parts = line.rstrip("\n").split(":")
            if parts[0] == user and len(parts) > 1:
                stored = parts[1]
                break
    if not stored or stored[0] in "!*":
        return False
    lib = ctypes.CDLL(ctypes.util.find_library("crypt") or "libcrypt.so.1")
    lib.crypt.restype = ctypes.c_char_p
    lib.crypt.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
    out = lib.crypt(password.encode("utf-8"), stored.encode("utf-8"))
    return bool(out) and hmac.compare_digest(out, stored.encode("utf-8"))


def system_account_locked(user, shadow="/etc/shadow"):
    """passwd -l / usermod -L / no password at all: the questions never
    unlock what an administrator locked."""
    with open(shadow, encoding="utf-8") as f:
        for line in f:
            parts = line.rstrip("\n").split(":")
            if parts[0] == user and len(parts) > 1:
                return not parts[1] or parts[1][0] in "!*"
    return True


def system_set_password(user, password):
    import subprocess
    subprocess.run(["chpasswd"], input=f"{user}:{password}\n".encode("utf-8"), check=True, timeout=30)


def system_disk_encrypted(crypttab="/etc/crypttab"):
    """A volume opened at startup with a password or key; swap with a
    throwaway key does not count."""
    try:
        with open(crypttab, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        return False
    for line in lines:
        fields = line.split()
        if len(fields) >= 2 and not fields[0].startswith("#"):
            options = fields[3].split(",") if len(fields) > 3 else []
            if "swap" not in options:
                return True
    return False


def main():
    import pwd
    import socket
    import struct
    import time
    sock = socket.socket(fileno=os.dup(0))
    deadline = time.monotonic() + 5  # the whole request, however it trickles in
    pid, caller, gid = struct.unpack("3i", sock.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, struct.calcsize("3i")))
    data = b""
    with contextlib.suppress(OSError):
        while len(data) < MAX_REQUEST and not data.endswith(b"\n"):
            left = deadline - time.monotonic()
            if left <= 0:
                break
            sock.settimeout(left)
            chunk = sock.recv(MAX_REQUEST)
            if not chunk:
                break
            data += chunk
    greeters = set()
    with contextlib.suppress(KeyError):
        greeters.add(pwd.getpwnam("sddm").pw_uid)
    svc = Service("/var/lib/raye-signin", system_uid, system_check_password, system_set_password, greeters,
                  account_locked=system_account_locked, disk_encrypted=system_disk_encrypted,
                  hint_of=password_hint, password_mark=system_password_mark)
    sock.settimeout(30)
    try:
        answer = svc.handle_bytes(caller, data)
    except Exception as e:  # never a trace with secrets in it
        print(f"raye-signind: request failed ({type(e).__name__})", file=sys.stderr)
        answer = NO
    sock.sendall(json.dumps(answer).encode("utf-8") + b"\n")
    return 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        core.normalize_answer("ok")
        sys.exit(0)
    sys.exit(main())
