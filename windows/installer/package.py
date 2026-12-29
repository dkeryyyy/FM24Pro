"""Package only explicit player-facing files, independent of the build cache."""
import hashlib,sys,zipfile
from pathlib import Path
here=Path(__file__).resolve().parent
src=here.parents[1]
ui,core,out=[Path(p).resolve() for p in sys.argv[1:]]
name='FM24Pro-0.1.2-windows-epic-x64'
out.mkdir(parents=True,exist_ok=True)
zip_path=out/(name+'.zip')
payload={'FM24Pro.exe':ui/'FM24Pro.exe','Files/FMProCore.dll':core/'FMProCore.dll',
         'Files/winmm.dll':core/'winmm.dll','先读我.txt':here/'先读我.txt','README.md':here/'README.md',
         '功能说明.md':src/'docs/features.md','LICENSE':src/'LICENSE',
         'THIRD_PARTY_NOTICES.md':src/'THIRD_PARTY_NOTICES.md',
         'licenses/Zstandard-LICENSE.txt':src/'licenses/Zstandard-LICENSE.txt'}
with zipfile.ZipFile(zip_path,'w') as zf:
    for leaf,path in payload.items():
        data=path.read_bytes()
        if leaf == 'README.md':
            data=data.replace(b'../../docs/features.md','功能说明.md'.encode())
        if leaf.endswith('.txt') and leaf.startswith('先读我'):
            data=b'\xef\xbb\xbf'+data.replace(b'\n',b'\r\n')
        if leaf.endswith(('.dll','.exe')):
            if data[:2]!=b'MZ' or b'/Users/' in data or b'FM24Pro-WinTest' in data:
                raise ValueError(leaf)
        info=zipfile.ZipInfo(name+'/'+leaf,(2026,12,24,0,0,0))
        info.external_attr=0o100644<<16
        zf.writestr(info,data,zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(zip_path) as bundle:
    assert bundle.testzip() is None
(out/'SHA256SUMS').write_text(hashlib.sha256(zip_path.read_bytes()).hexdigest()+'  '+zip_path.name+'\n')
print(zip_path.name,zip_path.stat().st_size)
