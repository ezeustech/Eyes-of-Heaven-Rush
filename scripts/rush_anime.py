"""Convert a player's extracted PS3 Anime pack into a private PS4 texture cache.

Never mount the donor archives. Only body/material texture payloads are
eligible. Keep PS4 model, collision, animation, language and script data.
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


def textures(stream, entry, donor=False):
    offset, size = entry
    if not (0 < size < 96*1024*1024):
        raise ValueError('Unexpected model size')
    stream.seek(offset)
    data = stream.read(size)
    if len(data) != size or not data.startswith(b'NUCC'):
        raise ValueError('Expected uncompressed XFBIN')
    result = []
    for found in re.finditer(b'NTP3\x01\x00\x00\x01', data):
        p = found.start()
        size = struct.unpack_from('>I', data, p+24)[0]
        levels, fmt, w, h = struct.unpack_from('>4H', data, p+32)
        if fmt not in (0, 1, 2, 17) or not 0 < levels <= 16 or not 0 < w*h <= 33554432:
            raise ValueError('Unsupported texture format')
        base = data.index(b'GIDX', p+64, p+208)+16
        spans = struct.unpack_from('>'+str(levels)+'I', data, p+64) if levels>1 else (size,)
        # One PS3 mip chain omits the final block padding. Decode the
        # valid top level and regenerate the complete PS4 chain.
        if donor and sum(spans)!=size and spans[0]<=size:
            spans = (spans[0],)
            size = spans[0]
        if sum(spans) != size or base+size > len(data):
            raise ValueError('Invalid mip sizes')
        result.append((offset+base, w, h, fmt, spans, data[base:base+size]))
    return result


def convert(source, target):
    _, w, h, fmt, spans, pixels = source
    _, tw, th, mode, levels, original = target
    if pixels == original or (w,h,fmt)==(tw,th,mode) and pixels[:spans[0]]==original[:levels[0]]:
        return None
    if (w,h,fmt,spans)==(tw,th,mode,levels):
        return pixels
    if fmt==17:
        # PS3 A8R8G8B8. BC1 destinations have no separate alpha channel.
        image = Image.frombytes('RGBA',(w,h),pixels,'raw','ARGB')
    else:
        image = Image.frombytes('RGBA',(w,h),pixels[:spans[0]],'bcn',(fmt+1,))
    if mode==0:
        image = image.convert('RGB')
    out = bytearray()
    for length in levels:
        if image.size != (tw,th):
            image = image.resize((tw,th), Image.Resampling.LANCZOS)
        with io.BytesIO() as dds:
            image.save(dds, format='DDS', pixel_format=FORMATS[mode])
            block = dds.getvalue()[128:]
        if len(block)>length or length-len(block)>=16:
            raise ValueError('Unexpected DXT size')
        out.extend(block.ljust(length,b'\0'))
        tw, th = max(1,tw//2), max(1,th//2)
    return bytes(out)


def matching(name, src, dst):
    if len(src)==len(dst):
        return src
    # The pack adds separate meshes to a few costumes. Map the existing
    # PS4 body textures only, never the extra glove or mask materials.
    indices = {'1jnt01col0.xfbin': (0,1), '5kcr01bod1.xfbin': (1,2),
               '6ans01bod1.xfbin': (0,1), '8jsk01bod1.xfbin': (1,2)}
    if name not in indices or len(dst)!=2:
        raise ValueError('Unknown texture layout for '+name)
    return [src[i] for i in indices[name]]


def build(game, pack, cache):
    stock = game/'data'/'sim'
    if any((stock/n).stat().st_size!=size for n,size in ARCHIVES):
        raise ValueError('Anime textures need the original EU 1.00 archives.')
    if (pack/'data0.cpk').stat().st_size!=3446158128 or (pack/'dataRegion0.cpk').stat().st_size!=2065186344:
        raise ValueError('Choose the extracted Anime data archives version 0.1.')
    cache.parent.mkdir(parents=True,exist_ok=True)
    stats = {}
    with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
        temp = Path(tmp)/'pack.tmp'
        with temp.open('wb') as output:
            output.write(b'RUSHAT01')
            for index,(name,_) in enumerate(ARCHIVES,1):
                color = index==3
                donor = pack/('data0.cpk' if color else 'dataRegion0.cpk')
                suffix = r'\w+col[0-3]\.xfbin' if color else r'\w+bod1\.xfbin'
                src = assets(donor, 'data/spc/' if color else 'data/spc/PS3/',suffix)
                folder = ('data/spc/PS4/','data/spc_reduction/PS4/','data/spc/')[index-1]
                dst = assets(stock/name,folder,suffix)
                changed = count = 0
                print('Reading',name,len(dst),'models',flush=True)
                with donor.open('rb') as donor_file, (stock/name).open('rb') as base_file:
                    for model in sorted(src.keys() & dst.keys(),key=lambda n:dst[n][0]):
                        original = textures(base_file,dst[model])
                        other = matching(model,textures(donor_file,src[model],True),original)
                        seen = False
                        for a,b in zip(other,original):
                            data = convert(a,b)
                            if data is None:
                                continue
                            if len(data)!=len(b[-1]):
                                raise ValueError('Texture length mismatch')
                            output.write(struct.pack('<III',index,b[0],len(data)))
                            output.write(data)
                            seen = True
                            count += 1
                        changed += seen
                stats[name] = (changed,count)
                print(name,changed,'models',count,'texture payloads',flush=True)
            if not all(n for n,c in stats.values()):
                raise ValueError('No compatible textures found')
        os.replace(temp,cache)
    return stats


def prepare(game, folder, cache):
    import shutil
    import subprocess
    import zipfile
    names = [('data0.cpk',3446158128,2115498447),('dataRegion0.cpk',2065186344,1779658160)]
    if all((folder/n).is_file() for n,_,_ in names):
        return build(game,folder,cache)
    filename = 'Data cpks-10-0-1-1702437458.zip'
    options = (folder/filename, Path.home()/'Downloads'/filename)
    archive = next((f for f in options if f.is_file()),None)
    if not archive:
        raise FileNotFoundError('Put '+filename+' in Downloads or the launcher mods folder, or turn off Anime textures.')
    with zipfile.ZipFile(archive) as source:
        if sorted((f.filename,f.file_size,f.CRC) for f in source.infolist())!=names:
            raise ValueError('Expected the Anime 0.1 ZIP with the two original data archives.')
    # The supplied pack uses Deflate64, which Python zipfile cannot extract.
    exe = Path(os.environ.get('ProgramFiles','C:/Program Files'))/'7-Zip'/'7z.exe'
    if not exe.is_file():
        raise FileNotFoundError('Install 7-Zip or extract both Anime .cpk files into the launcher mods folder.')
    cache.parent.mkdir(parents=True,exist_ok=True)
    if shutil.disk_usage(cache.parent).free < 6*1024**3:
        raise OSError('Allow 6 GiB free for the first Anime texture conversion.')
    with tempfile.TemporaryDirectory(dir=cache.parent) as work:
        subprocess.run([str(exe),'e',str(archive),'-o'+work,'-aos','-bsp0',*[n for n,_,_ in names]],
                       creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),check=True)
        return build(game,Path(work),cache)


if __name__=='__main__':
    prepare(*(Path(p).resolve() for p in sys.argv[1:]))
