"""Produce a functional skin from local stock resources and encode only the changes."""
from pathlib import Path
import hashlib, io, os, plistlib, struct, sys, tempfile
from xml.etree import ElementTree as ET
import zstandard as z
from scripts import build_fmpro_dual_experiment as s
from fmpro import resource_archive as r
from tools.role_visuals import verified_assets

def digest(b): return hashlib.sha256(b).digest()

def executable_text(binary):
    for i in range(struct.unpack_from(">I", binary, 4)[0]):
        cpu, _, a, size, _ = struct.unpack_from(">5I", binary, 8 + 20*i)
        if cpu == 0x0100000c: break
    else: raise ValueError('ARM64 missing')
    index = a + 32
    uuid = text = None
    for _ in range(struct.unpack_from('<I',binary,a+16)[0]):
        cmd, n = struct.unpack_from('<II',binary,index)
        if cmd == 27: uuid = binary[index+8:index+24]
        if cmd == 25 and binary[index+8:index+24].rstrip(b'\0') == b'__TEXT':
            for j in range(struct.unpack_from('<I',binary,index+64)[0]):
                o = index + 72 + 80*j
                if binary[o:o+16].rstrip(b'\0') == b'__text':
                    length, offset = struct.unpack_from('<QI', binary, o+40)
                    assert offset + length <= size
                    text = digest(binary[a+offset:a+offset+length])
        index += n
    assert uuid.hex() == 'd710f6fa6aca32bb99fe451cee8dfa3d' and text
    return uuid,text

def make(base, out, panels):
    s.build_native_panels(base, out, panels)
    def read(path):
        return ET.parse(out/path, parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))).getroot()
    cfg=read('skin_config.xml')
    for k,v in dict(name='FM24Pro 0.1.1',skin_name='fm24pro_011',version='0.1.1',author='FM24Pro',
                    description='有球与无球阵型、战术职责和个人训练',required_version='24.4.2').items():
        cfg.find(f"./string[@id='{k}']").set('value',v)
    s.dual._write(out/'skin_config.xml',cfg)
    # The standard skin ships both trait pictures and the animation column.
    menu, row = read(s.ROLES_PANEL), read(s.ROLE_ROW_PANEL)
    for tree, node_ids in ((menu, ('fmRP', 'fmRN', 'rPAN', 'dude')), (row, ('fRI0', 'fRI1', 'fmSR'))):
        for ident in node_ids:
            assert tree.find(f".//*[@id='{ident}']") is not None, ident
    assert read(s.GRAPHICS_CONFIG).find(".//record[@type='json'][@value='true']") is not None
    for p in out.rglob('*'):
        if p.is_dir(): continue
        assert p.suffix=='.xml'
        for node in ET.parse(p).iter():
            file=node.get('file','')
            if '/fmpro ' in file: assert (out/'panels'/(file+'.xml')).is_file(), file

    for rel, data in verified_assets():
        path = out / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def generate(game, engine, dest, out):
    panels = game/'data/game/panels.fmf'
    make(Path('source/skins/fmpro-native'),out,panels)
    uuid,code=executable_text((game/'fm.app/Contents/MacOS/fm').read_bytes())
    result=dict(uuid=uuid,code=code,engine=digest(engine.read_bytes()),archives={},files=[])
    encode_panels(panels,out,result)
    dest.write_bytes(plistlib.dumps(result,fmt=plistlib.FMT_BINARY))
    print(len(result["files"]),'files, delta bytes',dest.stat().st_size)

def encode_panels(panels,out,result):
    single=s.dual.single_skin
    team=s.dual.team_instructions_skin
    pro=s.dual.profile_skin
    paths = sorted(p.relative_to(out).as_posix() for p in out.rglob('*.xml'))
    assert len(paths)==48
    lookup = {k:('skins/fm/'+k if k.startswith('sections/') else k) for k in paths}
    for target,src in [(s.dual.MATCH_RIGHT_CARD,s.dual.OVERVIEW_CARD),(s.dual.PHASES[1][1],s.dual.PITCH),
        (team.CAREER_MINI,team.STOCK_MINI),(team.CAREER_CONTAINER,team.STOCK_CONTAINER),
        (team.CAREER_IP,team.STOCK_IP),(team.CAREER_OOP,team.STOCK_OOP),
        (pro.COMPARISON_PITCH,pro.PITCH_SOURCE),(pro.PLANNER_SIDEBAR,'panels/'+pro.PLANNER_SOURCE+'.xml'),
        (pro.ROLES,pro.INDICATOR),*((k,'panels/'+v+'.xml') for k,v in pro.REPORT_TEMPLATES.items())]:
        lookup['panels/'+target+'.xml']=src
    entries={}
    for archive in ('panels.fmf','skins.fmf'):
        blob=(panels.parent/archive).read_bytes()
        assert blob[r.HDR-1]==3
        result['archives'][archive]=digest(blob)
        offset=struct.unpack_from('<Q',blob,9)[0]+2*r.FOOT_HDR
        idx=io.BytesIO(r._decode_blocked(blob[offset:]))
        records={}
        r._index_directory(idx,'',set(lookup.values()),records)
        for name,(o,n,d) in records.items():
            o+=r.HDR
            raw=r._decode_blocked(blob[o:o+n])
            assert len(raw)==d
            entries[name]=(dict(archive=archive,offset=o,size=n,expanded=d),raw)
    for name in paths:
        target=(out/name).read_bytes()
        meta,original=entries.get(lookup[name],({},b''))
        if not original: print('new',name)
        dictionary=z.ZstdCompressionDict(original,dict_type=z.DICT_TYPE_RAWCONTENT) if original else None
        delta=z.ZstdCompressor(level=16,dict_data=dictionary).compress(target)
        result['files'].append(dict(path=name,sha=digest(target),length=len(target),patch=delta,**meta))

    # Only the XML differences use the game as a dictionary. Artwork is self-contained.
    for name,data in verified_assets():
        assert data == (out / name).read_bytes(), name
        result['files'].append(dict(path=name, sha=digest(data), length=len(data),
                                    patch=z.ZstdCompressor(level=12).compress(data)))
    assert len(result['files']) == 179


if __name__=='__main__':
    generate(Path(os.environ['ORIG']),Path('build/portable/phase.dylib'),Path('build/ui.delta'),Path(sys.argv[1]))
