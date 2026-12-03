#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
SOURCE_DIR=${SOURCE_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
options='PrivateDevices|ProtectKernelModules|ProtectKernelLogs|ProtectClock|PrivateUsers|CapabilityBoundingSet|AmbientCapabilities'
status=0
grep -nE "^[[:space:]]*($options)[[:space:]]*=" \
    "$SOURCE_DIR"/portal/units/*.service "$SOURCE_DIR"/data/systemd/user/*.service || status=$?
case $status in
    0) echo "Unsupported options in systemd user services"; exit 1 ;;
    1) echo "ok" ;;
    *) exit "$status" ;;
esac
