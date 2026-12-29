import shutil,zipfile,sys,pathlib,os,hashlib
from pathlib import Path
name='FM24Pro-0.1.2-macos-epic-arm64'
out=Path('artifacts')
rows={
    '先读我.txt':'kit/先读我.txt',
    'LICENSE':'../LICENSE','THIRD_PARTY_NOTICES.md':'../THIRD_PARTY_NOTICES.md',
    'licenses/Zstandard-LICENSE.txt':'../licenses/Zstandard-LICENSE.txt',
    '功能说明.md':'../docs/features.md',
    '安装补丁.command':'kit/install.command','启动补丁版.command':'kit/launch.command','卸载补丁.command':'kit/uninstall.command',
    'Files/runtime.plist':'kit/runtime.plist','Files/boot.zsh':'kit/boot.zsh','Files/common.zsh':'kit/common.zsh',
    **{'Files/'+p:'build/portable/'+p for p in ['fmcheck','phase.dylib','ui.delta']},
    
}
if '--test' not in sys.argv: rows['README.md']='kit/README.md'
with zipfile.ZipFile(out/(name+'.zip'),'w') as z:
    for member,src in rows.items():
        data=Path(src).read_bytes()
        if member == 'README.md':
            data=data.replace(b'../../docs/features.md','功能说明.md'.encode())
        assert not any(x in data for x in [b'FM24Pro-Patch/',b'.egstore/',b'FM24Pro-Backups/',b'codex-clipboard-',b'LEGENDARY_CONFIG_PATH=']),member
        item=zipfile.ZipInfo(name+'/'+member,(2026,12,22,0,1,0))
        item.create_system=3
        item.external_attr=(0o100755 if member.endswith(('.command','.zsh','.dylib','fmcheck')) else 0o100644)<<16
        z.writestr(item,data,zipfile.ZIP_DEFLATED,compresslevel=9)
zip_path=out/(name+'.zip')
sha=hashlib.sha256(zip_path.read_bytes()).hexdigest()
(out/'SHA256SUMS').write_text(sha+'  '+zip_path.name+'\n')
print(zip_path,zip_path.stat().st_size,sha)
