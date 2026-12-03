#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
portal=/usr/libexec/raye-settings/device-portal

finish() {
    status=$?
    trap - EXIT
    if [ "$status" -ne 0 ]; then
        journalctl --user -u raye-device-portal.socket -u raye-device-portal.service -n 30 --no-pager >&2
    fi
    "$portal" disable || status=1
    exit "$status"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM

"$portal" enable || exit 1
code=$(curl --insecure --silent --show-error --noproxy '*' --output /dev/null \
    --write-out '%{http_code}' --max-time 10 https://127.0.0.1:50443/) || exit 1
case $code in
    [1-5][0-9][0-9]) echo "HTTPS answered with HTTP $code" ;;
    *) echo "Invalid HTTPS response: $code" >&2; exit 1 ;;
esac
