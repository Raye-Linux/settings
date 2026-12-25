#!/bin/sh
# session-guard, called by PAM around every SDDM sign-in: a Plasma Wayland
# session that ends within 10 seconds (KWin could not take the screen: DRM,
# EGL) makes the next sign-in of that account open Plasma on X11, once per
# boot, and the X11 session then says why, once.
set -u
guard=$SOURCE_DIR/data/libexec/session-guard-script
helper=$SOURCE_DIR/data/libexec/desktop-session
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
failed=0
check() { what=$1; shift; if "$@"; then echo "ok $what"; else echo "FAILED $what"; failed=1; fi; }

export RAYE_GUARD_RUN=$dir/run RAYE_GUARD_STATE=$dir/state XDG_STATE_HOME=$dir/statehome
export RAYE_DESKTOP_SESSION=$dir/fake-desktop-session RAYE_NOTIFY=$dir/fake-notify
cat > "$RAYE_DESKTOP_SESSION" <<'S'
#!/bin/sh
echo "uid=$PKEXEC_UID $*" >> "${0%/*}/calls"
S
cat > "$RAYE_NOTIFY" <<'S'
#!/bin/sh
echo "$*" >> "${0%/*}/notices"
S
# a fake systemctl: says "deactivating" for graphical-session.target the
# first $dir/stopping times it is asked, then "inactive"
export RAYE_SYSTEMCTL=$dir/fake-systemctl RAYE_GUARD_WAIT_STEP=0
cat > "$RAYE_SYSTEMCTL" <<'S'
#!/bin/sh
d=${0%/*}; echo "$*" >> "$d/systemctl-calls"
case $* in *is-active*) ;; *) exit 0 ;; esac
n=$(cat "$d/stopping" 2>/dev/null || echo 0)
if [ "$n" -gt 0 ]; then echo $((n - 1)) > "$d/stopping"; echo deactivating; exit 3; fi
echo inactive; exit 3
S
chmod +x "$RAYE_DESKTOP_SESSION" "$RAYE_NOTIFY" "$RAYE_SYSTEMCTL"
me=$(id -un); uid=$(id -u)

pam() { # type service session-type desktop now
    env PAM_TYPE=$1 PAM_SERVICE=$2 PAM_USER=$me XDG_SESSION_TYPE=$3 XDG_SESSION_DESKTOP=$4 \
        RAYE_GUARD_NOW=$5 sh "$guard" pam
}
calls() { cat "$dir/calls" 2>/dev/null; }

# a Wayland Plasma session that dies after 3 s
pam open_session sddm wayland KDE 1000
pam close_session sddm wayland KDE 1003
check "a quick Wayland failure switches the next sign-in to X11" \
    test "$(calls)" = "uid=$uid set plasma-x11"
check "the failure is recorded outside /run/user" test -f "$RAYE_GUARD_STATE/$me"
# the notice runs as the account, not as root: it must be able to read it
# (only a time and a duration are in it; the timer in /run stays private)
check "the account can read its failure" sh -c "[ \$(( 0\$(stat -c %a '$RAYE_GUARD_STATE') & 05 )) -eq 5 ] && [ \$(( 0\$(stat -c %a '$RAYE_GUARD_STATE/$me') & 04 )) -eq 4 ]"
check "the timers stay private" test "$(stat -c %a "$RAYE_GUARD_RUN")" = 700

# the failed session is still stopping its units when the sign-in screen
# comes back: X11 started then is refused ("Transaction for
# plasma-workspace-x11.target/start is destructive"), so the guard waits
# for the account's graphical session to be stopped, for a bounded time
: > "$dir/calls"; rm -rf "$RAYE_GUARD_RUN"; : > "$dir/systemctl-calls"; echo 3 > "$dir/stopping"
pam open_session sddm wayland KDE 1100
pam close_session sddm wayland KDE 1103
check "it stops the failed session's graphical units" grep -q "stop graphical-session.target xdg-desktop-portal.service" "$dir/systemctl-calls"
check "then waits until they are stopped" test "$(grep -c "is-active graphical-session.target" "$dir/systemctl-calls")" -eq 4
check "it asks the account's own user manager" grep -q -- "--user -M $me@" "$dir/systemctl-calls"
: > "$dir/calls"; rm -rf "$RAYE_GUARD_RUN"; : > "$dir/systemctl-calls"; echo 1000 > "$dir/stopping"
pam open_session sddm wayland KDE 1200
RAYE_GUARD_WAIT=2 pam close_session sddm wayland KDE 1203
check "but not forever, and the switch still happens" sh -c "[ \$(wc -l < '$dir/systemctl-calls') -le 6 ] && [ \"\$(cat '$dir/calls')\" = 'uid=$uid set plasma-x11' ]"
echo 0 > "$dir/stopping"

# the X11 session that follows says why, once
check "X11 session shows the notice" sh -c "XDG_SESSION_TYPE=x11 USER=$me sh '$guard' notice && grep -q X11 '$dir/notices'"
XDG_SESSION_TYPE=x11 USER=$me sh "$guard" notice
check "the notice shows only once" test "$(wc -l < "$dir/notices")" -eq 1

# a second quick failure in the same boot: no second switch (no loop)
pam open_session sddm wayland KDE 2000
pam close_session sddm wayland KDE 2002
check "only one automatic switch per boot" test "$(calls | wc -l)" -eq 1

# a Wayland session that lived: the failure is forgotten
: > "$dir/systemctl-calls"
pam open_session sddm wayland KDE 3000
pam close_session sddm wayland KDE 3600
check "an ordinary sign-out waits for nothing" test ! -s "$dir/systemctl-calls"
check "a working Wayland session clears the failure" test ! -e "$RAYE_GUARD_STATE/$me"

# other services, other sessions, other desktops: untouched
: > "$dir/calls"
rm -rf "$RAYE_GUARD_RUN"
for args in "sshd wayland KDE" "login wayland KDE" "sddm x11 KDE" "sddm wayland Hyprland"; do
    set -- $args
    pam open_session "$1" "$2" "$3" 5000; pam close_session "$1" "$2" "$3" 5002
done
check "ssh, tty, X11 and Hyprland are never switched" test -z "$(calls)"

# at close the PAM environment may not say what the session was: what
# was recorded at open decides (seen on Raye: SDDM's close may not carry it)
: > "$dir/calls"; rm -rf "$RAYE_GUARD_RUN"
pam open_session sddm wayland KDE 6000
env PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=$me RAYE_GUARD_NOW=6002 sh "$guard" pam
check "a failure is caught even when close carries no session type" test "$(calls)" = "uid=$uid set plasma-x11"

# PAM must never be failed by the guard
check "the guard always lets PAM go on" sh -c "env PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=nobody-here sh '$guard' pam"

# desktop-session knows the X11 Plasma session
# (it refuses root: as root, act for uid 1, as test_desktop_session.sh does)
huid=$uid; [ "$huid" != 0 ] || huid=1
mkdir -p "$dir/x/wl" "$dir/x/xs" "$dir/x/sddm" "$dir/x/conf.d"
: > "$dir/x/xs/plasmax11.desktop"
check "desktop-session sets plasma-x11" sh -c "
    RAYE_SESSION_DIR='$dir/x/wl' RAYE_XSESSION_DIR='$dir/x/xs' RAYE_SDDM_HOME='$dir/x/sddm' \
    RAYE_SDDM_CONF_DIR='$dir/x/conf.d' RAYE_SDDM_MAIN='$dir/x/sddm.conf' RAYE_TEST_UID=$huid \
    sh '$helper' set plasma-x11 >/dev/null 2>&1 &&
    grep -q '=plasmax11.desktop' '$dir/x/sddm/.config/raye-signin.conf'"

exit $failed
