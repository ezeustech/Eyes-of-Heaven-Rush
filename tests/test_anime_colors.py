"""Regression checks for the local Anime color importer."""
from pathlib import Path
import io
import os
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
import rush_anime as anime


class AnimeTests(unittest.TestCase):
    def test_color_only(self):
        for name in ('t_7dio01_body01_d_#0','t_7dio01_face01_d_#0','t_4jtr01_body01_d_#2'):
            self.assertTrue(anime.diffuse(name))
        for name in ('t_7dio01_iris','t_7dio01_body01_n','t_7dio01_face01_ns_#0',
                     't_7dio01_body01_s_#0','t_6mih01_iris_#0','t_test_eye_d_#0',
                     't_test_eyelash_d_#0','translucent01'):
            self.assertFalse(anime.diffuse(name))

    def test_upgrade_without_source(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            cache=root/'anime-colors-v2.cache'
            with patch.object(Path,'home',return_value=root):
                with self.assertRaises(FileNotFoundError):
                    anime.prepare(root,root,cache)
                legacy=root/'anime.cache'
                legacy.write_bytes(b'legacy')
                anime.prepare(root,root,cache)
                self.assertFalse(cache.exists())
                self.assertEqual(legacy.read_bytes(),b'legacy')

    def test_block_masks(self):
        src=bytes(range(32))
        dst=bytes(reversed(src))
        self.assertEqual(anime.preserve_mask(src,dst),dst[:8]+src[8:16]+dst[16:24]+src[24:])
        with self.assertRaises(ValueError):
            anime.preserve_mask(src,dst[1:])

    def test_mismatched_layout(self):
        self.assertIsNone(anime.convert((0,556,1111,0,(8,),bytes(8)),
                                        (0,256,64,2,(16,),bytes(16))))

    def test_truncated_model(self):
        with self.assertRaises(ValueError):
            anime.textures(io.BytesIO(b'NUCC'+bytes(12)),(0,16))

    @unittest.skipUnless(os.getenv('RUSH_TEST_GAME') and os.getenv('RUSH_TEST_ANIME'),'local game test')
    def test_full_cache(self):
        game=Path(os.environ['RUSH_TEST_GAME'])/'data/sim/data0.cpk'
        entries=anime.assets(game,'data/spc/',r'\w+col[0-3]\.xfbin')
        patches={}
        with Path(os.environ['RUSH_TEST_ANIME']).open('rb') as cache:
            self.assertEqual(cache.read(8),b'RUSHAT01')
            end=0
            while header:=cache.read(12):
                region,pos,n=struct.unpack('<III',header)
                self.assertEqual(region,3)
                self.assertGreaterEqual(pos,end)
                end=pos+n
                patches[pos]=(cache.tell(),n)
                cache.seek(n,1)
            self.assertEqual(len(patches),161)
            diego=set()
            masked=0
            with game.open('rb') as stream:
                for model,entry in entries.items():
                    if not any(entry[0]<=p<sum(entry) for p in patches):
                        continue
                    for name,(p,w,h,mode,levels,original) in anime.textures(stream,entry).items():
                        if p not in patches:
                            continue
                        where,n=patches.pop(p)
                        self.assertEqual(n,len(original))
                        cache.seek(where)
                        actual=cache.read(n)
                        self.assertEqual(len(actual),n)
                        if mode:
                            masked+=1
                            for byte in range(8):
                                self.assertEqual(actual[byte::16],original[byte::16])
                        if model=='7dio01col0.xfbin':
                            diego.add(name)
            self.assertEqual(diego,{'t_7dio01_body01_d_#0','t_7dio01_face01_d_#0'})
            self.assertEqual(masked,50)
            self.assertFalse(patches)


if __name__=='__main__':
    unittest.main()
