"""Convert a player's extracted PS3 Anime pack into a private PS4 texture cache.

Import matching color layers from data0.cpk. Keep the native eyes,
mask channels, normals, specular maps, model and gameplay data.
"""
from pathlib import Path
from PIL import Image
import io
import os
import re
import struct
import sys
import tempfile

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here if (here/'rush_archive.py').exists() else here.parent/'tools'))
from rush_archive import toc

ARCHIVES = (('dataRegion0.cpk', 2839002912), ('dataRegion1.cpk', 1341546560),
            ('data0.cpk', 3114292848))
FORMATS = ('DXT1', 'DXT3', 'DXT5')


def assets(path, folder, suffix):
    return {name[len(folder):]: (offset, size) for name, offset, size in toc(path)
            if name.startswith(folder) and re.fullmatch(suffix, name[len(folder):])}


def texture_pages(data):
    """Resolve each NUCC texture chunk through its page-local map."""
    if len(data)<68 or data[:4]!=b'NUCC':
        raise ValueError('Expected uncompressed XFBIN')
    nt,lt,np,lp,nn,ln,count,map_size,indices,refs=struct.unpack_from('>10I',data,28)
    maps=(68+lt+lp+ln+3)&~3
    table=maps+map_size+refs*8
    pos=28+struct.unpack_from('>I',data,16)[0]
    if map_size!=count*12 or pos!=table+indices*4 or pos>len(data):
        raise ValueError('Invalid texture map')
    types=data[68:68+lt].split(b'\0')
    names=data[68+lt+lp:68+lt+lp+ln].split(b'\0')
    if len(types)<=nt or len(names)<=nn:
        raise ValueError('Missing NUCC strings')
    page=0
    while pos<len(data):
        if pos+12>len(data):
            raise ValueError('Truncated chunk header')
        length,local=struct.unpack_from('>II',data,pos)
        end=pos+12+length
        if end>len(data) or page+local>=indices:
            raise ValueError('Invalid chunk bounds')
        index=struct.unpack_from('>I',data,table+4*(page+local))[0]
        if index>=count:
            raise ValueError('Invalid chunk index')
        kind,path,name=struct.unpack_from('>III',data,maps+index*12)
        if kind>=nt or path>=np or name>=nn:
            raise ValueError('Invalid texture reference')
        if types[kind]==b'nuccChunkPage':
            if length<8:
                raise ValueError('Truncated page')
            page+=struct.unpack_from('>I',data,pos+12)[0]
        elif types[kind]==b'nuccChunkTexture':
            if length<92 or data[pos+24:pos+32]!=b'NTP3\x01\x00\x00\x01':
                raise ValueError('Unsupported texture page')
            yield names[name].decode('ascii'),pos+24,end
        pos=end


def diffuse(name):
    # Iris whites, eyelashes, cutouts, normals and specular maps belong
    # to the PS4 material. Only the named color layer may be imported.
    return bool(re.fullmatch(r't_\w+_d_#[0-9]+',name) and
                not re.search(r'iris|eye|pupil|sclera|lash',name,re.I))


def textures(stream, entry, donor=False):
    offset, size = entry
    if not (0 < size < 96*1024*1024):
        raise ValueError('Unexpected model size')
    stream.seek(offset)
    data = stream.read(size)
    if len(data)!=size:
        raise ValueError('Truncated model')
    result = {}
    for name,p,end in texture_pages(data):
        if not diffuse(name):
            continue
        if name in result:
            raise ValueError('Ambiguous texture name '+name)
        size = struct.unpack_from('>I', data, p+24)[0]
        levels, fmt, w, h = struct.unpack_from('>4H', data, p+32)
        if fmt not in (0, 1, 2, 17) or not 0 < levels <= 16 or not 0 < w*h <= 33554432:
            raise ValueError('Unsupported texture format')
        base = data.index(b'GIDX', p+64, min(end,p+208))+16
        spans = struct.unpack_from('>'+str(levels)+'I', data, p+64) if levels>1 else (size,)
        if donor and sum(spans)!=size and spans[0]<=size:
            spans = (spans[0],)
            size = spans[0]
        if sum(spans)!=size or base+size>end:
            raise ValueError('Invalid mip sizes')
        result[name]=(offset+base, w, h, fmt, spans, data[base:base+size])
    return result


def decode_top(texture):
    _, w, h, fmt, spans, pixels = texture
    if fmt==17:
        return Image.frombytes('RGBA',(w,h),pixels,'raw','ARGB')
    return Image.frombytes('RGBA',(w,h),pixels[:spans[0]],'bcn',(fmt+1,))


def preserve_mask(block, original):
    # DXT3 and DXT5 store eight mask bytes before each RGB block.
    if len(block)!=len(original) or len(block)%16:
        raise ValueError('Invalid alpha block length')
    out=bytearray(block)
    for i in range(8):
        out[i::16]=original[i::16]
    return bytes(out)


def convert(source, target):
    _, w, h, fmt, spans, pixels = source
    _, tw, th, mode, levels, original = target
    if pixels == original or (w,h,fmt)==(tw,th,mode) and pixels[:spans[0]]==original[:levels[0]]:
        return None
    # Allow rounding in scaled art. Never stretch a different UV layout.
    if abs(w*th-h*tw)>max(tw,th) or mode not in (0,1,2):
        return None
    image=decode_top(source)
    if image.size!=(tw,th):
        image=image.resize((tw,th),Image.Resampling.LANCZOS)
    alpha=image.getchannel('A')
    if alpha.getextrema()[0]==0:
        # Fill missing donor pixels from the corresponding game surface.
        image=Image.composite(image,decode_top(target),alpha.point(lambda v: 255 if v else 0))
    if mode==0:
        # BC1 cutouts have no independent alpha block.
        if decode_top(target).getchannel('A').getextrema()[0]!=255:
            return None
        image=image.convert('RGB')
    else:
        image.putalpha(255)
    out=bytearray()
    for length in levels:
        if image.size!=(tw,th):
            image=image.resize((tw,th),Image.Resampling.LANCZOS)
        with io.BytesIO() as dds:
            image.save(dds,format='DDS',pixel_format=FORMATS[mode])
            block=dds.getvalue()[128:]
        if len(block)>length or length-len(block)>=16:
            raise ValueError('Unexpected DXT size')
        if mode:
            block=preserve_mask(block,original[len(out):len(out)+len(block)])
        out.extend(block.ljust(length,b'\0'))
        tw,th=max(1,tw//2),max(1,th//2)
    return bytes(out)


def build(game, pack, cache):
    stock=game/'data'/'sim'/'data0.cpk'
    donor=pack/'data0.cpk'
    if stock.stat().st_size!=ARCHIVES[2][1]:
        raise ValueError('Anime textures need the original EU 1.00 archives.')
    if donor.stat().st_size!=3446158128:
        raise ValueError('Choose the extracted Anime data archives version 0.1.')
    cache.parent.mkdir(parents=True,exist_ok=True)
    suffix=r'\w+col[0-3]\.xfbin'
    src=assets(donor,'data/spc/',suffix)
    dst=assets(stock,'data/spc/',suffix)
    changed=count=0
    print('Preparing Anime colors with original eyes and material masks...',flush=True)
    with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
        temp=Path(tmp)/'pack.tmp'
        with temp.open('wb') as output,donor.open('rb') as donor_file,stock.open('rb') as base_file:
            output.write(b'RUSHAT01')
            for model in sorted(src.keys() & dst.keys(),key=lambda n:dst[n][0]):
                original=textures(base_file,dst[model])
                other=textures(donor_file,src[model],True)
                seen=False
                for name,target in original.items():
                    if name not in other:
                        continue
                    data=convert(other[name],target)
                    if data is None:
                        continue
                    if len(data)!=len(target[-1]):
                        raise ValueError('Texture length mismatch')
                    output.write(struct.pack('<III',3,target[0],len(data)))
                    output.write(data)
                    seen=True
                    count+=1
                changed+=seen
        if count!=161 or temp.stat().st_size!=228870932:
            raise ValueError('Unexpected Anime 0.1 color layout. Check the pack and EU game version.')
        os.replace(temp,cache)
    print('Anime colors:',changed,'models,',count,'color layers',flush=True)
    return {'data0.cpk':(changed,count)}


def prepare(game, folder, cache):
    import shutil
    import subprocess
    import zipfile
    names = [('data0.cpk',3446158128,2115498447),('dataRegion0.cpk',2065186344,1779658160)]
    if (folder/'data0.cpk').is_file():
        return build(game,folder,cache)
    filename = 'Data cpks-10-0-1-1702437458.zip'
    options = (folder/filename, Path.home()/'Downloads'/filename)
    archive = next((f for f in options if f.is_file()),None)
    if not archive and cache.with_name('anime.cache').is_file():
        print('Rush: old Anime cache skipped. Using original textures until you restore '+filename+
              ' in Downloads or the launcher mods folder.',flush=True)
        return
    if not archive:
        raise FileNotFoundError('Put '+filename+' in Downloads or the launcher mods folder, or turn off Anime textures.')
    with zipfile.ZipFile(archive) as source:
        if sorted((f.filename,f.file_size,f.CRC) for f in source.infolist())!=names:
            raise ValueError('Expected the Anime 0.1 ZIP with the two original data archives.')
    # The supplied pack uses Deflate64, which Python zipfile cannot extract.
    exe = Path(os.environ.get('ProgramFiles','C:/Program Files'))/'7-Zip'/'7z.exe'
    if not exe.is_file():
        raise FileNotFoundError('Install 7-Zip or extract Anime data0.cpk into the launcher mods folder.')
    cache.parent.mkdir(parents=True,exist_ok=True)
    if shutil.disk_usage(cache.parent).free < 4*1024**3:
        raise OSError('Allow 4 GiB free for the first Anime texture conversion.')
    with tempfile.TemporaryDirectory(dir=cache.parent) as work:
        subprocess.run([str(exe),'e',str(archive),'-o'+work,'-aos','-bsp0','data0.cpk'],
                       creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),check=True)
        return build(game,Path(work),cache)


if __name__=='__main__':
    prepare(*(Path(p).resolve() for p in sys.argv[1:]))
