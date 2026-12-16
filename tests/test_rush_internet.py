"""Online smoke test is opt-in. It sends synthetic frames through two endpoints."""
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'launcher'))
from rush_party import Profile, Party, SecretBox, CryptoError, FRAME, encode
import rush_internet as net


def wait_for(cond, seconds=20):
    end = time.monotonic()+seconds
    while not cond():
        if time.monotonic()>end:
            raise AssertionError('Internet party timed out')
        time.sleep(.025)


class InternetTests(unittest.TestCase):
    def test_late_and_invalid_datagrams(self):
        box = SecretBox(bytes(32))
        frame = box.encrypt(net.HEADER.pack(6,1)+b'hello')
        self.assertIsNone(net.unpack(box,frame,True,7))
        self.assertIsNone(net.unpack(box,frame,False,6))
        self.assertEqual(net.unpack(box,frame,True,4),(6,1,b'hello'.ljust(FRAME,b'\0')))
        with self.assertRaises(CryptoError):
            net.unpack(box,bytes(frame[:-1])+bytes([frame[-1]^1]),True,4)
        with self.assertRaises(ValueError):
            net.unpack(box,box.encrypt(net.HEADER.pack(10,3)),True,4)
        with self.assertRaises(ValueError):
            net.unpack(box,bytes(FRAME+50),False,0)

    def test_small_route_and_reordering(self):
        box = SecretBox(bytes(32))
        data = os.urandom(FRAME-1)+b'X'
        pending = {}
        def packets(i,limit):
            return list(net.datagrams(box,i,1,data,limit))
        def read(packet,last=0):
            return net.unpack(box,packet,False,last,pending)
        full, = packets(1,1201)
        self.assertEqual(read(full),(1,1,data))
        a,b = packets(2,1200)
        self.assertLessEqual(max(len(a),len(b)),1200)
        self.assertIsNone(read(b))
        self.assertIsNone(read(b))
        self.assertEqual(read(a),(2,1,data))
        self.assertIsNone(read(b,2))
        for i in range(3,50):
            self.assertIsNone(read(packets(i,1000)[i%2]))
            self.assertLessEqual(len(pending),8)
        self.assertEqual(read(packets(50,1201)[0]),(50,1,data))
        self.assertFalse(pending)
        with self.assertRaises(ValueError):
            packets(1,500)
        with self.assertRaises(ValueError):
            read(box.encrypt(net.HEADER.pack(51,5)+b'bad'))
        with self.assertRaises(CryptoError):
            read(a[:-1]+bytes([a[-1]^1]))

    def test_invalid_codes(self):
        for bad in ('R2-a','R2-'+encode(bytes(52)),'R2-https://example.org','F-friend'):
            with self.assertRaises(ValueError):
                net.parse_invite(bad)

    @unittest.skipUnless(os.getenv('RUSH_TEST_INTERNET')=='1','requires relay access')
    def test_internet_party(self):
        with tempfile.TemporaryDirectory() as tmp:
            a,b,c=[Party(Profile(Path(tmp)/name)) for name in ('host','guest','other')]
            try:
                a.open('Internet',expected=b.profile.code)
                wait_for(lambda:a.invite)
                invite=a.invite
                self.assertTrue(invite.startswith('R2-'))
                c.open('',invite)
                wait_for(lambda:not c.active)
                self.assertFalse(c.peer)
                self.assertEqual(invite,a.invite)
                b.open('',invite)
                wait_for(lambda:a.peer and b.peer)
                self.assertFalse(a.invite)
                self.assertEqual(a.peer[0],b.profile.code)
                self.assertEqual(b.peer[0],a.profile.code)
                a.ready=b.ready=True
                wait_for(lambda:a.theirs and b.theirs)
                a.start()
                wait_for(lambda:b.started)
                a.mem[:FRAME]=os.urandom(FRAME)
                b.mem[:FRAME]=os.urandom(FRAME)
                wait_for(lambda:a.mem[FRAME:2*FRAME]==b.mem[:FRAME] and b.mem[FRAME:2*FRAME]==a.mem[:FRAME])
                self.assertTrue(a.route and b.route)
                b.leave()
                wait_for(lambda:not a.active)
                self.assertFalse(any(a.mem[2*FRAME:2*FRAME+8]))
            finally:
                for p in a,b,c:
                    p.leave()
                time.sleep(.7)


if __name__=='__main__':
    unittest.main()
