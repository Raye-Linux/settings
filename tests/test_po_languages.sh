#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Settings exists in Spanish, German, Brazilian Portuguese and Italian:
# every French message has a translation in each, with the same
# placeholders. The checks themselves are in po_languages.py.
set -u
SOURCE_DIR=${SOURCE_DIR:-$(cd "$(dirname "$0")/.." && pwd)}
exec python3 "$SOURCE_DIR/tests/po_languages.py"
