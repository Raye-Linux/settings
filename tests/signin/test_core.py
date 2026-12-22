"""Core of raye-signind: answer normalization, PIN rules, hashes, attempt limits."""
import json
import os
import pathlib
import sys

import pytest

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "signin"
sys.path.insert(0, str(DATA))
import raye_signin as core  # noqa: E402

FAST = core.Cost(memory_kib=1024, time=1)


def vectors():
    return json.loads((DATA / "answer-vectors.json").read_text(encoding="utf-8"))["cases"]


@pytest.mark.parametrize("raw,want", vectors())
def test_answers_normalize_like_the_server(raw, want):
    assert core.normalize_answer(raw) == want


@pytest.mark.parametrize("pin", ["482916", "4829", "740312985561"])
def test_good_pins_are_accepted(pin):
    assert core.pin_problem(pin) is None


@pytest.mark.parametrize("pin,why", [
    ("", "length"), ("123", "length"), ("1234567890123", "length"),
    ("12a4", "digits"), ("12 34", "digits"), ("١٢٣٤٥٦", "digits"),
    ("0000", "simple"), ("111111", "simple"), ("1234", "simple"),
    ("654321", "simple"), ("123456", "simple"),
])
def test_weak_or_odd_pins_are_refused(pin, why):
    assert core.pin_problem(pin) == why


def test_pin_hash_is_salted_argon2id_and_verifies():
    a = core.hash_secret("482916", FAST)
    b = core.hash_secret("482916", FAST)
    assert a.startswith("$argon2id$") and a != b
    assert core.verify_secret(a, "482916")
    assert not core.verify_secret(a, "482917")


def test_combined_answers_need_all_three_in_order():
    h = core.hash_answers(["Rex", "Montréal", "Blue"], FAST)
    assert core.verify_answers(h, [" rex", "MONTREAL", "blue!"])
    assert not core.verify_answers(h, ["rex", "montreal", "red"])
    assert not core.verify_answers(h, ["montreal", "rex", "blue"])
    assert not core.verify_answers(h, ["rex", "montreal"])


# Setup of Raye 3.0 saved the answer typed last without its last letter.
@pytest.mark.parametrize("stored,typed", [
    (["rex", "montreal", "lincol"], ["Rex", "Montréal", "Lincoln"]),
    (["re", "montreal", "lincoln"], ["rex", "montreal", "lincoln"]),
    (["rex", "montréa", "lincoln"], ["rex", "MONTREAL ", "lincoln"]),
    (["rex", "montreal", "Mme Ro"], ["rex", "montreal", "Mme Roy."]),
    (["rex", "montreal", "unit "], ["rex", "montreal", "unit b"]),
    (["rex", "montreal", "서"], ["rex", "montreal", "서울"]),
])
def test_an_answer_saved_without_its_last_letter_is_accepted(stored, typed):
    assert core.verify_answers(core.hash_answers(stored, FAST), typed)


@pytest.mark.parametrize("stored,typed", [
    (["rex", "montrea", "lincol"], ["rex", "montreal", "lincoln"]),   # two of them
    (["rex", "montreal", "linco"], ["rex", "montreal", "lincoln"]),   # two letters
    (["rex", "montreal", "lincoln"], ["rex", "montreal", "lincol"]),  # the other way round
    (["rex", "montreal", "lincol"], ["rex", "montreal", "lincolm x"]),
    (["rex", "montreal", "lincol"], ["rex", "montreal", ""]),
    (["rex", "montreal", "lincol"], ["rex", "montreal"]),
])
def test_only_one_missing_last_letter_is_forgiven(stored, typed):
    assert not core.verify_answers(core.hash_answers(stored, FAST), typed)


@pytest.mark.parametrize("typed", [
    ["rex", "montreal", "lincoln"], ["rex", "montreal", "lincolnx"], ["x", "y", "z"], ["", "", ""], ["x"], ["a", "b", "c"],
])
def test_every_check_takes_the_same_work(typed, monkeypatch):
    h = core.hash_answers(["rex", "montreal", "lincoln"], FAST)
    calls = []
    real = core.verify_secret
    monkeypatch.setattr(core, "verify_secret", lambda e, s: calls.append(s) or real(e, s))
    core.verify_answers(h, typed)
    assert len(calls) == 4


def test_a_hash_with_huge_costs_is_refused_not_computed():
    evil = "$argon2id$v=19$m=4194304,t=3,p=1$c2FsdHNhbHRzYWx0c2FsdA$" + "A" * 43
    assert not core.verify_secret(evil, "1234")


def test_garbage_hashes_never_verify():
    for bad in ["", "plain", "$argon2i$v=19$m=1024,t=1,p=1$c2FsdHNhbHQ$AAAA", None]:
        assert not core.verify_secret(bad, "")


def test_limiter_grows_delays_and_resets_on_success(tmp_path):
    clock = [1000.0]
    lim = core.Limiter(tmp_path / "state.json", free=5, delays=[30, 60, 300], suspend_after=9, now=lambda: clock[0])
    for _ in range(5):
        assert lim.wait("pin") == 0
        lim.failed("pin")
    assert lim.wait("pin") == 30
    clock[0] += 30
    assert lim.wait("pin") == 0
    lim.failed("pin")
    assert lim.wait("pin") == 60
    clock[0] += 60
    lim.failed("pin")
    assert lim.wait("pin") == 300
    clock[0] += 300
    lim.failed("pin"); clock[0] += 300; lim.failed("pin")
    assert lim.suspended("pin")
    lim.succeeded("pin")
    assert lim.wait("pin") == 0 and not lim.suspended("pin")


def test_limiter_state_survives_a_restart_and_is_private(tmp_path):
    path = tmp_path / "state.json"
    lim = core.Limiter(path, free=1, delays=[60], suspend_after=99, now=lambda: 5.0)
    lim.failed("answers"); lim.failed("answers")
    again = core.Limiter(path, free=1, delays=[60], suspend_after=99, now=lambda: 5.0)
    assert again.wait("answers") == 60
    assert oct(os.stat(path).st_mode & 0o777) == "0o600"


def test_limiter_treats_a_broken_state_file_as_locked_not_open(tmp_path):
    path = tmp_path / "state.json"
    path.write_text("{not json")
    lim = core.Limiter(path, free=5, delays=[60], suspend_after=99, now=lambda: 5.0)
    assert lim.wait("answers") == 60


def test_a_verifier_made_by_the_account_server_checks_here():
    # made by raye-account-server (Rust argon2) from the same three answers
    made = json.loads((pathlib.Path(__file__).parent / "data" / "server-verifier.json").read_text(encoding="utf-8"))
    assert core.verify_answers(made["verifier"], made["right"])
    assert not core.verify_answers(made["verifier"], made["wrong"])
