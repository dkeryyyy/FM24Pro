"""Map the role catalog to the shared, integrity-checked visual resources."""
import argparse
import csv
from pathlib import Path
import sys
import hashlib

SOURCE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SOURCE))
from fmpro.fm27_role_catalog import load_catalog
from tools.generate_fm27_role_header import animation_stem

ASSETS = SOURCE.parents[1] / 'assets/roles'


def slots():
    catalog = load_catalog()
    for phase, label in (('in_possession', '有球'), ('out_of_possession', '无球')):
        for key, role in sorted(catalog['roles'][phase].items()):
            stem = animation_stem(phase, role)
            traits = role['role_traits']
            if not stem or len(traits) > 2:
                raise ValueError('Review artwork slots for ' + key)
            row = [label, role['chinese'], key, 'graphics/ui animations/role/' + stem]
            for trait in traits:
                path = catalog['role_trait_icons'][trait['icon_id']]['skin_path']
                row.extend((trait['label']['chinese'], 'graphics/' + path + '.png'))
            yield row + [''] * (8 - len(row))


def write_index(stream):
    out = csv.writer(stream, delimiter='\t', lineterminator='\n')
    out.writerow(('阶段', '职责', '标识', '动图路径（不含扩展名）', '特征一',
                  '图标一', '特征二', '图标二'))
    out.writerows(slots())


def asset_names():
    names = set()
    for row in slots():
        names.add(row[3] + '.jsb')
        for icon in (row[5], row[7]):
            if icon:
                names.update((icon, icon[:-4] + '@2x.png'))
    return names


def verified_assets(root=ASSETS):
    """Only list known catalog files. Keep resource names relative to the skin."""
    sums = {}
    for line in (root / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
        sha, name = line.split('  ', 1)
        if name in sums or not name.startswith('graphics/') or '..' in Path(name).parts:
            raise ValueError('Invalid or duplicate skin path: ' + name)
        sums[name] = sha
    if len(sums) != 131 or set(sums) != asset_names():
        raise ValueError('Expected 79 animations and 26 pairs of icons matching the catalog')
    for name, sha in sorted(sums.items()):
        path = root / name
        if path.is_symlink() or not path.resolve().is_relative_to(root.resolve()):
            raise ValueError('Unexpected link: ' + name)
        data = path.read_bytes()
        if not data or hashlib.sha256(data).hexdigest() != sha:
            raise ValueError('Role resource checksum mismatch: ' + name)
        yield name, data


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--index', action='store_true', help='Write artwork slots as UTF-8 TSV')
    if parser.parse_args().index:
        sys.stdout.reconfigure(encoding='utf-8')
        write_index(sys.stdout)
    else:
        print('PASS', sum(1 for _ in verified_assets()), 'role assets')
