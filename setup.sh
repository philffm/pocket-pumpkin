#!/usr/bin/env bash
# Installs a zig-based cross compiler (no crosstool-ng build needed).
# Static musl binaries run on any Kindle (hard-float ARM, 5.x firmware).
set -e
python3 -m venv "${ZIGENV:-$HOME/zigenv}"
"${ZIGENV:-$HOME/zigenv}/bin/pip" install -q ziglang
echo "zig $("${ZIGENV:-$HOME/zigenv}/bin/python" -m ziglang version) ready"
