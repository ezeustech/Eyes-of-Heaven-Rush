"""Run with the launcher's Python. All connections stay on loopback."""
import sys
import tempfile
import time
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'launcher'))
import rush_party as rp


def wait_for(predicate):
    until = time.monotonic()+6
    while not predicate():
        if time.monotonic()>until:
            raise AssertionError('Party condition timed out')
        time.sleep(.01)


class PartyTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.a,self.b,self.x = [rp.Profile(Path(tmp.name)/i) for i in ('a','b','x')]

    def test_snapshot_during_write_and_after_leave(self):
        p=self.make(self.a)
        p.started=True
        p.mem[:4]=b'good'
        self.assertEqual(p.snapshot()[1][:4],b'good')
        p.mem[rp.TX_SEQ]=(1).to_bytes(8,'little')
        p.mem[:4]=b'half'
        self.assertEqual(p.snapshot()[1][:4],b'good')
        p.mem[rp.TX_SEQ]=(2).to_bytes(8,'little')
        self.assertEqual(p.snapshot()[1][:4],b'half')
        p.leave()
        p.consume(42,1,bytes(rp.FRAME))
        self.assertFalse(any(p.mem[rp.RX_SEQ]))

    def make(self,profile):
        p = rp.Party(profile)
        self.addCleanup(p.leave)
        return p

    def host(self,expected=None):
        p=self.make(self.a)
        p.open('127.0.0.1',port=0,expected=expected)
        wait_for(lambda:p.invite)
        return p

    def test_friend_list(self):
        self.a.add(self.b.code,'Test')
        restored=rp.Profile(self.a.path.parent)
        self.assertEqual(restored.code,self.a.code)
        self.assertEqual(restored.friends,{self.b.code:'Test'})
        restored.remove(self.b.code)
        self.assertFalse(rp.Profile(self.a.path.parent).friends)
        for code in (self.a.code,'nonsense','R1-123'):
            with self.assertRaises(ValueError):
                self.a.add(code,'Friend')

    def test_party(self):
        p=self.host(self.b.code)
        original=p.invite
        wrong=self.make(self.x)
        wrong.open('',original)
        wait_for(lambda:not wrong.active)
        self.assertFalse(wrong.peer)
        self.assertEqual(original,p.invite)
        q=self.make(self.b)
        q.open('',original)
        wait_for(lambda:q.peer and p.peer)
        self.assertEqual(p.peer[0],self.b.code)
        self.assertEqual(q.peer[0],self.a.code)
        self.assertFalse(p.invite)
        with self.assertRaises(ValueError):
            p.start()
        q.ready=p.ready=True
        wait_for(lambda:p.theirs and q.theirs)
        with self.assertRaises(ValueError):
            q.start()
        p.start()
        wait_for(lambda:q.started)
        self.assertIn('BB_ODYSSEY_GUEST',q.environment())
        self.assertNotIn('BB_ODYSSEY_GUEST',p.environment())
        q.mem[:10]=b'guestinput'
        p.mem[:9]=b'hostinput'
        wait_for(lambda:p.mem[rp.FRAME:rp.FRAME+10]==b'guestinput' and q.mem[rp.FRAME:rp.FRAME+9]==b'hostinput')
        q.leave()
        wait_for(lambda:not p.active)
        self.assertFalse(any(p.mem[rp.RX_SEQ]))

    def test_corrupt_and_stale(self):
        p=self.host()
        invite=p.invite
        def reject(token):
            bad=self.make(self.b)
            bad.open('',token)
            wait_for(lambda:not bad.active)
            self.assertFalse(bad.peer)
        reject(invite[:18]+('X' if invite[18]!='X' else 'Y')+invite[19:])
        self.assertTrue(p.active)
        p.expiry=time.monotonic()-1
        wait_for(lambda:not p.active)
        self.assertIn('expired',p.status)
        other=self.make(self.a)
        port=int.from_bytes(rp.decode(invite,'R1-',22)[4:6],'big')
        other.open('127.0.0.1',port=port)
        wait_for(lambda:other.invite)
        self.assertNotEqual(invite,other.invite)
        reject(invite)

    def test_network_limits(self):
        for ip in ('0.0.0.0','224.0.0.1','::','8.8.8.8'):
            with self.assertRaises(ValueError):
                rp.private_ip(ip)
        for ip in ('100.88.0.1','192.168.0.1','172.16.0.2','10.0.0.3'):
            self.assertEqual(rp.private_ip(ip),ip)


if __name__=='__main__':
    unittest.main()
