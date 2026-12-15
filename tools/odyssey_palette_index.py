"""Index the first body texture in each installed battle color. No artwork is exported."""
import re,struct
from pathlib import Path
from rush_archive import cache, source, toc,target
index={n:(o,z) for n,o,z in toc(target)}
entries=re.findall(r'\{ (\d+), "(\d+)" \}, // (\w+)',(source/'rotation_skins.inc').read_text(encoding='utf8'))
assert len(entries)==52
with target.open('rb') as f, (cache/"odyssey-colors.index").open("w",encoding="utf8") as out:
    print(target.resolve(),file=out)
    count=0
    for first,models,code in entries:
        assert int(first)==count
        for i in models:
            body=code[:4]+i+'1'
            print(body,end=' ',file=out)
            for j in range(4):
                o,z=index[f'data/spc/{body}col{j}.xfbin']
                f.seek(o)
                header=f.read(8192)
                pos=header.index(b'NTP3')
                codec=header[pos+35]
                w,h=struct.unpack_from('>HH',header,pos+36)
                assert codec in (0,2) and w%4==0 and h%4==0
                size=w*h//(2 if codec==0 else 1)
                assert pos+96+size<=z
                print(o+pos+96,codec,w,h,end=' ',file=out)
            print(file=out)
            count+=1
    print(count,"indexed outfits")
