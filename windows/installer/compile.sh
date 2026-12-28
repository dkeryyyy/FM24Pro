#!/bin/bash
set -euo pipefail
: "${ZIG:=zig}" "${ZSTD_LIB:?Path to Zstandard 1.5.7 lib folder}" "${OUT:?Build output path}"
cd "$(dirname "$0")"
"$ZIG" cc -target x86_64-windows-gnu -std=c11 -O2 -g0 -municode -Wl,--subsystem,windows -DZSTD_DISABLE_ASM=1 \
  -I"$OUT" -I"$ZSTD_LIB" FM24Pro.c "$ZSTD_LIB"/{common,decompress}/*.c \
  -lbcrypt -lcomdlg32 -lshell32 -lole32 -luser32 -o "$OUT/FM24Pro.exe"
