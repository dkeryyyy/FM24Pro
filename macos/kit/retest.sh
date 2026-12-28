#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export T="$PWD" PYTHONPATH="$PWD/source" PYTHONDONTWRITEBYTECODE=1
: "${ORIG:?set ORIG to the original game directory}"
export TMPDIR="$T/tests/"
src="$T/tests/clean/玩家 A's Mac/Games/FootballManager24"
if [[ ! -d "$src" ]]; then
  mkdir -p "$src"
  cp -cR "$ORIG/fm.app" "$ORIG/data" "$src/"
  : > "$src/epic.txt"
fi
clang -O2 -target arm64-apple-macos13 -I source/host/fm24 kit/host_test.c -o build/host_test
codesign --force --timestamp=none -s - --options runtime --entitlements kit/runtime.plist build/host_test
python3 kit/matrix.py
