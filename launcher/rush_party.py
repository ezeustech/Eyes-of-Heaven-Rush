"""Two seats on a reachable private network. No account or discovery server."""
import base64
import hashlib
import ipaddress
import json
import mmap
import os
from pathlib import Path
import secrets
import select
import socket
import struct
import threading
import time

from nacl.exceptions import CryptoError
from nacl.secret import SecretBox
from nacl.signing import SigningKey, VerifyKey

VERSION = b'RUSH-pair-08'
TTL = 600
FRAME = 1152
RX = slice(FRAME,2*FRAME)
RX_SEQ = slice(2*FRAME,2*FRAME+8)
TX_SEQ = slice(2*FRAME+8,2*FRAME+16)
PACKET = struct.Struct(f'!QB{FRAME}s')
PORT = 31876


def encode(data):
    return base64.urlsafe_b64encode(data).decode().rstrip('=')


def decode(code, prefix, length):
    code = code.strip()
    if not code.startswith(prefix) or len(code) != len(prefix)+(length*8+5)//6:
        raise ValueError('Check the code and paste it in full.')
    raw = base64.urlsafe_b64decode(code[len(prefix):]+'===')
    if prefix+encode(raw) != code:
        raise ValueError('Invalid code.')
    return raw


def clean(text):
    return ''.join(c for c in text if c.isprintable()).strip()[:20] or 'Player'


def friend_id(key):
    return 'F-'+encode(hashlib.blake2s(bytes(key), digest_size=12).digest())


def private_ip(ip):
    addr = ipaddress.IPv4Address(ip)
    if not any(addr in ipaddress.ip_network(n) for n in
               ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16','100.64.0.0/10','127.0.0.0/8')):
        raise ValueError('Use a LAN or private VPN address.')
    return str(addr)


def addresses():
    result = []
    try:
        for addr in socket.gethostbyname_ex(socket.gethostname())[2]:
            try:
                if not addr.startswith('127.') and private_ip(addr) not in result:
                    result.append(addr)
            except ValueError:
                pass
    except OSError:
        pass
    return sorted(result, key=lambda x: ipaddress.ip_address(x) not in ipaddress.ip_network('100.64.0.0/10'))


class Profile:
    def __init__(self, folder):
        self.path = Path(folder)/'friends.json'
        self.path.parent.mkdir(exist_ok=True, parents=True)
        key = self.path.with_name('identity.key')
        try:
            with key.open('xb') as stream:
                stream.write(bytes(SigningKey.generate()))
        except FileExistsError:
            pass
        self.key = SigningKey(key.read_bytes())
        self.code = friend_id(self.key.verify_key)
        data = json.loads(self.path.read_text('utf8')) if self.path.exists() else {}
        self.friends = data.get('friends', {})
        self.name = data.get('name', 'Player')

    def save(self, name=None):
        if name is not None:
            self.name = clean(name)
        tmp = self.path.with_suffix('.tmp')
        tmp.write_text(json.dumps(dict(name=self.name, friends=self.friends)), 'utf8')
        tmp.replace(self.path)

    def add(self, code, name):
        code = code.strip()
        decode(code, 'F-', 12)
        if code == self.code:
            raise ValueError('That is your own friend code.')
        self.friends[code] = clean(name)
        self.save()

    def remove(self, code):
        self.friends.pop(code, None)
        self.save()


def exact(sock, length):
    data = b''
    end = time.monotonic()+4
    while len(data)<length:
        sock.settimeout(max(.01,end-time.monotonic()))
        part = sock.recv(length-len(data))
        if not part or time.monotonic()>end:
            raise ConnectionError('Handshake interrupted.')
        data += part
    return data


def handshake(key, host, signing, name):
    # Both sides prove ownership of the friend identity against fresh challenges.
    # A session gets its own key even if a handshake failed and was retried.
    box = SecretBox(key)
    first = secrets.token_bytes(16)
    challenge = yield box.encrypt(VERSION+first), len(VERSION)+16+40
    second = box.decrypt(challenge)
    if not second.startswith(VERSION):
        raise ValueError('Both players need the same preview.')
    other = second[len(VERSION):]
    token = VERSION+(first+other if host else other+first)
    session = SecretBox(hashlib.blake2b(token, key=key, digest_size=32).digest())
    label = name.encode('utf8').ljust(80,b'\0')
    proof = signing.sign(token+bytes([host])+label).signature
    response = yield session.encrypt(bytes(signing.verify_key)+label+proof), 32+80+64+40
    peer = session.decrypt(response)
    verify = VerifyKey(peer[:32])
    verify.verify(token+bytes([not host])+peer[32:112],peer[112:])
    if verify == signing.verify_key:
        raise ValueError('Each PC needs its own identity. Use a fresh preview ZIP.')
    def direction(sender):
        return SecretBox(hashlib.blake2b(token+bytes([sender]),key=key,digest_size=32).digest())
    return (direction(host),direction(not host)), (friend_id(verify), clean(peer[32:112].rstrip(b'\0').decode()))


def identify(sock, key, host, signing, name):
    steps = handshake(key,host,signing,name)
    request = next(steps)
    while True:
        data, size = request
        sock.sendall(data)
        response = exact(sock,size)
        try:
            request = steps.send(response)
        except StopIteration as done:
            return done.value


class Party:
    def __init__(self, profile):
        self.profile = profile
        self.host = self.ready = self.theirs = self.started = False
        self.active = False
        self.peer = None
        self.invite = self.status = ''
        self.route = ""
        self.expiry = 0
        self.stop = threading.Event()
        self.last_frame = bytes(FRAME)
        self.tag = 'Local\\RushParty-'+secrets.token_hex(16)
        self.mem = mmap.mmap(-1, 2*FRAME+16, **({'tagname':self.tag} if os.name=='nt' else {}))

    def open(self, address, invite='', port=PORT, expected=None):
        self.expected = expected
        if self.active or self.stop.is_set():
            raise ValueError('Leave the current party first.')
        self.host = not invite
        if (self.host and address=='Internet') or invite.startswith('R2-'):
            from rush_internet import parse_invite, run
            target = None if self.host else parse_invite(invite)
            self.status = 'Connecting to the internet relay…' if self.host else 'Joining over the internet…'
            self.active = True
            threading.Thread(target=run, args=(self,target), daemon=True).start()
            return
        self.route = 'LAN'
        if self.host:
            addr = private_ip(address)
            secret = secrets.token_bytes(16)
        else:
            raw = decode(invite,'R1-',22)
            addr, port, secret = private_ip(raw[:4]), int.from_bytes(raw[4:6],'big'), raw[6:]
            if port<1024:
                raise ValueError('Invalid invite.')
        self.status = 'Creating party…' if self.host else 'Joining…'
        self.active = True
        threading.Thread(target=self._run, args=(addr, port, secret), daemon=True).start()

    def leave(self):
        self.stop.set()
        self.active = False
        self.invite = ''
        self.mem[RX_SEQ] = bytes(8)

    def start(self):
        if not (self.host and self.active and self.peer and self.ready and self.theirs):
            raise ValueError('Both players must be ready.')
        self.started = True

    def _run(self, addr, port, secret):
        key = hashlib.blake2b(VERSION, key=secret, digest_size=32).digest()
        try:
            with socket.socket() as s:
                if self.host:
                    if hasattr(socket,'SO_EXCLUSIVEADDRUSE'):
                        s.setsockopt(socket.SOL_SOCKET,socket.SO_EXCLUSIVEADDRUSE,1)
                    s.bind((addr,port))
                    s.listen(2)
                    s.settimeout(.3)
                    self.expiry = time.monotonic()+TTL
                    self.invite = 'R1-'+encode(socket.inet_aton(addr)+s.getsockname()[1].to_bytes(2,'big')+secret)
                    self.status = 'Waiting for a friend'
                    while not self.stop.is_set():
                        if time.monotonic()>=self.expiry:
                            raise ValueError('Invite expired. Host again to get a new code.')
                        try:
                            conn, _ = s.accept()
                        except socket.timeout:
                            continue
                        with conn:
                            try:
                                result = identify(conn,key,True,self.profile.key,self.profile.name)
                            except (OSError,ValueError,CryptoError):
                                continue
                            if self.expected and result[1][0]!=self.expected:
                                continue
                            if time.monotonic()>=self.expiry:
                                continue
                            conn.sendall(result[0][0].encrypt(b'accepted'))
                            s.close()
                            self.invite = ''
                            self._exchange(conn,*result)
                            break
                else:
                    s.settimeout(6)
                    s.connect((addr,port))
                    boxes, peer = identify(s,key,False,self.profile.key,self.profile.name)
                    if boxes[1].decrypt(exact(s,48))!=b'accepted':
                        raise ValueError('Host declined this connection.')
                    self._exchange(s,boxes,peer)
        except (ValueError,CryptoError,OSError) as error:
            if self.peer:
                self.status = 'Connection lost. Host a new party to reconnect.'
            elif isinstance(error,ValueError):
                self.status = str(error)
            elif self.host:
                self.status = 'Cannot host here. Check the address and close any other party.'
            else:
                self.status = 'Join failed. Check the invite, private network and preview version.'
        finally:
            self.leave()

    def _exchange(self, conn, boxes, peer):
        outgoing,incoming = boxes
        conn.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
        conn.settimeout(2)
        self.peer = peer
        self.status = 'Connected'
        rx = tx = 0
        last = tick = time.monotonic()
        buffer = bytearray()
        size = PACKET.size+40
        while not self.stop.is_set():
            now = time.monotonic()
            if now-last>7:
                raise TimeoutError()
            if now>=tick:
                payload = PACKET.pack(tx,*self.snapshot())
                conn.sendall(outgoing.encrypt(payload))
                tx += 1
                tick = now+(1/60 if self.started else .08)
            if not select.select([conn],[],[],max(0,tick-time.monotonic()))[0]:
                continue
            part = conn.recv(size-len(buffer))
            if not part:
                raise ConnectionError()
            buffer.extend(part)
            if len(buffer)<size:
                continue
            count, flags, data = PACKET.unpack(incoming.decrypt(bytes(buffer)))
            buffer.clear()
            if count!=rx or flags>3 or (self.host and flags&2):
                raise ValueError('Invalid party message.')
            rx += 1
            last = time.monotonic()
            self.consume(rx,flags,data)

    def snapshot(self):
        flags = int(self.ready) | (2 if self.started and self.host else 0)
        if not self.started:
            return flags, bytes(FRAME)
        # A game-thread update may overlap the launcher copy. Reuse the last
        # complete packet on contention, never send half a command or plan.
        for _ in range(3):
            before = self.mem[TX_SEQ]
            if before[0]&1:
                continue
            data = self.mem[:FRAME]
            if before == self.mem[TX_SEQ]:
                self.last_frame = data
                break
        return flags, self.last_frame

    def consume(self,rx,flags,data):
        if self.stop.is_set():
            return
        self.theirs = bool(flags&1)
        if flags&2:
            if not self.ready or not self.theirs:
                raise ValueError('Readiness changed during startup.')
            self.started = True
        if self.started:
            # Odd while copying. The runtime reads a stable snapshot only.
            self.mem[RX_SEQ] = struct.pack('<Q',rx*2-1)
            self.mem[RX] = data
            self.mem[RX_SEQ] = struct.pack('<Q',rx*2)

    def environment(self):
        if not (self.active and self.started):
            raise ValueError('No active match.')
        env = dict(BB_PARTY_MAP=self.tag, BB_ODYSSEY_COOP_LAB='1', BB_ODYSSEY='1')
        if not self.host:
            env['BB_ODYSSEY_GUEST']='1'
        return env
