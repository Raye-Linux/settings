#!/bin/sh
# A WireGuard .conf double-clicked in Files opens Settings' Add VPN
# dialog: its own file kind (found by content, no other .conf changes),
# an entry that starts raye-settings --import-vpn, and the install rules.
set -u
src=${SOURCE_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
fails=0
ok() { printf 'ok - %s\n' "$1"; }
fail() { printf 'FAIL - %s\n' "$1"; fails=$((fails + 1)); }

entry=$src/data/org.raye.settings.vpn-import.desktop
xml=$src/data/mime/raye-wireguard.xml
type=application/x-wireguard-config

grep -q '^Exec=raye-settings --import-vpn %f$' "$entry" 2>/dev/null \
    && ok "the entry hands the file to raye-settings --import-vpn" \
    || fail "the entry hands the file to raye-settings --import-vpn"
grep -q "^MimeType=$type;\$" "$entry" 2>/dev/null && ok "the entry opens $type" || fail "the entry opens $type"
grep -q '^NoDisplay=true$' "$entry" 2>/dev/null && ok "the entry stays out of the menu" || fail "the entry stays out of the menu"
grep -q '^Name\[fr\]=' "$entry" 2>/dev/null && grep -q '^Comment\[fr\]=' "$entry" \
    && ok "the entry is in French too" || fail "the entry is in French too"
grep -q 'xml:lang="fr"' "$xml" 2>/dev/null && ok "the file kind is named in French" || fail "the file kind is named in French"
grep -q 'mime/packages' "$src/CMakeLists.txt" && grep -q 'raye-wireguard.xml' "$src/CMakeLists.txt" \
    && ok "CMake installs the file kind" || fail "CMake installs the file kind"
grep -q 'VpnImportRequest.take()' "$src/src/qml/pages/network/VpnPage.qml" && grep -q 'function openWith' "$src/src/qml/pages/network/VpnAddDialog.qml" \
    && ok "the VPN page opens the Add dialog on the file asked for" || fail "the VPN page opens the Add dialog on the file asked for"
grep -q 'import-vpn' "$src/src/main.cpp" && ok "raye-settings knows --import-vpn" || fail "raye-settings knows --import-vpn"
# no glob: it would take over every .conf
grep -q '<glob' "$xml" 2>/dev/null && fail "the file kind has no glob" || ok "the file kind has no glob"

# the real shared-mime-info database, when it is here
if command -v update-mime-database >/dev/null 2>&1 && [ -r /usr/share/mime/packages/freedesktop.org.xml ]; then
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    mkdir -p "$work/mime/packages"
    cp /usr/share/mime/packages/freedesktop.org.xml "$xml" "$work/mime/packages/"
    update-mime-database "$work/mime" >/dev/null 2>&1
    printf '# from my provider\n[Interface]\nPrivateKey = x\n' > "$work/a.conf"
    printf 'server {\n  listen 80;\n}\n' > "$work/b.conf"
    printf '[Interface]\n' > "$work/c.txt"
    kind() { XDG_DATA_DIRS="$work" XDG_DATA_HOME="$work/none" xdg-mime query filetype "$1" 2>/dev/null; }
    if command -v xdg-mime >/dev/null 2>&1; then
        [ "$(kind "$work/a.conf")" = "$type" ] && ok "a WireGuard file is recognised" || fail "a WireGuard file is recognised ($(kind "$work/a.conf"))"
        [ "$(kind "$work/b.conf")" != "$type" ] && ok "another .conf is left alone" || fail "another .conf is left alone"
    else
        printf 'skip - xdg-mime is not here\n'
    fi
else
    printf 'skip - shared-mime-info tools are not here\n'
fi

[ "$fails" -eq 0 ]
