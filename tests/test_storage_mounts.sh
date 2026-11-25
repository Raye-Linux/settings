#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Storage must never ask every mount for its size: an automount share
# that does not answer froze the page for a minute. The drives come
# from the text of mountinfo (diskMounts), the disks alone are asked.
set -u
SOURCE_DIR=${SOURCE_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
cd "$SOURCE_DIR" || exit 1
fail=0
# code only: comments may name the call they avoid
code=$(sed -e 's://.*$::' src/backends/storage.cpp)
if printf '%s\n' "$code" | grep -q 'mountedVolumes'; then
    echo "FAIL: storage.cpp asks every mount (QStorageInfo::mountedVolumes)"
    fail=1
fi
if ! printf '%s\n' "$code" | grep -q 'diskMounts(text)'; then
    echo "FAIL: storage.cpp does not read its drives from mountinfo"
    fail=1
fi
[ "$fail" = 0 ] && echo "storage reads its drives from mountinfo"
exit "$fail"
