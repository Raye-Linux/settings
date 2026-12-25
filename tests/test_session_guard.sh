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

export RAYE_SYSTEMD_RUN=true RAYE_GUARD_RUN=$dir/run RAYE_GUARD_STATE=$dir/state XDG_STATE_HOME=$dir/statehome
export RAYE_DESKTOP_SESSION=$dir/fake-desktop-session RAYE_NOTIFY=$dir/fake-notify
export RAYE_SETTINGS=$dir/fake-settings RAYE_GUARD_WAIT_NOTICE=1 RAYE_GUARD_TASKBAR_WAIT=0 RAYE_GDBUS=true
printf '#!/bin/sh\necho "$*" >> "${0%%/*}/opened"\n' > "$RAYE_SETTINGS"; chmod +x "$RAYE_SETTINGS"
cat > "$RAYE_DESKTOP_SESSION" <<'S'
#!/bin/sh
echo "uid=$PKEXEC_UID $*" >> "${0%/*}/calls"
S
cat > "$RAYE_NOTIFY" <<'S'
#!/bin/sh
echo "$*" >> "${0%/*}/notices"
# the person presses the button, when the test says so
cat "${0%/*}/press" 2>/dev/null || true
S
# a fake systemctl: says "deactivating" for graphical-session.target the
# first $dir/stopping times it is asked, then "inactive"
export RAYE_SYSTEMCTL=$dir/fake-systemctl RAYE_GUARD_WAIT_STEP=0
cat > "$RAYE_SYSTEMCTL" <<'S'
#!/bin/sh
d=${0%/*}; echo "$*" >> "$d/systemctl-calls"
case $* in *is-system-running*) cat "$d/pc" 2>/dev/null; exit 0 ;; *"-p Id -p Result"*) cat "$d/kwin" 2>/dev/null; exit 0 ;; *list-units*raye-update*) cat "$d/updating" 2>/dev/null; exit 0 ;; *reboot*) [ ! -e "$d/no-reboot" ]; exit ;; *list-units*) cat "$d/unlock" 2>/dev/null; exit 0 ;; *is-active*) ;; *) exit 0 ;; esac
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
check "X11 session shows the notice" sh -c "XDG_SESSION_TYPE=x11 USER=$me sh '$guard' notice && grep -q 'another way' '$dir/notices'"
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
for args in "sshd wayland KDE" "login wayland KDE" "sddm x11 KDE"; do
    set -- $args
    pam open_session "$1" "$2" "$3" 5000; pam close_session "$1" "$2" "$3" 5002
done
check "ssh, tty and X11 are never switched" test -z "$(calls)"

# at close the PAM environment may not say what the session was: what
# was recorded at open decides (seen on Raye: SDDM's close may not carry it)
: > "$dir/calls"; rm -rf "$RAYE_GUARD_RUN"
pam open_session sddm wayland KDE 6000
env PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=$me RAYE_GUARD_NOW=6002 sh "$guard" pam
check "a failure is caught even when close carries no session type" test "$(calls)" = "uid=$uid set plasma-x11"

# PAM must never be failed by the guard
check "the guard always lets PAM go on" sh -c "env PAM_TYPE=close_session PAM_SERVICE=sddm PAM_USER=nobody-here sh '$guard' pam"

# Another desktop (Hyprland, KDE Plasma standard) that fails to start twice
# in a row: back to Raye's desktop, with one clear message.
other() { # type session-type desktop-names session-file now
    env PAM_TYPE=$1 PAM_SERVICE=sddm PAM_USER=$me XDG_SESSION_TYPE=$2 XDG_SESSION_DESKTOP=$3 \
        DESKTOP_SESSION=$4 RAYE_GUARD_NOW=$5 sh "$guard" pam
}
start() { # desktop-names session-file at seconds-lived
    other open_session wayland "$1" "$2" "$3"; other close_session wayland "$1" "$2" $(($3 + $4))
}
fresh() { : > "$dir/calls"; : > "$dir/notices"; rm -rf "$RAYE_GUARD_RUN" "$RAYE_GUARD_STATE" "$XDG_STATE_HOME"; }
for d in "Hyprland raye-hyprland hyprland" "KDE raye-plasma-standard plasma-standard"; do
    set -- $d; names=$1 file=$2 key=$3
    fresh
    start "$names" "$file" 7000 3
    check "$key: one failure changes nothing" test -z "$(calls)"
    start "$names" "$file" 7100 3
    check "$key: two failures in a row bring Raye's desktop back" test "$(calls)" = "uid=$uid set plasma"
    fresh
    start "$names" "$file" 7000 3
    start "$names" "$file" 7100 600
    start "$names" "$file" 8000 3
    check "$key: a good session resets the count" test -z "$(calls)"
done
fresh
start Hyprland raye-hyprland 7000 3
start KDE raye-plasma-standard 7100 3
check "each desktop has its own count" test -z "$(calls)"
start KDE plasma 7200 600
start Hyprland raye-hyprland 7900 3
check "a good Raye session does not reset another desktop's count" test "$(calls)" = "uid=$uid set plasma"

notice() { env XDG_SESSION_TYPE=$1 XDG_SESSION_DESKTOP=KDE DESKTOP_SESSION=$2 USER=$me LANGUAGE="$3" sh "$guard" notice; }
notice wayland plasma en
check "Raye's desktop says why it is back" grep -q "Hyprland did not start twice in a row" "$dir/notices"
notice wayland plasma en
check "and says it once" test "$(wc -l < "$dir/notices")" -eq 1
check "with one button, not pressed: nothing opens" test ! -e "$dir/opened"
fresh; echo settings > "$dir/press"; start Hyprland raye-hyprland 7000 3; start Hyprland raye-hyprland 7100 3
notice wayland plasma en; rm "$dir/press"
check "the button opens the Desktop page" grep -qx "personalization/desktop" "$dir/opened"
fresh; start KDE raye-plasma-standard 7000 3; start KDE raye-plasma-standard 7100 3
notice wayland plasma fr_FR:fr
check "in French too" grep -q "KDE Plasma (standard) n.a pas démarré deux fois de suite" "$dir/notices"
fresh; printf '#!/bin/sh\nexit 1\n' > "$dir/refuse"; chmod +x "$dir/refuse"
RAYE_DESKTOP_SESSION=$dir/refuse start Hyprland raye-hyprland 7000 3
RAYE_DESKTOP_SESSION=$dir/refuse start Hyprland raye-hyprland 7100 3
notice wayland plasma en
check "no message about a change that did not happen" test ! -s "$dir/notices"

# A plain page says it when nothing opens (systemd-run starts it)
export RAYE_SYSTEMD_RUN=$dir/fake-run RAYE_LOGINCTL=$dir/fake-loginctl RAYE_CHVT=$dir/fake-chvt
export RAYE_LOCALE_FILE=$dir/locale RAYE_ACTIVE_TTY=$dir/active RAYE_GUARD_PAGE_WAIT=0 RAYE_SETFONT=true
# without a terminal: nothing to set, and what is typed is there at once
export RAYE_STTY=true RAYE_GUARD_QUIET=0 RAYE_GUARD_DISK_WAIT=4
printf '#!/bin/sh\necho "s \\"\\""\n' > "$dir/fake-busctl"; chmod +x "$dir/fake-busctl"; export RAYE_BUSCTL=$dir/fake-busctl
printf '#!/bin/sh\necho "$*" >> "${0%%/*}/runs"; while [ "$1" != page ]; do shift; done; echo "$2" >> "${0%%/*}/pages"\n' > "$RAYE_SYSTEMD_RUN"
printf '#!/bin/sh\necho "$*" >> "${0%%/*}/screens"\n' > "$RAYE_CHVT"
# the sessions: a line "name class type state active" each, in $dir/sessions
cat > "$RAYE_LOGINCTL" <<'S'
#!/bin/sh
d=${0%/*}; [ -s "$d/sessions" ] || echo "sddm greeter wayland active yes" > "$d/sessions"
case $1 in
list-sessions) awk '{ print NR, 1000, $1, "seat0", NR, $2, "tty2 no -" }' "$d/sessions" ;;
*) awk -v n="$2" 'NR == n { printf "Name=%s\nClass=%s\nType=%s\nState=%s\nActive=%s\n", $1, $2, $3, $4, $5 }' "$d/sessions" ;;
esac
S
chmod +x "$RAYE_SYSTEMD_RUN" "$RAYE_LOGINCTL" "$RAYE_CHVT"; echo tty3 > "$dir/active"
pages() { cat "$dir/pages" 2>/dev/null; }
wl() { pam open_session sddm wayland KDE "$1"; pam close_session sddm wayland KDE $(($1 + $2)); }
xs() { pam open_session sddm x11 KDE "$1"; pam close_session sddm x11 KDE $(($1 + $2)); }

# KWin's end and when KSMServer came up; KWin itself looks up in every case
kwin() { printf 'Id=plasma-kwin_wayland.service\nActiveEnterTimestamp=@99999\nResult=%s\n\nId=plasma-ksmserver.service\nActiveEnterTimestamp=%s\nResult=success\n' "$1" "${2:+@$2}" > "$dir/kwin"; }

fresh; rm -f "$dir/pages"; wl 9000 3
check "X11 comes next: no page yet" test -z "$(pages)"
xs 9100 3
check "X11 that ends as fast: the page" test "$(pages)" = session
check "and Wayland is the choice again" test "$(calls | tail -n 1)" = "uid=$uid set plasma"
check "with nothing left to say on a desktop" test ! -e "$RAYE_GUARD_STATE/$me"
wl 9200 3
check "Wayland that fails again: the page, not X11 again" test "$(pages | wc -l) $(calls | wc -l)" = "2 2"
fresh; rm -f "$dir/pages"; wl 9000 3; xs 9100 600; wl 9900 3
check "after an X11 that worked, it is opened again" test "$(calls | grep -c plasma-x11) $(pages | wc -l)" = "2 0"
fresh; rm -f "$dir/pages"; RAYE_DESKTOP_SESSION=$dir/refuse wl 9000 3
check "X11 that is not installed: the page" test "$(pages)" = session
fresh; kwin exit-code 9001; wl 9000 40
check "a slow PC whose KWin failed goes to X11 as well" test "$(calls)" = "uid=$uid set plasma-x11"
fresh; kwin success ""; wl 9000 40
check "so does one whose desktop never came up" test "$(calls)" = "uid=$uid set plasma-x11"
fresh; kwin exit-code 9001; wl 9000 90
check "a KWin that crashed later does not change anything" test -z "$(calls)"
fresh; kwin success 9001; wl 9000 40
check "nor does a short session that ended well" test -z "$(calls)"
fresh; rm -f "$dir/pages"; wl 9000 3
check "nor a sign-out within seconds" test -z "$(calls)$(pages)"
fresh; kwin success 9101; xs 9100 3
check "nor one from X11" test -z "$(calls)$(pages)"
fresh; kwin success ""; wl 9000 3
check "a desktop that never came up is a failure" test "$(calls)" = "uid=$uid set plasma-x11"
fresh; kwin success 8000; wl 9000 3
check "even when it did in an earlier session" test "$(calls)" = "uid=$uid set plasma-x11"
fresh; kwin core-dump 9001; wl 9000 3
check "and so is a KWin that crashed" test "$(calls)" = "uid=$uid set plasma-x11"
fresh; echo stopping > "$dir/pc"; wl 9000 3; rm "$dir/pc" "$dir/kwin"
check "a restart of the PC within seconds is not" test -z "$(calls)$(pages)"
fresh; rm -f "$dir/pages"; xs 9000 3
check "a short X11 session the person chose is left alone" test -z "$(pages)"

page() { : > "$dir/screens"; : > "$dir/systemctl-calls"; printf "$2" | sh "$guard" page "$1"; }
echo 'LANG=en_CA.UTF-8' > "$dir/locale"
check "the page says it in plain words" sh -c "printf '\\n' | sh '$guard' page session | grep -q 'Your files and apps are as before'"
page session '\n' > /dev/null
check "Enter goes back to the sign-in screen" test "$(tail -n 1 "$dir/screens")" = 3
page session 'x\nr\n' > /dev/null
check "R and Enter restart the PC, another word does nothing" grep -qx reboot "$dir/systemctl-calls"
echo 'LANG="fr_CA.UTF-8"' > "$dir/locale"; page greeter '\n' > "$dir/shown"
check "in French too" grep -q "ne peut pas s'ouvrir pour l'instant" "$dir/shown"
check "the sign-in screen is stopped, then tried again" test "$(grep sddm "$dir/systemctl-calls")" = "stop sddm.service
reset-failed sddm.service
--no-block start sddm.service"

# The sign-in screen that ends again and again is stopped, with the page
screen() { # times seconds-lived
    i=0; while [ "$i" -lt "$1" ]; do
        pam open_session sddm-greeter wayland "" 9000; pam close_session sddm-greeter wayland "" $((9000 + $2)); i=$((i + 1))
    done
}
fresh; rm -f "$dir/pages"; screen 4 0
check "four quick ends of the sign-in screen change nothing" test -z "$(pages)"
wl 9100 800; screen 4 0
check "a sign-in between them starts the count again" test -z "$(pages)"
fresh; screen 4 0; screen 1 60; screen 4 0
check "so does a sign-in screen that stays" test -z "$(pages)"
fresh; echo "other user wayland online no" > "$dir/sessions"; screen 6 0; rm "$dir/sessions"
check "never while somebody's desktop is open" test -z "$(pages)"
fresh; screen 5 0
check "five in a row: the page" test "$(pages)" = greeter

fresh; rm -f "$dir/pages"; echo "other user wayland closing no" > "$dir/sessions"; screen 5 0; rm "$dir/sessions"
check "a desktop that is only closing does not count" test "$(pages)" = greeter

# Somebody else is signed in: nothing of theirs ends
shown() { : > "$dir/systemctl-calls"; printf "$2" | timeout 5 sh "$guard" page "$1" "$me" "${3:-}"; }
echo 'LANG=en_CA.UTF-8' > "$dir/locale"
echo "other user wayland online no" > "$dir/sessions"
check "with another desktop open the sign-in screen is not stopped" sh -c "[ -z '$(shown greeter '\n')' ] && ! grep -q sddm '$dir/systemctl-calls'"
check "and R is neither offered nor taken" sh -c "! echo '$(shown session 'r\n' | tr -d "'")' | grep -q 'Type R' && ! grep -q reboot '$dir/systemctl-calls'"
echo "other user wayland active yes" > "$dir/sessions"
check "the page waits while their desktop is on the screen" test -z "$(shown session '\n')"
echo "$me user wayland active yes" > "$dir/sessions"
check "and gives up after a while" sh -c "RAYE_GUARD_PAGE_WAIT=0 sh '$guard' page session someone_else < /dev/null | grep -c . | grep -qx 0"
check "their second desktop, in use, is not left out" test -z "$(shown session '\n' 2)"
echo "$me user wayland online no" > "$dir/sessions"
check "the sign-in screen is not stopped under it" sh -c "[ -z '$(shown disk '\n' 2)' ] && ! grep -q 'stop sddm' '$dir/systemctl-calls'"
check "and no restart ends it" sh -c "echo '$(shown session 'r\n' 2 | tr -d "'")' | grep -q busy && ! grep -q reboot '$dir/systemctl-calls'"
echo "$me user tty online no" > "$dir/sessions"
check "a text screen of the same person does not matter" sh -c "echo '$(shown session '\n' 2 | tr -d "'")' | grep -q 'Type R'"
echo "$me user wayland active yes" > "$dir/sessions"
check "not for the desktop that failed" sh -c "echo '$(shown again '\n' 1 | tr -d "'")' | grep -q 'Type R, then press Enter, to restart the PC'"
rm "$dir/sessions"
fresh; : > "$dir/systemctl-calls"; wl 9000 3
check "only the failed account's programs are stopped" sh -c "! grep -v -- '--user -M $me@\|is-system-running\|list-units\|raye-screen-page' '$dir/systemctl-calls'"

# What is typed, on a real terminal
keys() { : > "$dir/systemctl-calls"; RAYE_GUARD_PAGE_WAIT=1 RAYE_STTY=stty RAYE_GUARD_QUIET=2 python3 "$SOURCE_DIR/tests/guard/page_keys.py" "$guard" "$@" > "$dir/shown"; }
keys greeter 'abc\n'
check "typed letters are not shown" sh -c "! grep -q abc '$dir/shown'"
keys greeter "$(printf '\003\034\032')\\n\\n"
check "Ctrl-C and its like do not end the page" test "$(grep sddm "$dir/systemctl-calls")" = "stop sddm.service
reset-failed sddm.service
--no-block start sddm.service"
check "Ctrl-C alone leaves the page open" sh -c "RAYE_GUARD_PAGE_WAIT=1 RAYE_STTY=stty RAYE_GUARD_QUIET=2 python3 '$SOURCE_DIR/tests/guard/page_keys.py' '$guard' session '$(printf '\003')' | grep -q 'STILL OPEN'"
keys session '
' 'Rr'
check "R typed before the page is there restarts nothing" sh -c "! grep -q reboot '$dir/systemctl-calls'"
check "and is not shown" sh -c "! grep -q Rr '$dir/shown'"
keys greeter TERM
check "a page that is ended starts the sign-in screen again" test "$(grep -c 'start sddm.service' "$dir/systemctl-calls")" = 1
echo stopping > "$dir/pc"; keys greeter TERM; rm "$dir/pc"
check "but not while the PC is turned off" test "$(grep -c 'start sddm.service' "$dir/systemctl-calls")" = 0

# R never ends somebody's work or an update
for them in "other user tty active yes" "other user tty online no"; do
    echo "$them" > "$dir/sessions"
    check "R is not offered with somebody on a text screen or over the network ($them)" sh -c "! echo '$(shown session 'r\n' | tr -d "'")' | grep -q 'Type R' && ! grep -q reboot '$dir/systemctl-calls'"
done
echo "other user tty closing no" > "$dir/sessions"
check "somebody who has left does not count" sh -c "echo '$(shown session '\n' | tr -d "'")' | grep -q 'Type R'"
echo "other background unspecified active yes" > "$dir/sessions"
check "nor does a program in the background" sh -c "echo '$(shown session '\n' | tr -d "'")' | grep -q 'Type R'"
rm "$dir/sessions"
printf '#!/bin/sh\ncat "${0%%/*}/blocked" 2>/dev/null\n' > "$dir/fake-busctl"
echo 's "shutdown:sleep"' > "$dir/blocked"
check "nor is it during an update" sh -c "! echo '$(shown session 'r\n' | tr -d "'")' | grep -q 'Type R' && ! grep -q reboot '$dir/systemctl-calls'"
check "and pressing it says why" sh -c "echo '$(shown session 'r\n' | tr -d "'")' | grep -q 'busy'"
echo 's "handle-power-key:sleep"' > "$dir/blocked"
check "another hold does not matter" sh -c "echo '$(shown session 'r\n' | tr -d "'")' | grep -q 'Type R' && grep -qx reboot '$dir/systemctl-calls'"
rm "$dir/blocked"
check "a question that fails counts as busy" sh -c "echo '$(shown session 'r\n' | tr -d "'")' | grep -q busy && ! grep -q reboot '$dir/systemctl-calls'"
echo 's ""' > "$dir/blocked"
printf '#!/bin/sh\nexit 1\n' > "$dir/no-answer"; chmod +x "$dir/no-answer"
check "so does one about who is signed in" sh -c "echo '$(RAYE_LOGINCTL=$dir/no-answer shown again 'r\n' | tr -d "'")' | grep -q . ; ! grep -q reboot '$dir/systemctl-calls'"
check "and the sign-in screen is not stopped then" sh -c "RAYE_LOGINCTL=$dir/no-answer sh '$guard' page greeter < /dev/null; ! grep -q 'stop sddm' '$dir/systemctl-calls'"
echo "raye-update-live@x.service loaded activating start" > "$dir/updating"
check "Raye Update at work between two installs counts too" sh -c "echo '$(shown session 'r\n' | tr -d "'")' | grep -q busy && ! grep -q reboot '$dir/systemctl-calls'"
echo "raye-kernel-switch-install.service loaded active running" > "$dir/updating"
: > "$dir/systemctl-calls"; shown session 'r\n' > "$dir/shown"
check "so does its install of the Raye kernel" sh -c "grep -q 'list-units.* raye-kernel-switch-install.service' '$dir/systemctl-calls' && grep -q busy '$dir/shown'"
rm "$dir/updating"

# A password is not an answer to the page
nothing_done() { grep -q 'STILL OPEN' "$dir/shown" && ! grep -q 'reboot\|start sddm' "$dir/systemctl-calls"; }
keys greeter 'secret-word\n'; check "a password with an r in it does nothing" nothing_done
keys greeter 'r'; check "nor does an r without Enter" nothing_done
keys greeter 'xr\nrr\n'; check "nor do other words with r" nothing_done
keys greeter 'x' '' 'a-long-secret-word-of-forty-letters-abcd\nr\n\n'; check "nor what is typed as the page comes up" nothing_done
keys greeter NUL; check "nor Ctrl and Space" nothing_done
keys greeter 'r\n'; check "r and Enter do restart" grep -qx reboot "$dir/systemctl-calls"

# Whatever fails, the sign-in screen comes back
back() { grep -q -- '--no-block start sddm' "$dir/systemctl-calls"; }
: > "$dir/no-reboot"; page greeter 'r\n' > "$dir/shown"; rm "$dir/no-reboot"
check "a restart that fails: the page says busy, and SDDM starts when it ends" sh -c "grep -q -i 'busy' '$dir/shown' && grep -q -- '--no-block start sddm' '$dir/systemctl-calls'"
RAYE_CHVT=$dir/no-answer page greeter 'r\n' > "$dir/shown"
check "a text screen that cannot be shown: no key counts, SDDM starts" sh -c "! grep -q reboot '$dir/systemctl-calls' && grep -q -- '--no-block start sddm' '$dir/systemctl-calls'"
printf '#!/bin/sh\nsleep 60\n' > "$dir/hangs"; chmod +x "$dir/hangs"
: > "$dir/systemctl-calls"; RAYE_CHVT=$dir/hangs timeout 20 sh "$guard" page greeter < /dev/null > /dev/null
check "one that hangs too" sh -c "[ $? != 124 ] && grep -q -- '--no-block start sddm' '$dir/systemctl-calls'"
RAYE_STTY=false page greeter 'r\n' > "$dir/shown"
check "a terminal that would show what is typed: no page" sh -c "[ ! -s '$dir/shown' ] && ! grep -q 'reboot\|stop sddm' '$dir/systemctl-calls'"
keys greeter KILL; : > "$dir/systemctl-calls"; sh "$guard" ended
check "a page that is killed: SDDM starts when its service ends" back
: > "$dir/systemctl-calls"; sh "$guard" ended
check "once" sh -c "! grep -q sddm '$dir/systemctl-calls'"
rm -f "$dir/runs"; fresh; screen 5 0
check "its service knows that" grep -q "ExecStopPost=.* ended" "$dir/runs"
check "what programs say about errors goes to the journal, not on the page" grep -q "StandardError=journal" "$dir/runs"

# The password of a disk comes first
mkdir "$dir/ask"; : > "$dir/ask/ask.x"
check "no page while the password of a disk is asked" test -z "$(RAYE_ASK_PASSWORD_DIR=$dir/ask shown greeter '\n')"
rm "$dir/ask/ask.x"; echo "systemd-cryptsetup@data.service loaded activating start" > "$dir/unlock"
check "nor while a disk is being unlocked" test -z "$(shown session '\n')"
rm "$dir/unlock"
# what ends meanwhile proves nothing: SDDM waits for the disk, then starts again
fresh; : > "$dir/calls"; rm -f "$dir/pages"; : > "$dir/ask/ask.x"
pam open_session sddm-autologin wayland KDE 9000; RAYE_ASK_PASSWORD_DIR=$dir/ask pam close_session sddm-autologin wayland KDE 9001
check "a desktop that ends behind the question of a disk is not blamed" sh -c "[ '$(pages)' = disk ] && [ ! -s '$dir/calls' ] && [ ! -e '$RAYE_GUARD_STATE/$me' ]"
for which in disk greeter; do
    : > "$dir/ask/ask.x"; : > "$dir/systemctl-calls"; (sleep 1; cp "$dir/systemctl-calls" "$dir/before"; rm "$dir/ask/ask.x") &
    RAYE_ASK_PASSWORD_DIR=$dir/ask page "$which" '' > "$dir/shown"; wait
    check "$which: SDDM is stopped until the disk is open, without a page" sh -c "grep -q 'stop sddm' '$dir/before' && ! grep -q start '$dir/before' && grep -q -- '--no-block start sddm' '$dir/systemctl-calls' && [ ! -s '$dir/shown' ]"
done
for which in disk greeter; do
    : > "$dir/ask/ask.x"; : > "$dir/systemctl-calls"
    rm -f "$RAYE_GUARD_RUN/disk.waited"
    RAYE_GUARD_DISK_WAIT=2 RAYE_ASK_PASSWORD_DIR=$dir/ask timeout 20 sh "$guard" page $which < /dev/null > /dev/null
    check "$which: a question that never ends does not keep the sign-in screen away" sh -c "[ $? != 124 ] && grep -q -- '--no-block start sddm' '$dir/systemctl-calls'"
done
# the wait ran out: that question does not count again, a new one does
fresh; rm -f "$dir/pages"; : > "$dir/ask/ask.x"
RAYE_GUARD_DISK_WAIT=1 RAYE_ASK_PASSWORD_DIR=$dir/ask page disk '' > /dev/null
RAYE_ASK_PASSWORD_DIR=$dir/ask wl 9000 3
check "after one wait a failure is handled as ever" sh -c "[ ! -e '$dir/pages' ] && grep -q plasma-x11 '$dir/calls'"
check "and the page comes at once" sh -c "echo '$(RAYE_ASK_PASSWORD_DIR=$dir/ask shown session '\n' | tr -d "'")' | grep -q 'Press Enter'"
: > "$dir/ask/ask.y"; rm -f "$RAYE_GUARD_RUN/$me.switched"; RAYE_ASK_PASSWORD_DIR=$dir/ask wl 9100 3; rm "$dir/ask/ask.y"
check "a new question is waited for" test "$(pages)" = disk
rm "$dir/ask/ask.x"; rm -f "$dir/pages"; fresh
echo "systemd-cryptsetup@data.service loaded activating start" > "$dir/unlock"
RAYE_GUARD_DISK_WAIT=1 page disk '' > /dev/null; wl 9000 3; rm "$dir/unlock"
check "the same for a disk that never opens" sh -c "[ ! -e '$dir/pages' ] && grep -q plasma-x11 '$dir/calls'"
fresh
echo "PID=999999999" > "$dir/ask/ask.x"
check "a question whose program is gone does not count" sh -c "echo '$(RAYE_ASK_PASSWORD_DIR=$dir/ask shown session '\n' | tr -d "'")' | grep -q 'Press Enter'"
rm "$dir/ask/ask.x"
echo "$me user wayland active yes" > "$dir/sessions"; echo "systemd-cryptsetup@data.service loaded activating start" > "$dir/unlock"
: > "$dir/systemctl-calls"; timeout 20 sh "$guard" page disk "$me" 1 < /dev/null
check "the failed desktop itself, still ending, does not keep SDDM on" grep -q 'stop sddm' "$dir/systemctl-calls"
rm "$dir/unlock"
printf '0::/user.slice/user-1000.slice/session-7.scope\n' > "$dir/cgroup"; rm -f "$dir/runs"
RAYE_CGROUP=$dir/cgroup RAYE_DESKTOP_SESSION=$dir/refuse wl 9000 3
check "the page is told which session failed" grep -q "page session $me 7\$" "$dir/runs"
echo "other user wayland online no" > "$dir/sessions"; : > "$dir/systemctl-calls"; page disk '' > /dev/null; rm "$dir/sessions"
check "SDDM is not stopped under somebody else's desktop" sh -c "! grep -q sddm '$dir/systemctl-calls'"

# Automatic sign-in: SDDM repeats it only with Relogin, and then the page holds it
auto() { # relogin
    printf '[Autologin]\nUser=me\nRelogin=%s\n' "$1" > "$dir/sddm.conf"; rm -f "$dir/runs" "$dir/pages"; fresh
    pam open_session sddm-autologin wayland KDE 9000
    RAYE_DESKTOP_SESSION=$dir/refuse RAYE_SDDM_CONF="$dir/none $dir/sddm.conf" pam close_session sddm-autologin wayland KDE 9003
}
auto false
check "automatic sign-in that fails: the page, over the sign-in screen" sh -c "[ '$(pages)' = session ] && grep -q -- --no-block '$dir/runs'"
auto true
check "repeated by SDDM: each try waits for a key" sh -c "[ '$(pages)' = again ] && grep -q -- '--wait' '$dir/runs'"

names() { sed -n 's/.*--unit=\([^ ]*\).*/\1/p' "$dir/runs"; }
one=$(names); auto false
check "a waiting page does not take the place of another kind" test "$one" != "$(names)"
# one page on the terminal: the end of another one there would show what is typed
: > "$dir/systemctl-calls"; auto false
others=$(echo $(grep 'stop raye-screen-page' "$dir/systemctl-calls"))
check "the other pages on that terminal are ended first" test "$others" = "stop raye-screen-page-again.service stop raye-screen-page-greeter.service"
check "in a few seconds" grep -q "TimeoutStopSec=5" "$dir/runs"
printf '#!/bin/sh\nexit 1\n' > "$dir/fake-run"; auto true
check "a page that is there already is waited for" grep -q "is-active raye-screen-page-again.service" "$dir/systemctl-calls"
fresh; wl 9000 -500
check "a clock set back is no failure" test -z "$(calls)"

# KWin that never started: the session that waits for it is ended
cp "$(readlink -f /bin/sh)" "$dir/waits"
ended() { # service result
    "$dir/waits" -c "sleep 3; :" & p=$!
    SERVICE_RESULT=$1 RAYE_GUARD_COMPOSITOR_WAIT=0 RAYE_STARTPLASMA="$dir/waits" sh "$guard" compositor
    sleep 0.3; if kill -0 "$p" 2>/dev/null; then kill "$p"; wait "$p" 2>/dev/null; return 1; fi
    wait "$p" 2>/dev/null; return 0
}
check "a KWin that failed ends the session" ended exit-code
check "an ordinary end of KWin does not" sh -c "! false" && ! ended success && echo "ok nothing is ended after success" || failed=1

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
