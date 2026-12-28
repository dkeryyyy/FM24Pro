#!/bin/bash
set -euo pipefail
mkdir -p build/portable
# Only the community build gets one startup line, never enable per-frame tracing.
python3 - <<'PY'
from pathlib import Path
src=Path('source/host/fm24/fm24_phase_drag.c').read_text()
marker='    if (pe_log) {\n        fprintf(pe_log, "hook=46c0eb8'
assert src.count(marker)==1
src=src.replace(marker,'    fputs(ok && pe_enabled ? "[FMPro] FM24 dual phase engine loaded\\n" : "[FMPro] FM24 dual phase engine unavailable\\n", stderr);\n'+marker)
Path('build/phase_release.c').write_text(src)
PY
clang -target arm64-apple-macos13 -std=c11 -O2 -Wall -Wextra -Werror -I source/host/fm24 -dynamiclib -install_name @rpath/phase.dylib build/phase_release.c source/host/fm24/fm24_progression_arm64.s -lexpat -o build/portable/phase.dylib
codesign --force --sign - --timestamp=none build/portable/phase.dylib
codesign --verify --strict build/portable/phase.dylib
