"""Account-free Internet transport for the two-seat preview."""
import asyncio
import hashlib
import hmac
import secrets
import struct
import time

import iroh
from nacl.exceptions import CryptoError

from rush_party import FRAME, TTL, VERSION, decode, encode, handshake

ALPN = b'rush/party/2'
HEADER = struct.Struct('!QB')
# Stable IDs, restricted to the bundled provider. An invite cannot supply a URL.
REGIONS = ('use1-1','usw1-1','euc1-1','aps1-1')
RELAYS = tuple(f'https://{r}.relay.n0.iroh.link./' for r in REGIONS)


def make_invite(endpoint,secret):
    addr = endpoint.addr()
    relay = addr.relay_url()
    if relay not in RELAYS:
        raise ValueError('Unknown relay. Update the party preview.')
    raw = bytes([RELAYS.index(relay)]) + addr.id().to_bytes() + secret
    return 'R2-'+encode(raw+hashlib.blake2s(raw,digest_size=3).digest())


def parse_invite(invite):
    data = decode(invite,'R2-',52)
    check = hashlib.blake2s(data[:-3],digest_size=3).digest()
    if data[0]>=len(RELAYS) or not hmac.compare_digest(data[-3:],check):
        raise ValueError('Check the invite and copy it again.')
    try:
        peer = iroh.EndpointId.from_bytes(data[1:33])
        addr = iroh.EndpointAddr(peer,RELAYS[data[0]],[])
    except iroh.IrohError as e:
        raise ValueError('Invalid host identity.') from e
    return addr,data[33:-3]


async def authorize(p,conn,secret):
    # Reliable initial exchange, including the saved friend signature and
    # a challenge tied to the random secret in this single-use invite.
    stream = await (conn.accept_bi() if p.host else conn.open_bi())
    tx,rx = stream.send(),stream.recv()
    key = hashlib.blake2b(VERSION+ALPN,key=secret,digest_size=32).digest()
    steps = handshake(key,p.host,p.profile.key,p.profile.name)
    item = next(steps)
    while True:
        request,size = item
        await tx.write_all(bytes(request))
        response = await rx.read_exact(size)
        try:
            item = steps.send(response)
        except StopIteration as done:
            boxes,peer = done.value
            break
    if p.host:
        if p.stop.is_set() or time.monotonic()>=p.expiry or (p.expected and peer[0]!=p.expected):
            raise ValueError('Invite unavailable.')
        await tx.write_all(bytes(boxes[0].encrypt(b'accepted')))
        if boxes[1].decrypt(await rx.read_exact(42))!=b'ok':
            raise ValueError('Guest left.')
    else:
        if boxes[1].decrypt(await rx.read_exact(48))!=b'accepted':
            raise ValueError('Host declined this invite.')
        await tx.write_all(bytes(boxes[0].encrypt(b'ok')))
    await tx.finish()
    return boxes,peer


# A full encrypted step needs 1201 bytes. A new or relayed route may
# advertise less. Authenticate each half and never mix different snapshots.
HALF = FRAME // 2
OVERHEAD = HEADER.size + 40


def datagrams(box,seq,flags,data,limit):
    compact = data.rstrip(b'\0')
    if len(compact) + OVERHEAD <= limit:
        yield bytes(box.encrypt(HEADER.pack(seq,flags) + compact))
        return
    if limit < HALF + OVERHEAD:
        raise ValueError('Party route cannot carry a half frame.')
    for i in range(2):
        yield bytes(box.encrypt(HEADER.pack(seq,flags | (4 << i)) + data[i*HALF:(i+1)*HALF]))


def unpack(box,packet,host,last,pending=None):
    if not HEADER.size+40<=len(packet)<=HEADER.size+FRAME+40:
        raise ValueError('Invalid packet size.')
    raw = box.decrypt(packet)
    count,flags = HEADER.unpack_from(raw)
    part = flags & ~3
    flags &= 3
    if part not in (0,4,8) or (host and flags&2):
        raise ValueError('Invalid party flags.')
    if count<=last:
        return None
    data = raw[HEADER.size:]
    if part:
        if pending is None or len(data) != HALF:
            raise ValueError('Invalid party fragment.')
        if count not in pending and len(pending) >= 8:
            del pending[min(pending)]
        saved, halves = pending.setdefault(count,(flags,{}))
        if flags != saved or (part in halves and halves[part] != data):
            raise ValueError('Conflicting party fragments.')
        halves[part] = data
        if len(halves) < 2:
            return None
        data = halves[4] + halves[8]
    if pending:
        for old in tuple(pending):
            if old <= count:
                del pending[old]
    return count,flags,data.ljust(FRAME,b'\0')


async def exchange(p,conn,boxes,peer):
    # Discard late inputs instead of stalling newer ones behind a lost packet.
    # Readiness, start, round ID and all live snapshots are repeated.
    p.invite = ''
    p.peer = peer
    p.status = 'Connected'
    outgoing,incoming = boxes
    async def receive():
        last = 0
        pending = {}
        while not p.stop.is_set():
            packet = await asyncio.wait_for(conn.read_datagram(),8)
            decoded = unpack(incoming,packet,p.host,last,pending)
            if decoded:
                last,flags,data = decoded
                p.consume(last,flags,data)

    reader = asyncio.create_task(receive())
    try:
        seq = 0
        tick = update = time.monotonic()
        while not p.stop.is_set():
            if reader.done():
                await reader
                return
            now = time.monotonic()
            if now>=update:
                for path in conn.paths():
                    if path.is_selected:
                        kind = 'Relay' if path.is_relay else 'Direct'
                        p.route = f'{kind}  ·  {path.rtt_ms} ms'
                update = now+1
            seq += 1
            flags,data = p.snapshot()
            limit = conn.max_datagram_size() or 0
            for packet in datagrams(outgoing,seq,flags,data,limit):
                conn.send_datagram(packet)
            tick = max(now,tick)+(1/60 if p.started else .08)
            await asyncio.sleep(max(0,tick-time.monotonic()))
    finally:
        reader.cancel()
        await asyncio.gather(reader,return_exceptions=True)


async def accept(incoming):
    pending = await incoming.accept()
    return await pending.connect()


async def session(p,target,ep):
    await asyncio.wait_for(ep.online(),15)
    conn = None
    try:
        if p.host:
            secret = secrets.token_bytes(16)
            p.expiry = time.monotonic()+TTL
            p.invite = make_invite(ep,secret)
            p.status = 'Waiting for a friend'
            while not p.stop.is_set():
                remaining = p.expiry-time.monotonic()
                if remaining<=0:
                    raise ValueError('Invite expired. Host again to get a new code.')
                try:
                    incoming = await asyncio.wait_for(ep.accept_next(),remaining)
                except TimeoutError as e:
                    raise ValueError('Invite expired. Host again to get a new code.') from e
                if incoming is None:
                    raise ConnectionError()
                try:
                    conn = await asyncio.wait_for(accept(incoming),6)
                    result = await asyncio.wait_for(authorize(p,conn,secret),7)
                    break
                except (iroh.IrohError,CryptoError,ValueError,OSError):
                    if conn:
                        conn.close(1,b'unavailable')
                        conn = None
            else:
                return
        else:
            addr,secret = target
            conn = await asyncio.wait_for(ep.connect(addr,ALPN),15)
            result = await asyncio.wait_for(authorize(p,conn,secret),8)
        if not p.stop.is_set():
            await exchange(p,conn,*result)
    finally:
        if conn:
            conn.close(0,b'left')


async def serve(p,target):
    opts = iroh.EndpointOptions(preset=iroh.preset_minimal(),alpns=[ALPN],
                                relay_mode=iroh.RelayMode.custom_from_urls(list(RELAYS)))
    ep = await asyncio.wait_for(iroh.Endpoint.bind(opts),10)
    job = asyncio.create_task(session(p,target,ep))
    try:
        while not job.done() and not p.stop.is_set():
            await asyncio.sleep(.1)
        if job.done():
            await job
    finally:
        job.cancel()
        await asyncio.gather(job,return_exceptions=True)
        await asyncio.wait_for(ep.close(),4)


def run(p,target):
    try:
        asyncio.run(serve(p,target))
    except Exception as error:
        if p.peer:
            p.status = 'Connection lost. Host again for a new invite.'
        elif isinstance(error,ValueError):
            p.status = str(error)
        elif p.host:
            p.status = 'Relay unavailable. Check your connection or try LAN.'
        else:
            p.status = 'Join failed. Check the invite, friend restriction and preview version.'
        p.failure = type(error).__name__
    finally:
        p.leave()
