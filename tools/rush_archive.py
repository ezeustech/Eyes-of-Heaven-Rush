from pathlib import Path
import os, re, struct, json, sys, xml.etree.ElementTree as ET

# All artwork and archive offsets come from the player's local installation.
original = Path(os.environ.get('RUSH_SOURCE', 'data/sim/data0.cpk'))
target = Path(os.environ.get('RUSH_TARGET', str(original)))
cache = Path(os.environ.get('RUSH_CACHE', 'out'))
source = Path(__file__).resolve().parent
if not (source/'rotation.hpp').is_file():
    source = source.parent/'src'

def utf(b):
 rows,ss=struct.unpack_from('>II',b,8); nc,rl,nr=struct.unpack_from('>HHI',b,24)
 def st(o):
  o+=8+ss;return b[o:b.index(0,o)].decode('utf8','replace')
 def v(t,p):
  fmt={0:'B',1:'b',2:'H',3:'h',4:'I',5:'i',6:'Q',7:'q',8:'f',10:'I',11:'II'}[t];a=struct.unpack_from('>'+fmt,b,p);return (st(a[0]) if t==10 else a[0]),p+struct.calcsize('>'+fmt)
 schema=[];p=32
 for _ in range(nc):
  f=b[p];n=st(struct.unpack_from('>I',b,p+1)[0]);p+=5;a=None
  if f&240==48:a,p=v(f&15,p)
  schema.append((n,f,a))
 out=[]
 for i in range(nr):
  p=8+rows+i*rl;d={}
  for n,f,a in schema:
   if f&240==80:a,p=v(f&15,p)
   d[n]=a
  out.append(d)
 return out

def toc(p):
 with p.open('rb') as f:
  f.seek(16);h=utf(f.read(4096))[0];f.seek(h['TocOffset']+8);size=struct.unpack('<Q',f.read(8))[0]
  for e in utf(f.read(size)):
   yield e['DirName']+'/'+e['FileName'],e['FileOffset']+2048,e['FileSize']
