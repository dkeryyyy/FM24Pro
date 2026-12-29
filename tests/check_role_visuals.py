"""Verify the shared role assets, UI slots and generated release layout."""
import io
from pathlib import Path
import sys
import tempfile
import unittest
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'macos/source'))
from tools import role_visuals as art

PANELS = Path(sys.argv.pop(1)) if len(sys.argv) == 2 else None


class RoleArtTest(unittest.TestCase):
    def test_slots(self):
        index = io.StringIO()
        art.write_index(index)
        self.assertEqual(index.getvalue(), (ROOT/'docs/role-assets-index.tsv').read_text(encoding='utf-8'))
        rows = list(art.slots())
        self.assertEqual(sum(r[0] == '有球' for r in rows), 40)
        self.assertEqual(sum(r[0] == '无球' for r in rows), 39)
        self.assertEqual(len({r[3] for r in rows}), 79)
        self.assertEqual(len({p for r in rows for p in (r[5],r[7]) if p}), 26)
        for row in rows:
            for path in (row[3],row[5],row[7]):
                if path:
                    self.assertTrue(path.startswith('graphics/') and '..' not in Path(path).parts)
        for folder in ('macos/source/host/fm24', 'windows/src/host/fm24',
                       'windows/win-full-port/host/fm24', 'windows/win-ui-logic/src'):
            header = ROOT / folder / 'fm27_role_catalog_data.h'
            source = header.read_text(encoding='utf-8')
            for row in rows:
                for path in (row[3],row[5],row[7]):
                    if path:
                        self.assertIn('"' + path[9:].removesuffix('.png') + '"', source, str(header))

    def test_assets(self):
        assets = dict(art.verified_assets())
        self.assertEqual(sum(n.endswith('.jsb') for n in assets), 79)
        self.assertEqual(sum(n.endswith('.png') for n in assets), 52)
        self.assertEqual(sum(n.endswith('@2x.png') for n in assets), 26)
        for name, raw in assets.items():
            if name.endswith('.png'):
                self.assertTrue(raw.startswith(bytes.fromhex('89504e470d0a1a0a')))
                size = 32 if name.endswith('@2x.png') else 16
                self.assertEqual(int.from_bytes(raw[16:20], 'big'),size)
                self.assertEqual(int.from_bytes(raw[20:24], 'big'),size)

    @unittest.skipUnless(PANELS, 'Supply local FM24 panels.fmf for the optional layout test')
    def test_layout(self):
        with tempfile.TemporaryDirectory() as tmp:
            sys.path.insert(0, str(ROOT / 'macos/kit'))
            import delta
            skin = Path(tmp) / 'test-skin'
            delta.make(ROOT/'macos/source/skins/fmpro-native', skin, PANELS)
            for name, raw in art.verified_assets():
                self.assertEqual((skin / name).read_bytes(),raw,name)
            files = [f for f in skin.rglob('*') if f.is_file()]
            self.assertEqual(len(files), 179)
            self.assertEqual(len(list(skin.rglob('*.xml'))), 48)
            files = [skin / name for name in (delta.s.ROLES_PANEL, delta.s.ROLE_ROW_PANEL,
                                               delta.s.GRAPHICS_CONFIG, 'skin_config.xml')]
            nodes = [node for f in files for node in ET.parse(f).iter()]
            for ident in ('fmRN','rPAN','fmRP','fRI0','fRI1','fRT0','fRT1','fmSR','dude'):
                self.assertEqual(sum(n.get('id') == ident for n in nodes), 1, ident)
            config = ET.parse(skin/'skin_config.xml')
            for key, value in [('name', 'FM24Pro 0.1.2'), ('skin_name', 'fm24pro_012'), ('version', '0.1.2')]:
                self.assertEqual(config.find(f"./string[@id='{key}']").get('value'), value)
            self.assertTrue(any(n.get('type')=='json' and n.get('value')=='true' for n in nodes))



if __name__ == '__main__':
    unittest.main()
