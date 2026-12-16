"""No game files required. Set RUSH_TEST_GAME to also test a local EU dump."""
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path('scripts').resolve()))
import rush_english as en


class EnglishTests(unittest.TestCase):
    def test_clean_install(self):
        self.assertIsNone(en.messages(b'unrecognized or clean',b''))
        with tempfile.TemporaryDirectory() as temp:
            p=Path(temp)
            en.build(p,p/'english.cache')
            self.assertEqual((p/'english.cache').read_bytes(),b'RUSHEN01')

    def test_damaged_ui_is_ignored(self):
        with tempfile.TemporaryDirectory() as temp:
            folder=Path(temp)
            ui=folder/'english-ui.cache'
            ui.write_bytes(b'RUSHEN01')
            out=folder/'english.cache'
            en.build(folder,out,ui)
            self.assertEqual(out.read_bytes(),b'RUSHEN01')

    @unittest.skipUnless(os.getenv('RUSH_TEST_GAME') and os.getenv('RUSH_TEST_UI'),'optional UI test')
    def test_ui(self):
        game=Path(os.environ['RUSH_TEST_GAME'])
        ui=Path(os.environ['RUSH_TEST_UI'])
        data=en.original_ui(game,ui)
        self.assertEqual(en.sha(data),en.UI_DIGEST)
        self.assertEqual(data[:8],b'RUSHEN01')
        end=[0,0]
        cursor=8
        count=0
        while cursor<len(data):
            region,start,size=struct.unpack_from('<III',data,cursor)
            self.assertGreaterEqual(start,end[region])
            end[region]=start+size
            cursor+=12+size
            count+=1
        self.assertEqual(count,272)
        self.assertEqual(cursor,len(data))

    def test_tokens(self):
        phrases={'p'+en.key('test'):'sample'}
        self.assertEqual(en.translate('test<string 1 />%s','Привет'.encode('cp1251').decode('latin1'),phrases),
                         'sample<string 1 />%s')
        self.assertEqual(en.translate(None,'Keep English',{}),'Keep English')

    @unittest.skipUnless(os.getenv('RUSH_TEST_GAME'),'optional game test')
    def test_local(self):
        game=Path(os.environ['RUSH_TEST_GAME'])
        for i,offset,blob in en.generate(game):
            path=game/f'data/sim/dataRegion{i}.cpk'
            self.assertLessEqual(offset+len(blob),path.stat().st_size)
            if offset==en.MESSAGES[0]:
                with path.open('rb') as f:
                    f.seek(offset)
                    src=list(en.rows(f.read(len(blob))))
                dest=list(en.rows(blob))
                self.assertEqual(len(src),len(dest))
                for (k,a,p,old),(key,at,q,new) in zip(src,dest):
                    self.assertEqual((k,a),(key,at))
                    self.assertEqual(old.count('<string'),new.count('<string'))
                    self.assertEqual(en.FORMAT.findall(old),en.FORMAT.findall(new))
                    self.assertTrue(new.strip() or not old.strip())
                    self.assertNotRegex(new.encode('latin1','replace').decode('cp1251','replace'),'[А-яЁё]')


if __name__=='__main__':
    unittest.main()
