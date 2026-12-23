"""raye-signind requests: who may ask what, PIN sign-in, recovery by questions."""
import pathlib
import sys

import pytest

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "signin"
sys.path.insert(0, str(DATA))
import raye_signin as core  # noqa: E402
import raye_signind as d  # noqa: E402

FAST = core.Cost(memory_kib=1024, time=1)
USERS = {"ana": 1000, "bob": 1001, "sddm": 120, "root": 0}


class World:
    def __init__(self, tmp):
        self.clock = 1000.0
        self.passwords = {"ana": "correct horse", "bob": "hunter22"}
        self.changed = []
        self.svc = d.Service(state_dir=tmp, cost=FAST, now=lambda: self.clock,
                             uid_of=USERS.get, greeter_uids={120},
                             check_password=lambda u, p: self.passwords.get(u) == p,
                             set_password=lambda u, p: self.changed.append((u, p)))

    def ask(self, uid, **req):
        return self.svc.handle(uid, req)


@pytest.fixture
def w(tmp_path):
    return World(tmp_path)


def setup_ana(w):
    assert w.ask(1000, op="set-pin", user="ana", password="correct horse", pin="482916")["ok"]
    assert w.ask(1000, op="set-questions", user="ana", password="correct horse",
                 ids=["pet", "city", "teacher"], answers=["Rex", "Montréal", "Mme Roy"])["ok"]


def test_pin_signs_in_and_files_are_root_only(w, tmp_path):
    setup_ana(w)
    assert w.ask(0, op="verify-pin", user="ana", pin="482916") == {"ok": True}
    assert w.ask(1000, op="verify-pin", user="ana", pin="482916") == {"ok": True}
    for f in (tmp_path / "1000").iterdir():
        assert f.stat().st_mode & 0o077 == 0
    assert (tmp_path / "1000").stat().st_mode & 0o077 == 0
    assert "482916" not in (tmp_path / "1000" / "pin").read_text()


def test_nobody_checks_or_changes_someone_elses_pin(w):
    setup_ana(w)
    assert w.ask(1001, op="verify-pin", user="ana", pin="482916")["ok"] is False
    assert w.ask(120, op="set-pin", user="ana", password="correct horse", pin="777123")["ok"] is False
    assert w.ask(1001, op="clear-pin", user="ana", password="correct horse")["ok"] is False


def test_setting_a_pin_needs_the_password_and_a_good_pin(w):
    assert w.ask(1000, op="set-pin", user="ana", password="nope", pin="482916") == {"ok": False, "error": "password"}
    assert w.ask(1000, op="set-pin", user="ana", password="correct horse", pin="1234") == {"ok": False, "error": "simple"}


def test_wrong_pins_lock_the_pin_then_the_password_unlocks_it(w):
    setup_ana(w)
    for _ in range(5):
        assert w.ask(0, op="verify-pin", user="ana", pin="000111")["ok"] is False
    assert w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"] is False  # waiting: same answer
    w.clock += 31
    assert w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"] is True


def test_status_tells_the_greeter_only_what_it_shows(w):
    setup_ana(w)
    st = w.ask(120, op="status", user="ana")
    assert st == {"ok": True, "pin": True, "questions": ["pet", "city", "teacher"], "wait": 0,
                  "blocked": False, "encrypted": False, "hint": ""}
    assert w.ask(1001, op="status", user="ana")["ok"] is False
    assert w.ask(120, op="status", user="root")["ok"] is False


def test_the_hint_of_setup_reaches_the_greeter(w, tmp_path):
    w.svc.hint_of = lambda user: d.password_hint(user, tmp_path)
    (tmp_path / "ana").write_text("[Other]\nPasswordHint=no\n\n[User]\nLanguage=fr\nPasswordHint=le chien\\sde \\\\ tante\n")
    assert w.ask(120, op="status", user="ana")["hint"] == "le chien de \\ tante"
    assert "hint" not in w.ask(1001, op="status", user="ana")  # nobody else's
    (tmp_path / "ana").write_text("[User]\nPasswordHint=" + "x" * 500 + "\n")
    assert len(w.ask(120, op="status", user="ana")["hint"]) == d.HINT_LENGTH
    for broken in (b"[User]\nLanguage=fr\n", b"\xff\xfe", b""):
        (tmp_path / "ana").write_bytes(broken)
        assert w.ask(120, op="status", user="ana")["hint"] == ""
    assert w.ask(1001, op="status", user="bob")["hint"] == ""


def test_a_hint_keeps_a_backslash_setup_did_not_double(w, tmp_path):
    (tmp_path / "ana").write_text("[User]\nPasswordHint=C:\\dog\n")
    assert d.password_hint("ana", tmp_path) == "C:\\dog"


def test_the_hint_goes_with_the_password_it_was_for(w, tmp_path):
    shadow = tmp_path / "shadow"
    w.svc.hint_of = lambda user: "the dog"
    w.svc.password_mark = lambda user: d.system_password_mark(user, shadow)
    ask = lambda: w.ask(120, op="status", user="ana")["hint"]
    shadow.write_text("root:*:1::\nana:$y$one:1::\n")
    assert ask() == "the dog"
    shadow.write_text("root:*:1::\nana:$y$one:2::\n")
    assert ask() == "the dog"
    shadow.write_text("root:*:1::\nana:$y$two:2::\n")
    assert ask() == ""
    shadow.unlink()
    answer = w.ask(120, op="status", user="ana")
    assert answer["ok"] is True and answer["hint"] == ""


def test_a_new_account_with_an_old_uid_keeps_its_own_hint(w):
    w.svc.hint_of, w.svc.password_mark = lambda user: "the dog", lambda user: user
    assert w.ask(1000, op="status", user="ana")["hint"] == "the dog"
    w.svc.uid_of = {"eve": 1000}.get
    assert w.ask(1000, op="status", user="eve")["hint"] == "the dog"


def test_recovery_sets_a_new_pin_with_the_right_answers(w):
    setup_ana(w)
    r = w.ask(120, op="recover", user="ana", answers=["rex", "MONTREAL", "mme roy"], kind="pin", secret="530217")
    assert r == {"ok": True}
    assert w.ask(0, op="verify-pin", user="ana", pin="530217")["ok"]
    assert not w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"]


def test_recovery_can_set_a_new_password_through_the_system(w):
    setup_ana(w)
    r = w.ask(1000, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="password", secret="new pass 1")
    assert r == {"ok": True} and w.changed == [("ana", "new pass 1")]


def test_wrong_answers_wait_longer_each_time_and_say_nothing_more(w):
    setup_ana(w)
    bad = dict(op="recover", user="ana", answers=["x", "y", "z"], kind="pin", secret="530217")
    for _ in range(3):
        assert w.ask(120, **bad) == {"ok": False, "error": "answers", "wait": w.ask(120, op="status", user="ana")["wait"]}
    assert w.ask(120, op="status", user="ana")["wait"] == 300
    good = dict(bad, answers=["rex", "montreal", "mme roy"])
    assert w.ask(120, **good) == {"ok": False, "error": "wait", "wait": 300}
    w.clock += 300
    assert w.ask(120, **good) == {"ok": True}


@pytest.mark.parametrize("secret", ["", "a\nb", "x\x00y"])
def test_odd_new_passwords_are_refused(w, secret):
    setup_ana(w)
    r = w.ask(120, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="password", secret=secret)
    assert r == {"ok": False, "error": "password-rule"} and w.changed == []


def test_questions_must_be_three_different_known_ones(w):
    for ids in (["pet", "pet", "city"], ["pet", "city"], ["pet", "city", "nope"]):
        r = w.ask(1000, op="set-questions", user="ana", password="correct horse", ids=ids, answers=["a", "b", "c"])
        assert r == {"ok": False, "error": "questions"}


def test_a_verifier_from_the_account_is_kept_as_is(w):
    v = core.hash_answers(["Rex", "Montréal", "Mme Roy"], FAST)
    assert w.ask(1000, op="set-questions", user="ana", password="correct horse",
                 ids=["pet", "city", "teacher"], verifier=v)["ok"]
    assert w.ask(120, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="pin", secret="530217")["ok"]


def test_saving_questions_gives_their_hash_to_the_person_who_typed_the_password(w):
    ids, answers = ["pet", "city", "school"], ["Rex", "Laval", "Ste-Marie"]
    r = w.ask(1000, op="set-questions", user="ana", password="correct horse", ids=ids, answers=answers)
    assert r["ok"] and core.verify_answers(r["verifier"], answers)
    # never without the password, and no other question of the service gives it
    bad = w.ask(1000, op="set-questions", user="ana", password="wrong", ids=ids, answers=answers)
    assert not bad["ok"] and "verifier" not in bad
    assert "verifier" not in w.ask(1000, op="status", user="ana")


def test_unknown_ops_users_and_garbage_are_refused(w):
    assert w.ask(0, op="rm-rf", user="ana")["ok"] is False
    assert w.ask(0, op="verify-pin", user="nobody", pin="482916")["ok"] is False
    assert w.ask(0, op="verify-pin", user="../etc", pin="482916")["ok"] is False
    assert w.svc.handle_bytes(0, b"\xff not json")["ok"] is False


def test_a_numeric_password_typed_at_sign_in_never_counts_against_the_pin(w):
    setup_ana(w)
    w.passwords["ana"] = "20481024"
    for _ in range(8):
        assert w.ask(0, op="verify-pin", user="ana", pin="20481024")["ok"] is False
    assert w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"] is True


def test_the_question_ids_match_the_shared_catalog():
    import json
    catalog = json.loads((DATA / "questions.json").read_text(encoding="utf-8"))["questions"]
    assert tuple(q["id"] for q in catalog) == d.QUESTIONS
    assert all(q["en"].endswith("?") and q["fr"].endswith("?") for q in catalog)


def test_a_device_made_verifier_from_the_server_format_is_accepted():
    v = "$argon2id$v=19$m=65536,t=3,p=1$" + "c2FsdHNhbHRzYWx0c2FsdA" + "$" + "A" * 43
    assert core.acceptable_hash(v)


# -- security review fixes ---------------------------------------------------
def test_a_recycled_uid_does_not_inherit_the_old_persons_pin_or_questions(w, tmp_path):
    setup_ana(w)
    USERS_BOB = dict(USERS, bob=1000)
    USERS_BOB.pop("ana")
    w.svc.uid_of = USERS_BOB.get
    assert w.ask(0, op="verify-pin", user="bob", pin="482916")["ok"] is False
    st = w.ask(120, op="status", user="bob")
    assert st["pin"] is False and st["questions"] == []
    r = w.ask(120, op="recover", user="bob", answers=["rex", "montreal", "mme roy"], kind="password", secret="x1")
    assert r["ok"] is False and w.changed == []


def test_a_failure_is_saved_before_the_check_so_a_full_disk_cannot_lift_the_limit(w, monkeypatch):
    setup_ana(w)
    def disk_full(*a, **k):
        raise OSError(28, "No space left on device")
    monkeypatch.setattr(core, "write_private", disk_full)
    assert w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"] is False
    r = w.ask(120, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="pin", secret="530217")
    assert r["ok"] is False


def test_a_leftover_temporary_file_does_not_block_saving(w, tmp_path):
    setup_ana(w)
    import os
    (tmp_path / "1000" / f"limits.json.{os.getpid()}.tmp").write_text("old")
    assert w.ask(0, op="verify-pin", user="ana", pin="000111")["ok"] is False
    assert w.ask(0, op="verify-pin", user="ana", pin="482916")["ok"] is True


def test_answers_setup_cut_short_work_as_one_try_and_the_saved_ones_stay(w):
    cut = core.hash_answers(["Rex", "Montréal", "Mme Ro"], FAST)
    assert w.ask(1000, op="set-questions", user="ana", password="correct horse", ids=["pet", "city", "teacher"], verifier=cut)["ok"]
    good = dict(op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="pin", secret="530217")
    assert w.ask(120, **dict(good, answers=["rex", "montreal", "mme ray"]))["error"] == "answers"
    assert w.ask(120, **good)["ok"]
    assert w.ask(120, op="status", user="ana")["wait"] == 0
    assert w.ask(120, **good)["ok"]


def test_a_letter_too_many_never_replaces_the_right_answers(w):
    setup_ana(w)
    typo = dict(op="recover", user="ana", answers=["rex", "montreal", "mme royy"], kind="pin", secret="530217")
    assert w.ask(120, **typo)["ok"]
    assert w.ask(120, **dict(typo, answers=["rex", "montreal", "mme roy"]))["ok"]


def test_questions_stop_working_after_too_many_wrong_answers(w):
    setup_ana(w)
    bad = dict(op="recover", user="ana", answers=["x", "y", "z"], kind="pin", secret="530217")
    for _ in range(d.ANSWER_LIMITS["suspend_after"]):
        w.ask(120, **bad)
        w.clock += 10**6
    good = dict(bad, answers=["rex", "montreal", "mme roy"])
    assert w.ask(120, **good)["ok"] is False
    # setting them again in Settings (with the password) starts over
    assert w.ask(1000, op="set-questions", user="ana", password="correct horse",
                 ids=["pet", "city", "teacher"], answers=["Rex", "Montréal", "Mme Roy"])["ok"]
    assert w.ask(120, **good)["ok"] is True


def test_a_locked_account_is_not_unlocked_by_the_questions(w):
    setup_ana(w)
    w.svc.account_locked = lambda user: True
    r = w.ask(120, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="password", secret="new pass 1")
    assert r["ok"] is False and w.changed == []


def test_a_password_the_system_refuses_is_said_and_costs_nothing(w):
    import subprocess
    setup_ana(w)
    def refuse(user, password):
        raise subprocess.CalledProcessError(1, "chpasswd")
    w.svc.set_password = refuse
    good = dict(op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="password", secret="a")
    for _ in range(5):
        assert w.ask(120, **good) == {"ok": False, "error": "password-rule"}
    assert w.ask(120, op="status", user="ana")["wait"] == 0


def test_a_name_with_a_trailing_newline_is_refused(w):
    setup_ana(w)
    assert w.ask(0, op="verify-pin", user="ana\n", pin="482916")["ok"] is False


def _close_the_questions(w):
    for _ in range(9):
        w.ask(120, op="recover", user="ana", answers=["a", "b", "c"], kind="pin", secret="530217")
        w.clock += 90000


def test_a_restart_or_a_moved_clock_gives_no_new_tries(w, tmp_path):
    setup_ana(w)
    _close_the_questions(w)
    again = World(tmp_path)
    again.clock = w.clock + 10**9
    r = again.ask(120, op="recover", user="ana", answers=["rex", "montreal", "mme roy"], kind="pin", secret="530217")
    assert r == {"ok": False}


def test_status_says_when_the_questions_are_closed(w):
    setup_ana(w)
    assert w.ask(120, op="status", user="ana")["blocked"] is False
    _close_the_questions(w)
    assert w.ask(120, op="status", user="ana")["blocked"] is True


def test_status_says_when_the_disk_is_encrypted(w):
    setup_ana(w)
    w.svc.disk_encrypted = lambda: True
    assert w.ask(120, op="status", user="ana")["encrypted"] is True


@pytest.mark.parametrize("text,expected", [
    ("", False),
    ("# raye\n\n", False),
    ("cryptswap /dev/sda3 /dev/urandom swap,cipher=aes-xts-plain64\n", False),
    ("luks-root UUID=1234 none luks,discard\n", True),
    ("luks-root UUID=1234 /etc/key\n", True),
])
def test_an_encrypted_disk_is_read_from_crypttab(tmp_path, text, expected):
    tab = tmp_path / "crypttab"
    tab.write_text(text)
    assert d.system_disk_encrypted(str(tab)) is expected


def test_no_crypttab_means_not_encrypted(tmp_path):
    assert d.system_disk_encrypted(str(tmp_path / "missing")) is False
