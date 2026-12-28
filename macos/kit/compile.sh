#!/bin/bash
set -euo pipefail
python3 - <<'PY'
import hashlib,pathlib
b=hashlib.sha256(pathlib.Path('build/ui.delta').read_bytes()).digest()
pathlib.Path('build/identity.h').write_text('static const unsigned char identity[] = {'+','.join(map(str,b))+'};\n')
PY
clang -target arm64-apple-macos13 -fobjc-arc -fvisibility=hidden -Wall -Wextra -Werror -O2 -Ibuild -Ibuild/zstd-1.5.7/lib kit/fmcheck.m build/zstd13/zstd.a -framework Foundation -Wl,-dead_strip -o build/portable/fmcheck
strip -x build/portable/fmcheck
codesign --force --sign - --timestamp=none build/portable/fmcheck
cp build/ui.delta build/portable
