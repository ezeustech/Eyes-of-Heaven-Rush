"""Build the offline Rush combat profile from the user's English CUSA04909 1.00 data.

Run from the repository root. The original remains read-only. Redirect only
selected entries in the separate Rush2 archive through a new tail directory.
"""
import hashlib
import os
from collections import Counter
from rush_archive import cache, source, original, target, toc, utf, re, struct, json, ET, sys

# Changes are restricted to the owning fighter. Keep form, range and
# resource gates in the native action graph. Absolute HP triggers follow
# Rush's 2x life pool. Percentages are already relative to the new maximum.
FIGHTERS = {
    '1jnt01': {'LastPowerLife': 20000, 'LastPowerAtkLife': 2000},
    '2jsp01': {'ReflectAreaLv2': 115, 'ReflectAreaLv3': 185},
    '3dio01': {'cureLifeDelayTimeHighTension': 150,
               'cureLifeRecoverValueHighTension': 2, 'AbsorbRate': 1},
    '3jtr01': {'SpStepCost': 20, 'SpStepMoveFrame': 2},
    '4jtr01': {'SpStepCost': 20, 'SpStepMoveFrame': 2},
    '3pln01': {'BunshinDelayFrame': 2, 'BunshinGaugeRecoverFrame': 720},
    '4jsk01': {'FuryMode_Forward_SpdRate': 1.12},
    '5dvl01': {'Epitaph_Range': 480, 'Epitaph_Stiffen': 6},
    '6pci01': {'PrimeNumLife': 25998},
    '7jny01': {'TuskRecoverSpeedHerb': 1.55, 'Act4Range': 1450},
    '7vtn01': {'LoveTrainGaugeMax': 3900, 'LoveTrainRecoverFrame': 510},
}

COMMON = {
    'RevengeGaugeRatePositive': .045, 'RevengeGaugeRatePassive': .063,
    'DualComboLvDHGaugeRate1': 2.25, 'DualComboLvDHGaugeRate2': 2.5,
    'DualComboLvDHGaugeRate3': 2.75, 'DualComboFinishDHGaugeRate': .02,
    'DualComboFinishInputFrame': 108, 'DualComboGaugeRate': 1.05,
    'DualComboWaitFrame': 90, 'JumpCoefControl': .63, 'VJumpCoefControl': .31,
    'justGrdInvicibleTime': 7, 'justGrd_Consumption': 18,
    'counterblowDamageRate': 1.12, 'counterblowAirDamageRate': 1.15,
    'GuardCancelStepInvincibleFrame': 3,
    # Keep guard stun, hit frames and perfect input windows intact.
    'StaminaRecovery_OverheatDelay': 14, 'StaminaRecovery_Move': .58,
    'jmpLandGrdRcvDelayCnt': 1, 'DownLoopFrame': 8, 'FrameDmgAir2Rcv': 8,
    'P_Dash_DecelertionEd': 2, 'P_Dash_DecelertionLp': 5,
    'Resolution_QuakeFrame': 4, 'Resolution_HitStop': 5, 'BackAttackHitStop': 9,
    'StaminaRecovery': .72, 'StaminaRecovery_Atk': .12, 'BurstGaugeRecovery': .75,
}
COST = {'Step_Consume_Front': .18, 'Step_Consume_Side': .18, 'Step_Consume_Back': .21,
        'Jump_Consume': .10, 'StepCancelAttack_Consume': .14, 'StepCancelGuard_Consume': .30,
        'JumpCancel_Consume': .17, 'P_Dash_Consume': .20}
stats = Counter()
def tune_param(k, v, common):
    if common and k in COMMON:
        return str(COMMON[k])
    if k in COST and float(v) > COST[k]:
        return str(COST[k])
    if k in ('P_Dash_Frame','P_Dash_InitVel','P_Dash_SpdMin') and float(v)>0:
        return str(max(1,round(float(v)*{'P_Dash_Frame':.96,'P_Dash_InitVel':1.04,'P_Dash_SpdMin':1.03}[k])))
    if re.fullmatch(r'RecastLevel[1-5]|RecastFrameStyleAction',k) and 10<=float(v)<=1800:
        return str(round(float(v)*.7))
    return v

def xml_data(b, common, changes, fighter):
    overrides=FIGHTERS.get(fighter,{})
    found=set()
    start=b.index(b'<?xml')
    end=b.index(b'</_root>',start)+8
    def sub(m):
        k,v=m[1].decode(),m[2].decode()
        if k in overrides:
            found.add(k)
            new=str(overrides[k])
        else:
            new=tune_param(k,v,common)
        if new!=v:
            changes.append((k,v,new))
            stats['parameters']+=1
        return m[0][:m.start(2)-m.start()]+new.encode()+b'"'
    xml=re.sub(rb'name="([^"]+)" value="([^"]*)"',sub,b[start:end])
    assert found==overrides.keys(), (fighter,overrides.keys()-found)
    if len(xml)>end-start:
        xml=xml.replace(b'\r\n',b'\n',len(xml)-(end-start))
    if len(xml)>end-start:
        xml=re.sub(rb'>\s+<',b'><',xml)
    assert len(xml)<=end-start
    xml=xml[:-8]+b' '*(end-start-len(xml))+xml[-8:]
    assert len(ET.fromstring(xml))==len(ET.fromstring(b[start:end]))
    return b[:start]+xml+b[end:]

def u32(b,i):
    return struct.unpack_from('<I',b,i)[0]
def be(b,i):
    return struct.unpack_from('>I',b,i)[0]
def speed(frame,rate):
    # The same 192-byte event used by atk_charge and bas_dash_ed, including reset on exit.
    e=bytearray(192)
    struct.pack_into('<II',e,48,frame,153)
    struct.pack_into('<f',e,76,rate)
    return e

def motions(b,changes):
    assert b[:4]==b'NUCC'
    pos=28+be(b,16)
    while pos+12<=len(b):
        size=be(b,pos)
        end=pos+12+size
        if b'PL_ANM_ATK_' in b[pos:end]:
            break
        pos=end
    else:
        return b
    assert end<=len(b) and be(b,pos+12)==size-4
    out=bytearray(b)
    records=[m.start() for m in re.compile(b'PL_ANM_').finditer(b,pos,end)]
    for i,stop in reversed(list(zip(records,records[1:]))):
        anim=b[i+32:i+64].split(b'\0')[0].decode('ascii','replace')
        count=u32(b,i+108)
        # Attack hit definitions and linked actions have extended payloads.
        # Only accept complete records with known strides and an exact end.
        # Only touch normal ground recovery and the non-attacking dash exit.
        # Reset playback on exit, exactly like the stock dash speed events.
        key=b[i:i+32].split(b'\0')[0]
        if key==b'PL_ANM_BAS_RECOVERY' and count==0 and stop==i+156:
            struct.pack_into('<I',out,i+108,2)
            out[stop:stop]=speed(9998,1.55)+speed(9999,1.)
            changes.append((anim,'getup rate',1.55))
            stats['getups']+=1
            continue
        if not 1<=count<=80:
            continue
        events=[]
        h=i+156
        for _ in range(count):
            if h+192>stop:
                break
            f,op=struct.unpack_from('<II',b,h+48)
            events.append((h,f,op,u32(b,h)))
            h+=192+{29:472,272:944}.get(op,0)
        if h!=stop or len(events)!=count or any(f>9999 or op>700 for _,f,op,_ in events):
            continue
        rates=[(j,f,struct.unpack_from('<f',b,j+76)[0]) for j,f,op,_ in events if op==153]
        resets=any(t==9999 and x==1 for _,t,x in rates)
        def faster(at,frame,old,new):
            if old>=new or old<=0:
                return
            struct.pack_into('<f',out,at+76,new)
            changes.append((anim,'recovery rate',frame,round(old,3),new))
            stats['recovery rate edits']+=1
        if key==b'PL_ANM_BAS_DASH_ED':
            if resets:
                for j,f,r in rates:
                    if f==9998 and 0<r<1.2:
                        faster(j,f,r,1.2)
                        stats['dash exits']+=1
            elif not rates:
                struct.pack_into('<I',out,i+108,count+2)
                out[stop:stop]=speed(9998,1.2)+speed(9999,1.)
                changes.append((anim,'dash exit',1.2))
                stats['dash exits']+=1
            continue
        basic=re.fullmatch(r'[a-z0-9]{6}_atk_(?:r_)?(?:air_)?(?:[lh]\d|dash|(?:s_)?charge)(?:_\d+)?',anim)
        heavy=basic and ('_h' in anim or anim.endswith('charge'))
        skill=re.fullmatch(r'[a-z0-9]{6}_spa_(?:r_)?\d+_(?:ed|end|str|hit)',anim)
        step=re.fullmatch(r'[a-z0-9]{6}_bas_(?:r_)?step_(?:front|left|right|back)',anim)
        if anim.endswith('_atk_dash') and i+156+192*count!=stop:
            continue
        if not (basic or skill or step):
            continue
        mask=0x800000 if step else 0xc0000
        windows=[(j,f) for j,f,op,m in events if op==107 and 3<=f<=55 and m&mask and
                 any(o==108 and t>f and (v&m)==m for _,t,o,v in events)]
        if not windows:
            continue
        insertion,frame=windows[0]
        hit_end=max([f for _,f,op,_ in events if op in (30,68) and f<9998]+[0])
        # Keep the hit and follow-up timeline intact. Let directional steps
        # branch sooner, using only cancel permissions already paired here.
        advance=.52 if step else .30 if skill else .38
        new=max(3,frame-min(8,round(frame*advance)))
        if new<frame:
            for j,f,op,m in events:
                if op==107 and f==frame and m&(mask|0x208000) and any(
                        o==108 and t>f and (v&m)==m for _,t,o,v in events):
                    struct.pack_into('<I',out,j+48,new)
            changes.append((anim,'window',frame,new))
            stats['earlier windows']+=1
        if step or skill or anim.endswith('_atk_dash') or '--windows-only' in sys.argv:
            continue
        # Shorten the locked animation after its original recovery point.
        # Keep normal playback through the final active hit frame.
        tail=max(frame,hit_end)
        if tail>55 or any(t>tail and t<9998 and o in (29,260,272) for _,t,o,_ in events):
            continue
        rate=1.72 if heavy else 1.30
        if rates:
            if not resets:
                continue
            late=[(j,f,r) for j,f,r in rates if tail<=f<9998]
            if late:
                for j,f,r in late:
                    if .15<=r<1.0 or (r==1.0 and heavy and f==tail):
                        faster(j,f,r,rate)
                # Respect authored rate changes. Charge attacks often
                # already speed up, but much later than the hit.
                if not (heavy and min(f for _,f,_ in late)>tail+5 and all(r>=1 for _,_,r in late)):
                    continue
            elif not any(f<tail and r==1 for _,f,r in rates):
                continue
        extra=speed(tail,rate)
        if not rates:
            extra+=speed(9999,1.0)
        struct.pack_into('<I',out,i+108,count+len(extra)//192)
        out[insertion:insertion]=extra
        changes.append((anim,'recovery start',tail,rate))
        stats['heavy tails' if heavy else 'other attack tails']+=1
    added=len(out)-len(b)
    struct.pack_into('>I',out,pos,size+added)
    struct.pack_into('>I',out,pos+12,size+added-4)
    assert out[end+added:]==b[end:]
    return bytes(out)

def plan():
    edits={}
    log={}
    with original.open('rb') as src:
        for n,o,z in toc(original):
            motion=re.fullmatch(r'data/spc/[1-8][a-z0-9]{5}prm\.bin\.xfbin',n)
            if not motion and not n.endswith('_constParam.xfbin'):
                continue
            src.seek(o)
            data=src.read(z)
            changes=[]
            # Redirect every motion file to cover older Rush2 edits underneath.
            # Event sizes are checked again when the archive is verified.
            if motion:
                patched=data if '--stock-motion' in sys.argv else motions(data,changes)
                if not changes:
                    changes.append(('stock motion events',))
            else:
                fighter=n.rsplit('/',1)[-1].split('_')[0]
                patched=xml_data(data,fighter=='0cmn01',changes,fighter)
            if changes:
                log[n]=changes
                stats['motion files' if motion else 'parameter files']+=1
                edits[n]=patched
    assert FIGHTERS.keys() <= {n.rsplit('/',1)[-1].split('_')[0] for n in log if n.endswith('_constParam.xfbin')}
    return edits,log

def build(edits):
    with original.open('rb') as src:
        header=bytearray(src.read(2048))
        h=utf(header[16:])[0]
        assert h['Files']==4710 and h['Align']==h['ContentOffset']==2048
        assert h['TocOffset']==3114002432 and h['EtocOffset']==3114235904
        src.seek(h['TocOffset'])
        directory=bytearray(src.read())
    # CUSA04909 uses uncompressed 28-byte TOC rows and no TOC checksum.
    assert directory[:4]==b'TOC ' and directory[42:44]==b'\0\x1c'
    first=16+8+be(directory,24)
    header_row=16+8+be(header,24)
    base=original.stat().st_size
    tail=bytearray(bytes(-base%2048))
    growth=0
    for idx,(n,o,z) in enumerate(toc(original)):
        if n not in edits:
            continue
        at=first+28*idx+8
        assert struct.unpack_from('>IIQ',directory,at)==(z,z,o-2048)
        blob=edits[n]
        struct.pack_into('>IIQ',directory,at,len(blob),len(blob),base+len(tail)-2048)
        growth+=len(blob)-z
        tail.extend(blob)
        tail.extend(bytes(-len(blob)%2048))
    delta=base+len(tail)-h['TocOffset']
    for off,key in ((16,'ContentSize'),(24,'TocOffset'),(40,'EtocOffset'),
                    (56,'EnabledPackedSize'),(64,'EnabledDataSize')):
        assert struct.unpack_from('>Q',header,header_row+off)[0]==h[key]
        struct.pack_into('>Q',header,header_row+off,h[key]+(delta if off<56 else growth))
    tail.extend(directory)
    return bytes(header),bytes(tail)

def verify(edits):
    files={n:(o,z) for n,o,z in toc(target)}
    assert len(files)==4710
    with target.open('rb') as f:
        for n,expected in edits.items():
            o,z=files[n]
            f.seek(o)
            assert f.read(z)==expected,n
    print('Verified',len(edits),'redirected files')

def install(edits,log,header,tail):
    assert not original.samefile(target) and target.stat().st_nlink==1
    base=original.stat().st_size
    with original.open('rb') as src:
        stock=src.read(2048)
    with target.open('rb') as f:
        before=f.read(2048)
        if before==header:
            verify(edits)
            return
        assert before==stock and target.stat().st_size==base
        assert list(toc(original))==list(toc(target))
    backup=target.parents[2]/'Rush-fast-backup'
    backup.mkdir(exist_ok=True)
    manifest=backup/'restore.json'
    info=dict(length=base,header=stock.hex(),patched=header.hex(),tail_size=len(tail),
              tail_hash=hashlib.sha256(tail).hexdigest())
    if manifest.exists():
        assert json.loads(manifest.read_text())==info
    else:
        manifest.write_text(json.dumps(info))
    with target.open('r+b') as f:
        try:
            f.seek(base)
            f.write(tail)
            f.flush()
            os.fsync(f.fileno())
            f.seek(base)
            assert f.read()==tail
            f.seek(0)
            f.write(header)
            f.flush()
            verify(edits)
        except BaseException:
            f.seek(0)
            f.write(stock)
            f.truncate(base)
            raise
    (backup/'changes.json').write_text(json.dumps(log,indent=2))

def restore():
    manifest=target.parents[2]/'Rush-fast-backup/restore.json'
    info=json.loads(manifest.read_text())
    assert not original.samefile(target) and target.stat().st_nlink==1
    with target.open('r+b') as f:
        assert f.read(2048).hex()==info['patched']
        f.seek(info['length'])
        assert hashlib.sha256(f.read()).hexdigest()==info['tail_hash']
        f.seek(0)
        f.write(bytes.fromhex(info['header']))
        f.flush()
        f.truncate(info['length'])
    manifest.rename(manifest.with_name('restored-'+info['tail_hash'][:10]+'.json'))

if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('Validation required')
    if '--restore' in sys.argv:
        restore()
    else:
        edits,log=plan()
        print(stats)
        header,tail=build(edits)
        print(len(tail),'additional bytes')
        if '--apply' in sys.argv:
            install(edits,log,header,tail)
        elif '--verify' in sys.argv:
            verify(edits)
