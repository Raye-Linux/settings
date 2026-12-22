"""Raye sign-in core: PIN rules, security-answer normalization, argon2id
hashes (libargon2 through ctypes) and per-user attempt limits.

Used by raye-signind (root) and by the installer job. Nothing here ever
logs or stores a PIN or an answer in clear.
"""
import ctypes
import ctypes.util
import json
import math
import os
import re
import secrets
import time
import unicodedata
from dataclasses import dataclass

PIN_MIN = 4
PIN_MAX = 12
ANSWER_COUNT = 3
SEPARATOR = "\x1f"
# A hash from elsewhere (the account server) is checked only within these.
MAX_MEMORY_KIB = 256 * 1024
MAX_TIME = 10
MAX_LANES = 4
_PHC = re.compile(r"^\$argon2id\$v=19\$m=(\d+),t=(\d+),p=(\d+)\$[A-Za-z0-9+/]{11,}\$[A-Za-z0-9+/]{16,}$")


@dataclass(frozen=True)
class Cost:
    memory_kib: int = 64 * 1024
    time: int = 3
    lanes: int = 1


DEFAULT = Cost()


def _lib():
    path = os.environ.get("RAYE_ARGON2_LIB") or ctypes.util.find_library("argon2") or "libargon2.so.1"
    lib = ctypes.CDLL(path)
    lib.argon2id_hash_encoded.argtypes = [
        ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32,
        ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t,
        ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t]
    lib.argon2id_verify.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_size_t]
    return lib


def normalize_answer(text):
    """Lowercase, no accents or marks, letters and digits only, one space
    between words. The account server does exactly the same."""
    decomposed = unicodedata.normalize("NFKD", str(text).lower())
    kept = []
    for ch in decomposed:
        if unicodedata.category(ch).startswith("M"):
            continue
        kept.append(ch if ch.isalnum() else " ")
    return " ".join("".join(kept).split())


def pin_problem(pin):
    """None for a usable PIN, else "length", "digits" or "simple"."""
    pin = str(pin)
    if not PIN_MIN <= len(pin) <= PIN_MAX:
        return "length"
    if not all("0" <= c <= "9" for c in pin):
        return "digits"
    steps = {int(b) - int(a) for a, b in zip(pin, pin[1:])}
    if steps in ({0}, {1}, {-1}):
        return "simple"
    return None


def hash_secret(secret, cost=DEFAULT):
    data = str(secret).encode("utf-8")
    salt = secrets.token_bytes(16)
    out = ctypes.create_string_buffer(256)
    rc = _lib().argon2id_hash_encoded(cost.time, cost.memory_kib, cost.lanes,
                                      data, len(data), salt, len(salt), 32, out, len(out))
    if rc != 0:
        raise RuntimeError(f"argon2id failed ({rc})")
    return out.value.decode("ascii")


def acceptable_hash(encoded):
    m = _PHC.match(encoded or "") if isinstance(encoded, str) else None
    if not m:
        return False
    mem, t, p = (int(x) for x in m.groups())
    return 8 <= mem <= MAX_MEMORY_KIB and 1 <= t <= MAX_TIME and 1 <= p <= MAX_LANES


def verify_secret(encoded, secret):
    if not acceptable_hash(encoded):
        return False
    data = str(secret).encode("utf-8")
    return _lib().argon2id_verify(encoded.encode("ascii"), data, len(data)) == 0


def _joined(answers):
    if len(answers) != ANSWER_COUNT:
        return None
    norm = [normalize_answer(a) for a in answers]
    return SEPARATOR.join(norm) if all(norm) else None


def hash_answers(answers, cost=DEFAULT):
    joined = _joined(list(answers))
    if joined is None:
        raise ValueError("three non-empty answers are needed")
    return hash_secret(joined, cost)


def _without_last_letter(answer):
    text = unicodedata.normalize("NFC", str(answer))
    while text and not normalize_answer(text[-1]):
        text = text[:-1]
    return text[:-1]


def verify_answers(encoded, answers):
    """Setup of Raye 3.0 saved the answer typed last without its last letter,
    so that is right too, for one of the three. The saved hash stays as it is:
    which of the two is misspelled is not known here."""
    answers = list(answers)
    tries = [answers] + [
        [_without_last_letter(a) if i == cut else a for i, a in enumerate(answers)]
        for cut in range(ANSWER_COUNT)]
    joined = [_joined(t) for t in tries]
    # Same work either way, so the time does not tell what was right.
    results = [verify_secret(encoded, j if j is not None else SEPARATOR) for j in joined]
    return any(ok and j is not None for ok, j in zip(results, joined))


def write_private(path, text):
    """Atomic write, mode 0600, never through a symlink."""
    import tempfile
    path = os.fspath(path)
    fd, tmp = tempfile.mkstemp(prefix=os.path.basename(path) + ".", suffix=".tmp", dir=os.path.dirname(path) or ".")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(text)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    except BaseException:
        try:
            os.unlink(tmp)
        except FileNotFoundError:
            pass
        raise


class Limiter:
    """Failed tries per kind ("pin", "answers"): `free` tries, then growing
    waits, then suspended until succeeded(). A state file that cannot be
    read counts as locked, never as open."""

    def __init__(self, path, free, delays, suspend_after, now=time.time):
        self.path, self.free, self.delays = path, free, list(delays)
        self.suspend_after, self.now = suspend_after, now
        self.broken = False
        try:
            with open(path, encoding="utf-8") as f:
                self.state = json.load(f)
            if not isinstance(self.state, dict):
                raise ValueError
        except FileNotFoundError:
            self.state = {}
        except (OSError, ValueError):
            self.state, self.broken = {}, True

    def _entry(self, kind):
        e = self.state.get(kind)
        return e if isinstance(e, dict) else {"fails": 0, "until": 0}

    def suspended(self, kind):
        return self.broken or int(self._entry(kind).get("fails", 0)) >= self.suspend_after

    def wait(self, kind):
        if self.broken:
            return self.delays[-1]
        left = float(self._entry(kind).get("until", 0)) - self.now()
        return max(0, math.ceil(left))

    def _save(self):
        self.broken = False
        write_private(self.path, json.dumps(self.state))

    def failed(self, kind):
        """Count a failure and save it. Callers count BEFORE checking, so a
        failure that cannot be saved (full disk) means no check at all.
        Returns what was there before, for forgive()."""
        before = dict(self._entry(kind))
        e = before
        fails = int(e.get("fails", 0)) + 1
        until = 0
        if fails >= self.free:
            until = self.now() + self.delays[min(fails - self.free, len(self.delays) - 1)]
        self.state[kind] = {"fails": fails, "until": until}
        self._save()
        return before

    def forgive(self, kind, before):
        """Undo a failure counted ahead of a check that turned out right."""
        if before.get("fails"):
            self.state[kind] = before
        else:
            self.state.pop(kind, None)
        self._save()

    def succeeded(self, kind):
        self.state.pop(kind, None)
        self._save()
