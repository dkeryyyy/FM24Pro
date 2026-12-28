"""Regenerate the role header outside the checkout and check all four users."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
generator = root / 'macos/source/tools/generate_fm27_role_header.py'
targets = ('macos/source/host/fm24', 'windows/src/host/fm24',
           'windows/win-full-port/host/fm24', 'windows/win-ui-logic/src')

with tempfile.TemporaryDirectory() as temp:
    header = Path(temp) / 'fm27_role_catalog_data.h'
    subprocess.run([sys.executable, str(generator), '--output', str(header)], check=True)
    expected = header.read_bytes()
    for directory in targets:
        path = root / directory / header.name
        if path.read_bytes() != expected:
            raise SystemExit('Role catalog mismatch in ' + directory)
        print('PASS role catalog', directory)
