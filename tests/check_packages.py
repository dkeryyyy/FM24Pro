"""Verify 0.1.2 archives without executing their contents. Standard library only."""
import hashlib
import plistlib
from pathlib import Path
from struct import unpack_from
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PREFIX = 'FM24Pro-0.1.2-'
COMMON = {'README.md', '先读我.txt', '功能说明.md', 'LICENSE',
          'THIRD_PARTY_NOTICES.md', 'licenses/Zstandard-LICENSE.txt'}
MAC = {'安装补丁.command', '启动补丁版.command', '卸载补丁.command',
       'Files/runtime.plist', 'Files/boot.zsh', 'Files/common.zsh',
       'Files/fmcheck', 'Files/phase.dylib', 'Files/ui.delta'}
WIN = {'FM24Pro.exe', 'Files/FMProCore.dll', 'Files/winmm.dll'}


def require(ok, label):
    if not ok:
        raise ValueError(label)


def pe(data, proxy=False):
    """Check x64 PE32+ and compare the proxy's export table with winmm.def."""
    def u32(i):
        return unpack_from('<I', data, i)[0]

    def u16(i):
        return unpack_from('<H', data, i)[0]

    header = u32(60)
    opt = header + 24
    require(data[:2] == b'MZ' and data[header:header+4] == b'PE\0\0'
            and u16(header+4) == 0x8664 and u16(opt) == 0x20b, 'x64 PE')
    if not proxy:
        return
    sections = opt + u16(header+20)

    def offset(rva):
        for i in range(u16(header+6)):
            start = sections + i*40
            rel = rva - u32(start+12)
            if 0 <= rel < u32(start+16):
                return u32(start+20)+rel
        raise ValueError('RVA outside file')

    def string(rva):
        start = offset(rva)
        return data[start:data.index(b'\0', start)].decode('ascii')

    table, size = unpack_from('<II', data, opt+112)
    base, nfunc, nname, funcs, names, ords = unpack_from('<IIIIII', data, offset(table)+16)
    require(nname == 180 and nfunc == 180, 'export count')
    found = {}
    for i in range(nname):
        name = string(u32(offset(names)+4*i))
        j = u16(offset(ords)+2*i)
        target = u32(offset(funcs)+4*j)
        require(j < nfunc and table <= target < table+size, name)
        found[name] = (base+j, string(target))
    definitions = (ROOT/'windows/win-hook-proto/winmm.def').read_text(encoding='ascii')
    expected = {}
    for line in definitions.splitlines():
        if '=' in line:
            name, _, target, _, ordinal = line.split()
            expected[name] = (int(ordinal), target)
    require(len(found) == 180 and found == expected, 'winmm.def mismatch')
    print('PASS 180 forwarders, names, ordinals and targets')


def verify(path, payload):
    name = path.name
    entries = {path.stem+'/'+f for f in COMMON | payload}
    with zipfile.ZipFile(path) as archive:
        require(len(entries) == len(archive.infolist()) and entries == set(archive.namelist()), name)
        require(archive.testzip() is None, 'CRC '+name)
        assets = ROOT / 'assets/roles'
        manifests = (assets / 'SHA256SUMS').read_text(encoding='utf-8').splitlines()
        require(len(manifests) == 131, 'role assets count')
        if payload == MAC:
            spec = plistlib.loads(archive.read(path.stem+'/Files/ui.delta'))
            engine = archive.read(path.stem+'/Files/phase.dylib')
            require(hashlib.sha256(engine).digest() == spec['engine'], 'Mac engine digest')
            files = spec['files']
            require(len(files) == 179, 'Mac skin count')
            checks = {item['path']: item['sha'].hex() for item in files}
            for script in ('common.zsh', 'boot.zsh'):
                require(archive.read(path.stem+'/Files/'+script) ==
                        (ROOT/'macos/kit'/script).read_bytes(), script)
        else:
            installer = archive.read(path.stem+'/FM24Pro.exe')
            for marker in ('FM24Pro 0.1.2', 'fm24pro_012', '.fm24pro-012',
                           '.fm24pro-011', '.fm24pro-010'):
                require(marker.encode('utf-16-le') in installer, marker)
            for lib in ('FMProCore.dll', 'winmm.dll'):
                digest = hashlib.sha256(archive.read(path.stem+'/Files/'+lib)).hexdigest()
                require(digest.encode('ascii') in installer, 'installer digest '+lib)
        for line in manifests:
            digest, relative = line.split('  ', 1)
            require(hashlib.sha256((assets / relative).read_bytes()).hexdigest() == digest, relative)
            if payload == MAC:
                require(checks.get(relative) == digest, relative)
            else:
                require(digest.encode('ascii') in installer, relative)
                require(relative.replace('/', chr(92)).encode('utf-16-le') in installer, relative)
        print('PASS',len(manifests),'embedded graphics manifest entries')
        for entry in archive.infolist():
            leaf = entry.filename.split('/', 1)[1]
            mode = entry.external_attr >> 16
            require(mode & 0o170000 == 0o100000, leaf)
            data = archive.read(entry)
            if leaf.endswith(('.exe', '.dll')):
                pe(data, leaf == 'Files/winmm.dll')
            if leaf.endswith(('.command', '.zsh', 'fmcheck', '.dylib')):
                require(mode & 0o111, leaf)
            if leaf.endswith(('fmcheck', '.dylib')):
                require(unpack_from('<II', data) == (0xfeedfacf, 0x100000c), leaf)
            if leaf in COMMON:
                subdir = 'macos/kit' if payload == MAC else 'windows/installer'
                doc = {'README.md': subdir+'/README.md', '先读我.txt': subdir+'/先读我.txt',
                       '功能说明.md': 'docs/features.md'}.get(leaf, leaf)
                expected = (ROOT/doc).read_text(encoding='utf-8').replace('../../docs/features.md', '功能说明.md')
                require(data.decode('utf-8-sig').replace('\r\n', '\n') == expected, leaf)
    print('PASS', name, len(entries), 'files')


def main(folder):
    sums = {}
    for line in (folder/'SHA256SUMS').read_text(encoding='ascii').splitlines():
        digest, name = line.split()
        require(name not in sums, 'duplicate checksum')
        sums[name] = digest
    targets = {PREFIX+'macos-epic-arm64.zip': MAC, PREFIX+'windows-epic-x64.zip': WIN}
    require(sums.keys() == targets.keys(), 'unexpected checksum list')
    for name, payload in targets.items():
        path = folder/name
        require(hashlib.sha256(path.read_bytes()).hexdigest() == sums[name], 'SHA-256 '+name)
        verify(path, payload)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: python3 tests/check_packages.py FOLDER_WITH_BOTH_ZIPS')
    main(Path(sys.argv[1]))
