"""Optional local translation overlay for the known CUSA04909 RU text replacement."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import unicodedata
from PIL import Image, ImageDraw, ImageFont

MESSAGES = 89300992, 2801752
JAPANESE = 171206656, 2964008
RU_HASH = 'aefc7c23c437ff3c7bcb96eac5fc3ea2448901986c89afa91bf79303494cc420'
PHRASES = Path(__file__).with_name('english_phrases.tsv')
TAGS = re.compile(r'(<(?:icon|color|string|system|progress)\b[^>]*>|</color>|\n|%[0-9.]*[dsuf])')
FORMAT = re.compile(r'%[0-9.]*[dsuf]')
TITLE = "JoJo's Bizarre Adventure: Eyes of Heaven"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def key(text):
    return sha(text.encode())[:24]


def rows(data):
    start = data.index(b'\xe9\x03\0\0')
    count, = struct.unpack_from('<I',data,start+4)
    if count>100000 or start+16+40*count>len(data):
        raise ValueError('Unexpected message layout')
    for a in range(start+16,start+16+40*count,40):
        rel, = struct.unpack_from('<I',data,a+16)
        if rel:
            p = a+16+rel
            yield data[a:a+4],a,p,data[p:data.index(0,p)].decode('utf8')


def translate(jp,original,phrases):
    if not re.search('[А-яЁё]',original.encode('latin1','replace').decode('cp1251','replace')):
        return original
    direct = phrases.get('m'+key(original))
    if direct:
        return direct
    if jp is None:
        # This version retains the English privacy notice under a replaced heading.
        if '\n' in original and 'We strictly manage' in original:
            return 'Privacy Policy'+original[original.index('\n'):]
        raise ValueError('Missing source phrase')
    plain = unicodedata.normalize('NFKC',re.sub(r'<ruby [^>]*>|</ruby>','',jp)).replace('　',' ')
    parts = TAGS.split(plain)
    for j in range(0,len(parts),2):
        t = parts[j]
        if t.strip():
            result = phrases.get('p'+key(t.strip()),t.strip())
            if re.search('[ぁ-ヿ一-鿿]',result):
                raise ValueError('Missing translation')
            parts[j] = (' ' if t[0].isspace() else '')+result+(' ' if t[-1].isspace() else '')
    return ''.join(parts)


def messages(data,japanese):
    if sha(data)!=RU_HASH:
        return None
    source = {k:v for k,_,_,v in rows(japanese)}
    phrases = {}
    for line in PHRASES.read_text('ascii').splitlines():
        token,text = line.split('\t',1)
        phrases[token] = json.loads(text)
    table = list(rows(data))
    cursor = table[0][2]
    output = bytearray(data)
    output[cursor:-20] = bytes(len(data)-20-cursor)
    offsets = {}
    punctuation = str.maketrans({'∞':'Unlimited','※':'*','、':', ','。':'.','→':'->','♪':'~','♫':'~',
                                 '✔':'OK','『':'"','』':'"','「':'"','」':'"','【':'[','】':']'})
    changed = 0
    for k,a,_,old in table:
        new = translate(source.get(k),old,phrases)
        if new!=old:
            changed += 1
            new = unicodedata.normalize('NFKD',new.translate(punctuation)).encode('ascii','ignore').decode()
        if (old.strip() and not new.strip()) or new.count('<string')!=old.count('<string') or FORMAT.findall(new)!=FORMAT.findall(old):
            raise ValueError('Incompatible message placeholders')
        if new not in offsets:
            encoded = new.encode()+b'\0'
            if cursor+len(encoded)>len(output)-20:
                raise ValueError('Translated messages exceed available space')
            offsets[new] = cursor
            output[cursor:cursor+len(encoded)] = encoded
            cursor += (len(encoded)+7)//8*8
        struct.pack_into('<Q',output,a+16,offsets[new]-a-16)
    print(f'English assistance: translated {changed} entries locally.')
    return output


# Each cell is animated separately by the stock menu layout.
LABELS = {
    '9cd52546ec45':('C U S TO MI ZE', '#ff397e'),
    'e1bab41c06c3':('F RE E BA TT LE','#ff983a'),
    'c3a914231f08':('C U S TO MI ZE','#fc417a'),
    '5d549adc523d':('F RE E BA TT LE','#ff9d28'),
    '1cb33c7cf5ef':('G A L LE R Y','#98dc39'),
    '36489714bb26':('JO JO G LO SSA RY', '#ff9341'),
    '3826961c2674':('NE T W O R K','#ff5544'),
    '8a695f982a9d':('O P T I ON S','#ffac30'),
    '3616e05cfb44':('S H O P','#95e02e'),
    'e5cb31a3eaa7':('S T O R Y','#dd5bcd'),
    '06375d266186':('MO DE SE LE C T','#28bcf1'),
    '2fa71679ac6b':('O P T I ON S','#ff9341'),
    'c5af5dd3fa24':('S T O R Y','#db68dd'),
    'e940511c450e':('G A L LE R Y','#68bbee'),
    '96b85b1462d9':('JO JO G LO SSA RY','#ff9341'),
    '5e32d1133d84':('S H O P','#95e02e'),
}
MENU = ((2659799044,2667686548,2720819060,2721059212,2721299364,2721539516,
         2722037332,2722277484,2722517636,2722677788,2722877940,2778236012),
        (927644688,1225077884,1233005732,1267671480,1299671824))


def lettering(w,h,letters,color):
    # Different letters move independently and the animation brings them
    # closer together. Keep ink inside each cell's safe area.
    font = ImageFont.truetype(str(Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'/'impact.ttf'),240)
    image = Image.new('RGBA',(w,h))
    cell = h if h==200 else h//2
    parts = letters.split()
    if len(parts)!=(w//cell)*(h//cell):
        raise ValueError('Incorrect label grid')
    widths = {
        'S T O R Y': (56,42,34,39,43),
        'MO DE SE LE C T': (72,53,52,39,25,35),
        'C U S TO MI ZE': (52,43,36,61,75,74),
        'F RE E BA TT LE': (50,60,34,62,64,52),
        'G A L LE R Y': (46,34,38,49,30,46),
        'JO JO G LO SSA RY': (75,61,54,65,82,52),
        'NE T W O R K': (78,49,47,33,31,46),
        'O P T I ON S': (52,36,57,22,78,37),
        'S H O P': (45,55,42,43),
    }[letters]
    for i,text in enumerate(parts):
        tile = Image.new('RGBA',(850,400))
        pen = ImageDraw.Draw(tile)
        for y,stroke,border,fill in [(209,19,'#140927','#140927'),(200,17,'#140927',color),(200,9,'#fffde0',color)]:
            pen.text((425,y),text,font=font,anchor='mm',fill=fill,stroke_width=stroke,stroke_fill=border)
        tile = tile.crop(tile.getbbox())
        # High contrast for small titles on bright stages.
        ink=Image.new('RGBA',tile.size,color)
        contrast=Image.linear_gradient('L').resize(tile.size)
        bright=Image.blend(ink,Image.new('RGBA',tile.size,'#fff7c2'),.35)
        deep=Image.blend(ink,Image.new('RGBA',tile.size,'#560047'),.39)
        gradient=Image.composite(deep,bright,contrast)
        mask=Image.new('L',tile.size)
        target=ink.getpixel((0,0))
        pixels=tile.get_flattened_data() if hasattr(tile,'get_flattened_data') else tile.getdata()
        mask.putdata([255 if px==target else 0 for px in pixels])
        tile.paste(gradient,mask=mask)
        high = 53 if letters.startswith('MO ') else [85,70,57,65,76,69][i]
        tile=tile.resize((round(cell*widths[i]/100),round(cell*high/100)),Image.Resampling.LANCZOS)
        x,y = i%(w//cell),i//(w//cell)
        image.alpha_composite(tile,(x*cell+(cell-tile.width)//2,y*cell+(cell-tile.height)//2))
    return image.tobytes('bcn',3)

def generate(game):
    sim=game/'data/sim'
    for index,size in enumerate((2839002912,1341546560)):
        path=sim/f'dataRegion{index}.cpk'
        if not path.is_file() or path.stat().st_size!=size:
            continue
        with path.open('rb') as f:
            def read(pos,n):
                f.seek(pos)
                return f.read(n)
            if not index:
                raw=read(*MESSAGES)
                if sha(raw)==RU_HASH:
                    yield index,MESSAGES[0],messages(raw,read(*JAPANESE))
                else:
                    print('English assistance: keeping existing text.')
                # The international logo is already present in this EU game.
                logo=read(2833625664,1424*748)
                for pos in (2831161920,2832230028):
                    if sha(read(pos,len(logo))).startswith('91df26ff43de') and sha(logo).startswith('03c6a54558a7'):
                        yield index,pos,logo
            for pos in MENU[index]:
                header=read(pos-96,96)
                if header[:4]!=b'NTP3' or header[34:36]!=b'\0\2':
                    continue
                w,h=struct.unpack_from('>HH',header,36)
                if w*h!=struct.unpack_from('>I',header,24)[0] or w*h>1024**2:
                    continue
                label=LABELS.get(sha(read(pos,w*h))[:12])
                if label:
                    yield index,pos,lettering(w,h,*label)


# Optional, local-only import from the earlier EU English conversion. Both the
# overlay and the affected bytes of the selected dump must match the reference.
# Never apply offsets to a different region, a clean copy or another text mod.
UI_DIGEST = '66b766d05628bd07f7326eb3ece6ad3dec0cecfcf4634f16ef15efe781095e8b'
SOURCE_DIGEST = '7be4b27692078073fbe89b7ee1e8b146a71ea89604cf6aaad89f9e4814ff4d1f'


def original_ui(game, path):
    if not path or not path.is_file() or path.stat().st_size != 53149040:
        return None
    data = path.read_bytes()
    if sha(data) != UI_DIGEST:
        return None
    digest = hashlib.sha256()
    cursor = 8
    for index, size in enumerate((2839002912,1341546560)):
        region = game / f'data/sim/dataRegion{index}.cpk'
        if not region.is_file() or region.stat().st_size != size:
            return None
        with region.open('rb') as stream:
            while cursor < len(data):
                target, offset, length = struct.unpack_from('<III',data,cursor)
                if target != index:
                    break
                stream.seek(offset)
                digest.update(stream.read(length))
                cursor += 12 + length
    if cursor == len(data) and digest.hexdigest() == SOURCE_DIGEST:
        print('English: restored local English text and interface artwork.')
        return data
    return None


def build(game,out,ui=None):
    files=[Path(__file__),PHRASES,*(game/'data/sim').glob('dataRegion*.cpk')]
    if ui and ui.is_file():
        files.append(ui)
    fingerprint=sha(repr([(str(p.resolve()),p.stat().st_size,p.stat().st_mtime_ns) for p in files]).encode())
    stamp=out.with_suffix('.sha256')
    if stamp.exists() and out.exists() and stamp.read_text()==fingerprint+' '+sha(out.read_bytes()):
        return
    output=original_ui(game,ui)
    if output is None:
        output=bytearray(b'RUSHEN01')
        for index,pos,data in generate(game):
            output.extend(struct.pack('<III',index,pos,len(data)))
            output.extend(data)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as folder:
        temp=Path(folder)/'english.cache'
        temp.write_bytes(output)
        temp.replace(out)
    stamp.write_text(fingerprint+' '+sha(output))
    print('English assistance: ready.' if len(output)>8 else 'English assistance: no matching replacements needed.')


if __name__=='__main__':
    build(Path(sys.argv[1]),Path(sys.argv[2]),Path(sys.argv[3]) if len(sys.argv)>3 else None)
