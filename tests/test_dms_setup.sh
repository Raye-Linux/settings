#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -u
SOURCE_DIR=${SOURCE_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
helper=$SOURCE_DIR/data/libexec/dms-setup
key=$SOURCE_DIR/data/apt/duxlabs-ppa.asc
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
failures=0
check() { if eval "$1"; then :; else failures=$((failures + 1)); echo "FAIL: $2"; fi; }

R=$tmp/r
log=$tmp/log
mkdir -p "$tmp/bin" "$R/etc"
printf 'VERSION_CODENAME=raye\nUBUNTU_CODENAME=resolute\n' > "$R/etc/os-release"
cat > "$tmp/bin/apt-get" <<FAKE
#!/bin/sh
echo "apt-get \$*" >> "$log"
for word in "\$@"; do [ "\$word" = "\$(cat "$tmp/fail" 2>/dev/null)" ] && exit 100; done
exit 0
FAKE
printf '#!/bin/sh\necho "systemctl $*" >> "%s"\n' "$log" > "$tmp/bin/systemctl"
chmod +x "$tmp/bin/apt-get" "$tmp/bin/systemctl"
run() { env -u PKEXEC_UID RAYE_ROOT="$R" RAYE_DMS_KEY="$key" PATH="$tmp/bin:$PATH" sh "$helper" "$@" 2>/dev/null; }
sources=$R/etc/apt/sources.list.d/raye-dms.sources
pins=$R/etc/apt/preferences.d/raye-dms

run install; check '[ $? -eq 0 ]' "install failed"
check '[ "$(grep -c "^URIs: https://ppa.launchpadcontent.net/duxlabs/" "$sources")" -eq 2 ]' "not the two Dux Labs PPAs"
check 'grep -q "duxlabs/dms/ubuntu" "$sources" && grep -q "duxlabs/dux-repo/ubuntu" "$sources"' "a PPA is missing"
check '[ "$(grep -c "^Suites: resolute$" "$sources")" -eq 2 ]' "not the suite of Ubuntu"
check '[ "$(grep -c "^Signed-By: $key$" "$sources")" -eq 2 ]' "a source is not held to the key"
check '! grep -qi "trusted" "$sources"' "a source skips the signature check"
check '[ "$(grep -c "^Pin-Priority: 100$" "$pins")" -eq 2 ]' "the PPAs are not held below Ubuntu"
check 'grep -q "o=LP-PPA-duxlabs-dms$" "$pins" && grep -q "o=LP-PPA-duxlabs-dux-repo$" "$pins"' "a PPA is not pinned"
check 'sed -n 1p "$log" | grep -q "^apt-get update .*sourcelist=$sources .*sourceparts=-"' "apt read every source"
check 'sed -n 2p "$log" | grep -q "^apt-get install .* dms$"' "dms was not installed"
check 'sed -n 3p "$log" | grep -qx "systemctl --global disable dms.service"' "dms would start in every session"

if command -v gpg >/dev/null 2>&1; then
    mkdir -m 700 "$tmp/gnupg"
    print=$(gpg --homedir "$tmp/gnupg" --show-keys --with-colons "$key" 2>/dev/null | awk -F: '$1 == "fpr" { print $10; exit }')
    check '[ "$print" = 6354D7C7146C2DD8F98892895ABFA2A5F21E824E ]' "not the Dux Labs PPA key: $print"
fi

: > "$log"; echo update > "$tmp/fail"
run install; check '[ $? -eq 3 ]' "an unreadable PPA was not reported"
check '! grep -q "^apt-get install" "$log"' "installed without reading the PPA"
: > "$log"; echo install > "$tmp/fail"
run install; check '[ $? -eq 4 ]' "a failed install was not reported"
check '! grep -q "^systemctl" "$log"' "went on after a failed install"
rm -f "$tmp/fail"

rm -rf "$R/etc/apt"; : > "$log"
env -u PKEXEC_UID RAYE_ROOT="$R" RAYE_DMS_KEY="$tmp/none" PATH="$tmp/bin:$PATH" sh "$helper" install 2>/dev/null
check '[ $? -eq 1 ] && [ ! -e "$sources" ] && [ ! -s "$log" ]' "a source was added without its key"

run 2>/dev/null; check '[ $? -eq 2 ]' "no word was accepted"
run remove 2>/dev/null; check '[ $? -eq 2 ]' "a wrong word was accepted"
run install now 2>/dev/null; check '[ $? -eq 2 ]' "an extra word was accepted"
env PKEXEC_UID=1000 RAYE_ROOT="$R" PATH="$tmp/bin:$PATH" sh "$helper" maybe 2>/dev/null
check '[ ! -e "$sources" ]' "pkexec run wrote into RAYE_ROOT"

[ "$failures" -eq 0 ] && echo "dms-setup helper: ok"
exit "$failures"
