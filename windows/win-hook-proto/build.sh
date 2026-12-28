#!/bin/sh
# Cross-build the FM24Pro Windows x64 hook prototype with Zig 0.14.1.
# Run from this directory. Outputs FMProCore.dll and winmm.dll (proxy).
set -eu
ZIG="${ZIG:-../tools/zig}"
if [ ! -x "$ZIG" ]; then
    ZIG="$(command -v zig || true)"
fi
if [ -z "$ZIG" ]; then
    echo "zig not found; set ZIG=/path/to/zig" >&2
    exit 1
fi
TARGET=x86_64-windows-gnu
# Make the running build identifiable in the UI log even if an older copy
# was installed next to fm.exe. No DLL path is inferred from the test root.
BUILD_ID="$(date -u +%Y%m%dT%H%M%SZ)"
# FMProCore.dll carries the live dual-phase engine (work/src), the Windows
# SI control adapter (fm24pro_bridge.c) and cross-platform UI-1/2/3
# business logic (work/win-ui-logic/src: common/board/roles/stars). The engine
# requires -UNDEBUG (asserts on) and the Windows test_compat shim.
"$ZIG" cc -target "$TARGET" -shared -std=c11 -O1 -UNDEBUG -g0 -DFM24PRO_BUILD_ID=\"$BUILD_ID\" \
    -I ../win-full-port/host/fm24 \
    -I ../win-full-port/host \
    -I ../win-full-port/compat \
    -I ../win-full-port \
    -I ../src/host/fm24 \
    -I ../win-ui-logic \
    -I ../win-ui-logic/src \
    -include ../src/test_compat.h \
    fm24pro_bridge.c \
    ../win-full-port/ui3/fm24_profile.c \
    ../win-full-port/training/fm24_training.c \
    ../win-full-port/training/fm24_train_store.c \
    fm24pro_full_port.c \
    ../win-full-port/compat/preferences.c \
    ../win-ui-logic/src/common.c \
    ../win-ui-logic/src/board.c \
    ../win-ui-logic/src/roles.c \
    ../win-ui-logic/src/stars.c \
    -o FMProCore.dll
if [ "${FM24PRO_CORE_ONLY:-0}" = 1 ]; then
    echo "built FMProCore.dll ($TARGET) build=$BUILD_ID"
    exit 0
fi
# Proxy winmm.dll: forwards all 180 System32\winmm.dll exports via winmm.def and loads FMProCore.dll.
"$ZIG" cc -target "$TARGET" -shared -O2 -Wall proxy_winmm.c winmm.def -o winmm.dll
echo "built FMProCore.dll and winmm.dll ($TARGET)"
