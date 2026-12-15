"""Cache the original costume thumbnails for this installed EU game.
Run from the repository root with the same environment as odyssey_art.py.
"""
import re,struct
from pathlib import Path
from PIL import Image
from rush_archive import cache, source, toc,target

def read(f,o,z):
    with f.open('rb') as fp:
        fp.seek(o)
        return fp.read(z)

packs={n:(f,o,z) for f in target.parent.glob('data*.cpk') for n,o,z in toc(f)
       if n.startswith(('data/spc/PS4/','data/ui_hi/charaicon/image/model/'))
       or n.endswith(('characode.bin.xfbin','CustomizeCostumeParam.bin.xfbin'))}
roster=re.findall(rb'[0-9][a-z]{3}[0-9]{2}',read(*packs['data/spc/characode.bin.xfbin']))
ids=[int(x) for x in re.findall(r'\d+',(source/'rotation.hpp').read_text(encoding='utf8').split('int codes[]={')[1].split('}')[0])]
chars=[roster[i-1].decode() for i in ids]
def records():
    b=read(*packs['data/param/PS4/customize/CustomizeCostumeParam.bin.xfbin'])
    start=b.index(struct.pack('<I',1000))+16
    count=struct.unpack_from('<I',b,start-12)[0]
    def string(at):
        return b[at+struct.unpack_from('<Q',b,at)[0]:].split(b'\0')[0].decode()
    for i in range(count):
        p=start+i*32
        _,index,kind,_=struct.unpack_from('<4i',b,p)
        code,model=string(p+16),string(p+24)
        # The two alternate fighters share base body files.
        body=code[:4]+str(index)+'1'
        if kind in (1,4) and 'data/spc/PS4/'+body+'bod1.xfbin' in packs:
            yield code,index,model

def decode(name):
    b=read(*packs['data/ui_hi/charaicon/image/model/'+name+'.xfbin'])
    n=b.index(b'NTP3')
    assert b[n+35]==0 and struct.unpack_from('>HH',b,n+36)==(512,512)
    return Image.frombytes('RGBA',(512,512),b[n+96:],'bcn',(1,)).tobytes()

dest=(cache/'odyssey-skins.bin')
models=list(records())
colors={n for n,_,_ in toc(target) if n.startswith('data/spc/') and 'col' in n}
for code,index,_ in models:
    if code not in chars:
        continue
    for color in range(4):
        asset=f'data/spc/{code[:4]}{index}1col{color}.xfbin'
        if asset not in colors:
            raise ValueError(f'{code} costume {index} lacks {asset}')
rows=[]
with dest.with_suffix('.tmp').open('wb') as f:
    f.write(b'SKN1')
    count=0
    for code in chars:
        choices=sorted((i,m) for c,i,m in models if c==code)
        assert choices[0][0]==0 and len(choices)<=10
        rows.append('    { '+str(count)+', "'+''.join(str(i) for i,m in choices)+'" }, // '+code)
        for i,m in choices:
            f.write(decode(m))
            count+=1
dest.with_suffix('.tmp').replace(dest)
(cache/'rotation_skins.inc').write_text('// Local EU model IDs and thumbnail offsets from tools/odyssey_skins.py\n'+'\n'.join(rows)+'\n')
print(len(chars),'fighters,',count,'costume entries.')
