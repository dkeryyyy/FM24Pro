from pathlib import Path
import subprocess as sp, tempfile, shutil, os, hashlib, json, sys, shlex, zipfile, time
import xml.etree.ElementTree as ET
T=Path.cwd()
src=T/"tests/clean/玩家 A's Mac/Games/FootballManager24"
pkg=T/'artifacts/FM24Pro-0.1.2-macos-epic-arm64.zip'
test=Path(tempfile.mkdtemp(prefix='release-',dir=T/'tests'))
print('working',test)
sp.run(['ditto','-x','-k',pkg,test],check=True)
kit=test/pkg.stem
install=kit/'安装补丁.command'
launch=kit/'启动补丁版.command'
uninstall=kit/'卸载补丁.command'
checks=[]
def ok(s):
    checks.append(s)
    print(f'{len(checks):02d} PASS {s}',flush=True)
def fingerprint(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def cp(src,dest):
    dest.parent.mkdir(parents=True,exist_ok=True)
    sp.run(['/bin/cp','-cR',src,dest],check=True)
def shell(cmd,*args,data='',success=True,contains=None,envx=None):
    e=dict(env)
    if envx: e.update(envx)
    p=sp.run([cmd,*args],input=data,env=e,cwd=home,text=True,stdout=sp.PIPE,stderr=sp.STDOUT,timeout=80)
    assert (p.returncode==0)==success and (not contains or contains in p.stdout),(cmd,args,p.returncode,p.stdout)
    return p.stdout
def fixture(which):
    global home,env,store,run,ui,save,user
    home=test/(which+" 玩家 A's Mac")
    (home/'Temp').mkdir(parents=True)
    env=dict(HOME=str(home),TMPDIR=str(home/'Temp')+'/',PATH='/bin:/usr/bin:/usr/sbin:/sbin',USER='player',LANG='zh_CN.UTF-8')
    store=home/'Library/Application Support/FM24Pro/0.1.2'
    run=store/'Runtime'
    user=store/'User Data'
    ui=user/'skins/fm24pro_012'
    save=user/'games/test.fm'
def validate():
    assert not list(store.glob('.install.*')) and not (store/'.working').exists()
    assert not list(store.glob('.startup.*'))
    expected=Path((T/'build/expected-path').read_text().strip())
    for suffix, count in (('xml',48),('jsb',79),('png',52)):
        paths=list(expected.rglob('*.'+suffix))
        assert len(paths)==len(list(ui.rglob('*.'+suffix)))==count
        for path in paths:
            dest=ui/path.relative_to(expected)
            if suffix=='xml':
                ET.parse(dest)
            assert path.read_bytes()==dest.read_bytes(),dest
    shell(launch,'--verify',contains='文件完整性通过')
    for binary in ['fmcheck','phase.dylib','fm.app']:
        shell('/usr/bin/codesign','--verify','--strict',run/binary)
    assert not (store/'.working').exists()
def game_hash(game):
    return [fingerprint(game/k) for k in ['fm.app/Contents/MacOS/fm','fm.app/Contents/Info.plist','fm.app/Contents/_CodeSignature/CodeResources','data/game/panels.fmf','data/game/skins.fmf']]
def fake_start(channel):
    # Only the two files inside this disposable test home are instrumented. Never call LaunchServices or a client.
    fake=home/'.local/bin/legendary'
    fake.parent.mkdir(parents=True,exist_ok=True)
    fake.write_text("""#!/usr/bin/python3
import sys,shlex,os,subprocess
a=sys.argv
assert a[1:3]==['launch','da2038ef19e94554898056d79168b3f8']
wrapper=shlex.split(a[a.index('--wrapper')+1])
assert len(wrapper)==1 and wrapper[0].endswith('/Runtime/boot.zsh')
subprocess.run([*wrapper,a[a.index('--override-exe')+1],'dummy argument (test)'],check=True)
""")
    fake.chmod(0o755)
    f=home/'fake-open'
    f.write_text(r'''#!/usr/bin/python3
import sys,json,os
from pathlib import Path
p=Path(os.environ['FMPRO_START_LOG'])
assert sys.argv[sys.argv.index('--stderr')+1]==str(p)
p.write_text(''.join('[FMPro] '+line+'\n' for line in ['FM24 right tactics drag loaded','FM24 tactics roles loaded','FM24 dual phase engine loaded','match tactics drafts loaded','FM24 individual training roles loaded','FM24 progression loaded (mode=hybrid)'] if not (os.environ.get('PARTIAL') and 'engine' in line)))
Path(os.environ['HOME'],'client.json').write_text(json.dumps(sys.argv[1:]))
''')
    f.chmod(0o755)
    original=(run/'boot.zsh').read_text()
    adapted=original.replace('/usr/bin/pgrep -x fm','/usr/bin/false').replace('/usr/bin/open','"$HOME/fake-open"')
    assert '/usr/bin/open' not in adapted and 'fake-open' in adapted
    (run/'boot.zsh').write_text(adapted)
    script=kit/'mock.command'
    code=launch.read_text().replace('/usr/bin/pgrep -x fm','/usr/bin/false')
    script.write_text(code.replace("/usr/bin/pgrep -ix 'steam_osx|steam'",'/usr/bin/false'))
    script.chmod(0o755)
    if channel=='Steam':
        shell(script,success=False,contains='请打开 Steam')
        ok('Steam requires active Steam client')
        fake.unlink()
    script.write_text(code.replace("/usr/bin/pgrep -ix 'steam_osx|steam'",'/usr/bin/true'))
    try:
        shell(script,contains='成长模块已加载')
        args=json.loads((home/'client.json').read_text())
        assert args[args.index('-a')+1]==str(run/'fm.app')
        assert args[-1]==f'--user_data_location={user}'
        assert f'FMPRO_REPLAY_DIR={user}/fmpro-replay-history' in args
        assert f'DYLD_INSERT_LIBRARIES={run}/phase.dylib' in args
        if channel=='Steam':
            assert 'SteamGameId=2252570' in args and 'SteamAppId=2252570' in args and len(args[args.index('--args')+1:])==1
        else:
            assert args[-2]=='dummy argument (test)' and not any('Steam' in x for x in args)
        ok(channel+' mock client and mock open, exact arguments, spaces and apostrophe')
        shell(script,success=False,contains='未确认全部功能',envx={'PARTIAL':'1'})
        ok(channel+' simulated missing engine marker reported')
        assert not list(store.glob('.startup.*')) and not (store/'.working').exists()
    finally:
        (run/'boot.zsh').write_text(original)
        script.unlink()
        if fake.exists():fake.unlink()
def retained():
    for name in ['test.fm','test.fm.fmpro-oop','test.fm.fmpro-training']:
        assert (save.parent/name).read_bytes()==b'test save'
    assert (user/'fmpro-replay-history/keep.fmr').read_bytes()==b'replay'
    assert (user/'tactics/other.fmf').read_text()=='keep'
    assert (user/'skins/another_skin/skin_config.xml').read_text()=='keep'
    assert (home/'Library/Application Support/Sports Interactive/Football Manager 2024/games/original.fm').read_text()=='keep'
def saves():
    base=home/'Library/Application Support/Sports Interactive/Football Manager 2024/games'
    base.mkdir(parents=True,exist_ok=True);(base/'original.fm').write_text('keep')
    for name in ['test.fm','test.fm.fmpro-oop','test.fm.fmpro-training']:
        (save.parent/name).write_bytes(b'test save')
    (user/'fmpro-replay-history').mkdir()
    (user/'fmpro-replay-history/keep.fmr').write_bytes(b'replay')
    (user/'tactics/other.fmf').write_text('keep')
    (user/'skins/another_skin').mkdir()
    (user/'skins/another_skin/skin_config.xml').write_text('keep')
for f in [install,launch,uninstall,kit/'Files/fmcheck',kit/'Files/boot.zsh']:
    assert os.access(f,os.X_OK),f
with zipfile.ZipFile(pkg) as z:
    assert z.testzip() is None
    assert not any(any(mark in x for mark in ['.app/','.DS_Store','.git/','__MACOSX','__pycache__','.fmf','.png','.json','.log']) for x in z.namelist())
ok('ZIP extraction, executable permissions, file scope')
fixture('Epic')
old_files={}
for version in ('0.1.0', '0.1.1'):
    old=store.parent/version/'User Data'
    old_skin=old/'skins'/('fm24pro_'+version.replace('.',''))/'.fm24pro'
    for f in (old_skin,old/'games/keep.fm'):
        f.parent.mkdir(parents=True,exist_ok=True)
        old_files[f]=('FM24Pro-'+version).encode()
        f.write_bytes(old_files[f])
assert '已保留 0.1.1' in shell(uninstall,contains='已保留 0.1.0')
game=home/'Games/FootballManager24'
cp(src,game)
baseline=game_hash(game)
shell(install,'--check',contains='Epic  ·')
assert not store.exists()
ok('Epic discovery and non-writing preflight')
upgrade=shell(install,contains='安装成功')
assert '已保留 0.1.0' in upgrade and '已保留 0.1.1' in upgrade
validate()
assert (run/'epic.txt').exists() and not (run/'.egstore').exists()
ok('Epic clean installation from full unmodified Mac copy, 48 XML, 79 animations, 52 icons, signatures and lock cleanup')
saves()
lib=run/'phase.dylib'
shell(T/'build/host_test',lib,envx={'DYLD_INSERT_LIBRARIES':str(lib)},contains='PASS isolated test host')
ok('signed non-game host loads extracted native library, checks runtime entitlement')
import fcntl
with (store/'.operation').open('a') as lock:
    fcntl.flock(lock,fcntl.LOCK_EX)
    shell(install,success=False,contains='另一个补丁操作')
validate()
ok('conflicting operation refused, automatic lock release')
old=lib.read_bytes()
lib.write_bytes(old[:-256])
shell(launch,'--verify',success=False,contains='签名校验失败')
lib.write_bytes(old)
validate()
ok('changed engine rejected and re-check after recovery')
fake_start('Epic')
shell(install,contains='旧版已停用')
validate();retained()
ok('reinstall preserves saves, sidecars, tactics, unrelated skins')
assert list(store.glob('已停用-*/Runtime/fm.app'))
tmp=kit/'Files/ui.delta'
original=tmp.read_bytes()
tmp.write_bytes(original[:-2])
shell(install,success=False,contains='差异文件受损')
tmp.write_bytes(original)
validate();retained()
ok('corrupt delta refused without touching previous installation')
bad=game/'data/game/panels.fmf'
raw=bad.read_bytes()
bad.write_bytes(raw[:-1])
shell(install,success=False,contains='不匹配的原版界面资源')
bad.write_bytes(raw)
validate();retained()
ok('incompatible stock panels rejected with stage cleanup')
file=ui/'skin_config.xml'
good=file.read_bytes();file.write_bytes(good+b' ')
shell(launch,'--verify',success=False,contains='功能文件校验失败')
file.write_bytes(good)
ok('changed installed XML detected')
for suffix in ('jsb','png'):
    asset=next((ui/'graphics').rglob('*.'+suffix))
    data=asset.read_bytes()
    asset.write_bytes(data[:-1])
    shell(launch,'--verify',success=False,contains='功能文件校验失败')
    asset.write_bytes(data)
    shell(launch,'--verify',contains='文件完整性通过')
    ok('modified '+suffix+' detected and verified after restoration')
shell(uninstall,data='\n')
validate();retained()
shell(uninstall,data='Y\n',contains='卸载完成')
assert not run.exists() and not ui.exists()
retained()
shell(uninstall,contains='没有已安装')
assert all(f.read_bytes()==data for f,data in old_files.items())
ok('0.1.0 and 0.1.1 skins and saves preserved across upgrade and removal')
assert game_hash(game)==baseline
ok('cancel, uninstall, repeat uninstall, preserved original and saves')
ui.mkdir();(ui/'mine').write_text('keep')
shell(install,success=False,contains='同名的其他目录')
assert (ui/'mine').read_text()=='keep' and not (store/'.working').exists()
ok('unowned destination protected')
fixture('Steam')
steam=home/'Library/Application Support/Steam/steamapps'
steam.mkdir(parents=True)
lib=test/"External Library 测试"
game=lib/'steamapps/common/Football Manager 2024'
cp(src,game); (game/'epic.txt').unlink()
(steam/'libraryfolders.vdf').write_text('"libraryfolders"\n{\n "1"\n {\n  "path"    "'+str(lib)+'"\n }\n}\n')
(lib/'steamapps/appmanifest_2252570.acf').write_text('"AppState"\n{\n "appid" "2252570"\n "installdir" "Football Manager 2024"\n}\n')
shell(install,contains='Steam  ·')
validate()
assert (run/'store').read_text().strip()=='Steam' and not (run/'epic.txt').exists() and not (run/'.egstore').exists()
assert not (home/'.local').exists()
ok('Steam external library fixture, same verified ARM build, no Epic files')
fake_start('Steam')
cp(game,home/'Games/FootballManager24')
(home/'Games/FootballManager24/epic.txt').touch()
shell(install,'--check',data='2\n',contains='Epic  ·')
shell(install,'--check',data='1\n',contains='Steam  ·')
ok('two stores detected, explicit choice')
shell(uninstall,data='y\n')
assert not run.exists() and not ui.exists() and game_hash(game)==baseline
ok('Steam fixture uninstall and original file comparison')
fixture('default-steam')
std=home/'Library/Application Support/Steam/steamapps/common/Football Manager 2024'
cp(game,std)
shell(install,'--check',contains='Steam  ·')
assert not store.exists()
ok('Steam default library without manifest')
fixture('manual')
shell(install,'--check',data=shlex.quote(str(game/'fm.app'))+' \n',contains='Steam  ·')
shell(install,'--check',data=str(game).replace(' ','\\ ')+' \n',contains='Steam  ·')
ok('quoted dragged fm.app and escaped folder without automatic discovery')
shell(install,home,success=False,contains='目录里需要同时包含')
assert not store.exists()
ok('invalid directory refused')
exe=game/'fm.app/Contents/MacOS/fm'
from struct import unpack_from
with exe.open('r+b') as f:
    header=f.read(128)
    base=next(unpack_from('>I',header,16+i*20)[0] for i in range(unpack_from('>I',header,4)[0]) if unpack_from('>I',header,8+i*20)[0]==0x100000c)
    f.seek(base+0x100000); b=f.read(1)
    f.seek(base+0x100000);f.write(bytes([b[0]^1]))
shell(kit/'Files/fmcheck','probe',game,kit/'Files','-','-',success=False,contains='程序尚未适配')
shell(install,game,success=False,contains='签名未通过')
assert not store.exists()
ok('different executable text refused even at same UUID, version and build')
print(f'{len(checks)} release checks passed')

