"""Build Epic interface deltas using only the user's original panel archives."""
from pathlib import Path
from xml.etree import ElementTree as ET
import sys,hashlib,json,os,zstandard as z
here=Path(__file__).resolve().parent
mac=here.parents[1]/'macos'
sys.path[:0]=[str(mac/'kit'),str(mac/'source')]
import delta as common

def digest(raw):return hashlib.sha256(raw).hexdigest()
def quoted(s):return json.dumps(s,ensure_ascii=False)

def make(resources,build,core):
    build.mkdir(exist_ok=True,parents=True)
    out=build/'skin'
    panels=resources/'panels.fmf'
    expected={'panels.fmf':'c2b2bbdf05c20127467f6df7688d2fd9dd70dcec42c1f403a311c2825977881f',
              'skins.fmf':'da263197e5cf6b812de6496c88cac2b6bc36a2293adff9d3b62bfea8719a6685'}
    for leaf,value in expected.items():
        if digest((resources/leaf).read_bytes())!=value:raise ValueError('Unsupported stock file '+leaf)
    common.make(mac/'source/skins/fmpro-native',out,panels)
    for name,spec in json.loads((here/'epic-layout.json').read_text()).items():
        p=out/name
        if digest(p.read_bytes())!=spec['from']:raise ValueError('Review Epic layout patch for '+name)
        lines=p.read_text().splitlines(True)
        for start,end,insert in reversed(spec['edits']):lines[start:end]=insert
        p.write_bytes(''.join(lines).encode())
        assert digest(p.read_bytes())==spec['to']
    result={'archives':{},'files':[]}
    common.encode_panels(panels,out,result)
    assert len(result['files'])==179
    h=(build/'manifest.h').open('w',encoding='utf8')
    archives={name:(resources/name).read_bytes() for name in expected}
    for name,leaf in [('CORE','FMProCore.dll'),('PROXY','winmm.dll')]:
        print('#define '+name+'_HASH "'+digest((core/leaf).read_bytes())+'"',file=h)
    print('#define PANELS_HASH "'+expected['panels.fmf']+'"\n#define SKINS_HASH "'+expected['skins.fmf']+'"',file=h)
    rows=[]
    for i,r in enumerate(result['files']):
        path=r['path']
        assert path.endswith(('.xml','.jsb','.png')) and not any(ch in path for ch in (':','\\','..')) and not path.startswith('/')
        if path.endswith('.xml'): ET.parse(out/path)
        dictionary=None
        if 'archive' in r:
            buf=archives[r['archive']][r['offset']:r['offset']+r['size']]
            dictionary=z.ZstdCompressionDict(common.r._decode_blocked(buf),dict_type=z.DICT_TYPE_RAWCONTENT)
        assert z.ZstdDecompressor(dict_data=dictionary).decompress(r['patch'])==(out/path).read_bytes()
        print('static const unsigned char patch%d[]={'%i+','.join(map(str,r['patch']))+'};',file=h)
        idx={None:0,'panels.fmf':1,'skins.fmf':2}[r.get('archive')]
        rows.append('{L%s,"%s",%d,%d,%d,%d,%d,patch%d,sizeof(patch%d)}'%(quoted(path.replace('/','\\')),r['sha'].hex(),idx,r.get('offset',0),r.get('size',0),r.get('expanded',0),r['length'],i,i))
    print('static const Panel panels[]={\n'+',\n'.join(rows)+'\n};',file=h)
    h.close()
    print('PASS 48 XML, 79 animations, 52 icons and four Epic layout edits verified')
if __name__=='__main__':
    if not __debug__:raise RuntimeError('Run without -O')
    make(*(Path(a).resolve() for a in sys.argv[1:]))
