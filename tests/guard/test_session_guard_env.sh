#!/bin/sh
# session-guard starts its script with a clean environment; the program built for
# the test runs tests/guard/show-env.sh in place of session-guard-script
set -u
guard=$1; shipped=$2; failed=0
check() { what=$1; shift; if "$@"; then echo "ok $what"; else echo "FAILED $what"; failed=1; fi; }
lacks() { ! echo "$out" | grep -q "$1"; }
has() { echo "$out" | grep -qxF "$1"; }

out=$(env PATH=/home/me/bin:/usr/bin LD_PRELOAD=/home/me/x.so LD_LIBRARY_PATH=/home/me BASH_ENV=/home/me/x ENV=/home/me/x \
    IFS=x RAYE_SYSTEMCTL=/home/me/x RAYE_GUARD_RUN=/home/me RAYE_DESKTOP_SESSION=/home/me/x HOME=/home/me \
    PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=me XDG_SESSION_TYPE=wayland XDG_SESSION_DESKTOP=KDE \
    DESKTOP_SESSION=plasma "$guard" pam 2>/dev/null)
check "folders do not go on" lacks /home/me
check "no variable of ours goes on" lacks RAYE_
check "no variable of the loader goes on" lacks '^LD_'
for v in PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=me XDG_SESSION_TYPE=wayland XDG_SESSION_DESKTOP=KDE \
    DESKTOP_SESSION=plasma PATH=/usr/sbin:/usr/bin:/sbin:/bin "argument=pam"; do check "kept: $v" has "$v"; done

# PAM's own values are the last ones
out=$(python3 -B - "$guard" <<'P'
import ctypes, os, sys
env = [b"PAM_USER=somebody", b"PAM_USER=me", b"PAM_TYPE=open_session"]
libc = ctypes.CDLL(None)
sys.stdout.flush()
libc.execve(sys.argv[1].encode(), (ctypes.c_char_p * 3)(b"guard", b"pam", None), (ctypes.c_char_p * 4)(*env, None))
P
)
check "PAM's own PAM_USER counts" has PAM_USER=me
check "an earlier one does not" lacks somebody

out=$(env LANG=fr_CA.UTF-8 XDG_STATE_HOME=/home/me/state "$guard" notice)
check "as the person, the language stays" has LANG=fr_CA.UTF-8
check "as the person, the folders stay" has XDG_STATE_HOME=/home/me/state
check "as the person, the word goes on" has argument=notice

no_loader() { ! readelf -lW "$1" | grep -q INTERP; }
check "the shipped program is static" no_loader "$shipped"
exit $failed
