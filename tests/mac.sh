#!/bin/bash
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
src="$root/macos/source"
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
cd "$temp"
export HOME="$temp" CFFIXED_USER_HOME="$temp"
for t in "$src"/tests/test_fm24_*.c; do
  name=$(basename "$t" .c)
  set -- "$t"
  if grep -q "fm24_phase_drag.c" "$t"; then set -- "$t" "$src/host/fm24/fm24_progression_arm64.s"; fi
  clang -std=c11 -fblocks -O1 -UNDEBUG -I"$src/host/fm24" -I"$src/host" \
    "$@" -lexpat -o "$name"
  "./$name"
  echo "PASS $name"
done
