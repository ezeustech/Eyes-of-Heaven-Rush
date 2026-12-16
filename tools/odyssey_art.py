"""Build a local UI cache from the installed EU data. Run from the repository root."""
import os, re, struct
from pathlib import Path
from PIL import Image
from rush_archive import cache, source, toc, target

def read(pack,offset,size):
    with pack.open('rb') as stream:
        stream.seek(offset)
        data=stream.read(size)
    # The sprite sheet is extracted offline, before the runtime file overlay.
    # Use the same translated title tiles in Odyssey and the native menu.
    overlay=os.environ.get('BB_RUSH_ENGLISH_CACHE')
    if overlay and pack.name=='dataRegion0.cpk' and offset==2667630592:
        with open(overlay,'rb') as patches:
            if patches.read(8)!=b'RUSHEN01':
                return data
            while header:=patches.read(12):
                if len(header)!=12:
                    break
                region,pos,n=struct.unpack('<III',header)
                start=pos-offset
                if not region and start>=0 and start+n<=len(data):
                    payload=patches.read(n)
                    if len(payload)==n:
                        data=data[:start]+payload+data[start+n:]
                else:
                    patches.seek(n,1)
    return data

def texture(file,index):
    data=read(*file)
    loc=list(re.finditer(b'NTP3',data))[index].start()
    width,height=struct.unpack_from('>HH',data,loc+36)
    codec={0:1,1:2,2:3}[data[loc+35]]
    return Image.frombytes('RGBA',(width,height),data[loc+96:],'bcn',(codec,))

packs={key:(cpk,off,n) for cpk in target.parent.glob('data*.cpk') for key,off,n in toc(cpk)
       if key.startswith('data/ui_hi/') or key=='data/spc/characode.bin.xfbin'}
roster=re.findall(rb'[0-9][a-z]{3}[0-9]{2}',read(*packs['data/spc/characode.bin.xfbin']))
ids=[int(x) for x in re.findall(r'\d+',(source/'rotation.hpp').read_text(encoding='utf8').split('int codes[]={')[1].split('}')[0])]
chars=[roster[i-1].decode() for i in ids]
def load(key,index=0):
    return texture(packs['data/ui_hi/'+key+'.xfbin'],index)

# Keep original UV coordinates. No resizing or compositing during extraction.
sprites={}
def add(key,first,indices):
    for i in indices:sprites[i]=load(key,i-first)
add('freebtl/freebtl',0,[2,3,5,7,12])
add('freebtl/eng/freebtl_txt',13,[14])
add('cmn/cmn_menu',15,[15,16])
add('cmn/xcmn00',28,[29,32,38,39,47,48,53,64,65,69,72])
add('cmn/PS4/cmn_button00',78,[78,80])
add('btlsel/vscmn/vscmn',89,[90,93,94,95])
add('btlsel/vscmn/vsdeco',99,[99,100,101])
add('btlsel/csel/csel',104,[122,123])
sprites[124]=load('adv/adv_skill',2)
for j,i in enumerate([16,3,13]):
    sprites[125+j]=load('supportitem_cutin/spt_item_%02d'%i)
for i,name in enumerate(chars):
    sprites[128+i]=load('charaicon/face_player/face_player_'+name)
assert len(chars)==52 and len(set(chars))==52
# Pack rows from the tallest down for one immutable GPU texture.
dest=(cache/'odyssey-art.bin')
with dest.with_suffix('.tmp').open('wb') as out:
    out.write(struct.pack('<4sII',b'EOH1',len(sprites),len(chars)))
    shelves=[]
    total=0
    for key,im in sorted(sprites.items(),key=lambda e:-e[1].height):
        w,h=im.size
        row=next((r for r in shelves if r[0]+w<=4096),None)
        if not row:
            row=[0,total]
            shelves.append(row)
            total+=h+2
        x,y=row
        out.write(struct.pack('<5I',key,x,y,w,h))
        out.write(im.tobytes())
        row[0]+=w+2
    print('atlas height',total)
    assert total<=4096
    # Append the CPU-only boss without shifting playable portrait indices.
    for name in chars+['bdio01']:
        artwork=load('charaicon/face_card/face_card_'+name)
        assert artwork.size==(1024,1024)
        out.write(artwork.tobytes())
dest.with_suffix('.tmp').replace(dest)
print('Cached',len(sprites),'sprites and',len(chars),'fighter illustrations.')
