#!/bin/bash
# Run on a macOS development host. Input is the game's data/game folder.
set -euo pipefail
cd "$(dirname "$0")"
: "${FM24_DATA:?Set FM24_DATA to the full path of data/game}"
: "${ZIG:=zig}"
ZIG=$(command -v "$ZIG")
export ZIG PYTHONDONTWRITEBYTECODE=1
[[ "$("$ZIG" version)" == 0.14.1 ]] || { echo 'Use Zig 0.14.1';exit 1; }
mkdir -p build artifacts
if [[ ! -f build/zstd.tgz ]]; then
   curl -q -fsSL https://codeload.github.com/facebook/zstd/tar.gz/refs/tags/v1.5.7 -o build/zstd.tgz
fi
echo '37d7284556b20954e56e1ca85b80226768902e2edabd3b649e9e72c0c9012ee3  build/zstd.tgz' | shasum -a 256 -c -
stage=$(mktemp -d "$PWD/build/windows.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
tar -xf build/zstd.tgz -C "$stage" zstd-1.5.7/lib zstd-1.5.7/LICENSE
cmp "$stage/zstd-1.5.7/LICENSE" ../licenses/Zstandard-LICENSE.txt
cp -R src win-full-port win-hook-proto win-ui-logic "$stage/"
export OUT="$stage/ui" ZSTD_LIB="$stage/zstd-1.5.7/lib"
unset FM24PRO_CORE_ONLY
(cd "$stage/win-hook-proto" && sh build.sh)
python3 installer/build_ui.py "$FM24_DATA" "$OUT" "$stage/win-hook-proto"
bash installer/compile.sh
python3 installer/package.py "$OUT" "$stage/win-hook-proto" artifacts
