#!/bin/bash
# Run in macos/ with source/ and ORIG pointing to stock FM24.
set -euo pipefail
cd "$(dirname "$0")/.."
export T="$PWD" PYTHONPATH="$PWD/source" PYTHONDONTWRITEBYTECODE=1
: "${ORIG:?set ORIG to the original game directory}"
mkdir -p build/portable build/zstd13 artifacts tests
export TMPDIR="$T/tests/"
if [[ ! -e build/zstd.tgz ]]; then
  curl -q -fsSL --max-time 90 https://codeload.github.com/facebook/zstd/tar.gz/refs/tags/v1.5.7 -o build/zstd.tgz
fi
echo '37d7284556b20954e56e1ca85b80226768902e2edabd3b649e9e72c0c9012ee3  build/zstd.tgz' | shasum -a 256 -c -
tar -xf build/zstd.tgz -C build zstd-1.5.7/lib zstd-1.5.7/LICENSE
(
 cd build/zstd13
 clang -target arm64-apple-macos13 -O2 -fvisibility=hidden -DZSTD_DISABLE_ASM=1 -c ../zstd-1.5.7/lib/{common,decompress}/*.c
 ar rcs zstd.a *.o
)
bash kit/phase-build.sh
panel_dir=$(mktemp -d "$T/build/xml.XXXXXXXX")
python3 kit/delta.py "$panel_dir/skin"
bash kit/compile.sh
build/portable/fmcheck build "$ORIG" build/portable "$panel_dir/generated" -
diff -qr "$panel_dir/skin" "$panel_dir/generated"
printf '%s\n' "$panel_dir/skin" > build/expected-path
python3 kit/package.py
