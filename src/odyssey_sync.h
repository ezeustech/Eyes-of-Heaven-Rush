#pragma once
#include "odyssey_link.h"
#include "odyssey_partner.h"
#include <math.h>
#include <string.h>

// Include the preceding two samples so a dropped datagram need not erase a tap.
typedef struct {
    uint32_t serial,tick;
    uint16_t buttons;
    uint8_t lx,ly,rx,ry,l2,r2;
    int16_t x,y;
} OdSample;
typedef struct { OdSample frame[3]; } OdHistory;
static inline OdSample od_sample(unsigned serial,unsigned tick,OdysseyPartner p,float x,float y){
    OdSample s={serial,tick,(uint16_t)(p.buttons&0xfff6),p.lx,p.ly,p.rx,p.ry,p.l2,p.r2,0,0};
    float d=sqrtf(x*x+y*y);
    if(d>.01f && d<2){
        s.x=(int16_t)(x/d*32766);s.y=(int16_t)(y/d*32766);
    }
    return s;
}
static inline int od_next_sample(const OdHistory *h,unsigned serial,OdSample *last,OdysseyPartner *p){
    const OdSample *s=h->frame;
    if(!serial || s->serial!=serial || !s->tick)return 0;
    unsigned prev=last->serial==serial?last->tick:0;
    if(s->tick<prev)return 0;
    // Recover a missed button edge without queuing stale movement.
    if(prev && s->tick>prev+1){
        for(int i=2;i>0;i--){
            const OdSample *old=&h->frame[i];
            if(old->serial==serial && old->tick>prev && old->tick<s->tick &&
               old->buttons!=last->buttons){s=old;break;}
        }
    }
    *last=*s;
    *p=(OdysseyPartner){s->buttons&0xfff6,s->lx,s->ly,s->rx,s->ry,s->l2,s->r2,1};
    return 1;
}

// Replicate only the CPU controller's documented scalar getters and the
// three movement vectors. Never copy objects, pointers or native IDs.
typedef struct {
    uint32_t serial,tick,flags[4];
    float vectors[9];
    uint32_t target;
} OdDecision;
static inline int od_binary(unsigned off){
    return (off>=0x18 && off<=0x38) ||
        (off>=0x60 && off<=0xe8 && off!=0x6c) || off==0xf0 ||
        (off>=0x104 && off<=0x10c) || (off>=0x118 && off<=0x130) ||
        (off>=0x144 && off<=0x168) || (off>=0x174 && off<=0x1d4);
}
static inline OdDecision od_capture(const uint32_t *raw,unsigned serial,unsigned tick,unsigned target){
    OdDecision d={.serial=serial,.tick=tick,.target=target};
    for(unsigned i=6;i<=0x1d4/4;i++){
        if(od_binary(i*4) && raw[i]==1)d.flags[i/32]|=1u<<(i%32);
    }
    memcpy(d.vectors,raw+0x3c/4,sizeof d.vectors);
    return d;
}
static inline int od_replay(uint32_t *raw,const OdDecision *d,unsigned serial){
    if(!serial || d->serial!=serial || !d->tick || d->target>2)return 0;
    for(unsigned i=0;i<9;i++)if(!(fabsf(d->vectors[i])<=1.01f))return 0;
    for(unsigned i=6;i<=0x1d4/4;i++){
        if(od_binary(i*4) && raw[i]<=1)raw[i]=(d->flags[i/32]>>(i%32))&1;
    }
    memcpy(raw+0x3c/4,d->vectors,sizeof d->vectors);
    return 1;
}

// One host step owns the two consumed controls, two CPU decisions and
// four health/position samples. The sender commits complete steps only.
typedef struct {
    uint16_t buttons;
    uint8_t lx,ly,rx,ry;
    // This reader uses digital L2/R2 in buttons. Reuse the two unused
    // analog pressure bytes for the resolved stick angle in native units.
    uint16_t angle;
    int16_t x,y;
} OdControl;
typedef struct { uint32_t flags[4]; float vectors[9]; uint32_t target; } OdIntent;
// A fighter can take several contacts within one controller pass. The host
// publishes the last resolved life state and the number of contacts per
// fighter, so a rapid combo cannot evict another slot's KO from the packet.
enum { OD_KO=1, OD_AFTER_LIFE=2, OD_ACTIVE=65535 };
typedef struct {
    float hp[4],recovery[4];
    uint8_t contacts[4],status[4]; // high nibble holds the three broken bars
    uint16_t cooldown[4];          // milliseconds left at the start of the step
} OdCombat;
static inline int od_combat_valid(const OdCombat *c,unsigned id,float maximum){
    if(id>=4 || (c->cooldown[id]!=OD_ACTIVE && c->cooldown[id]>15000))return 0;
    if(!c->contacts[id])return !c->status[id] && !c->hp[id] && !c->recovery[id];
    return !(c->status[id]&12) && (c->status[id]>>4)<=8 &&
        (!(c->status[id]&OD_KO) || c->hp[id]==0) &&
        c->hp[id]>=0 && c->hp[id]<=maximum &&
        c->recovery[id]>=0 && c->recovery[id]<=maximum;
}
static inline void od_record_hit(OdCombat *c,unsigned id,float hp,float recovery,
                                 unsigned bars,int ko,int after){
    if(id>=4 || bars>8)return;
    c->hp[id]=hp;
    c->recovery[id]=recovery;
    c->status[id]=(uint8_t)((bars<<4)|(ko && !hp?OD_KO:0)|(after?OD_AFTER_LIFE:0));
    if(c->contacts[id]<255)++c->contacts[id];
}
static inline uint16_t od_cooldown(uint64_t now,uint64_t until,unsigned active){
    if(active)return OD_ACTIVE;
    if(until<=now)return 0;
    return (uint16_t)(until-now>15000?15000:until-now);
}
// The host chooses a salt for this battle tick. Count draws separately
// per game call site so a different camera cannot advance the hit rolls.
typedef struct {
    uint32_t salt;
    uint8_t erase[4];  // native Diavolo activation, 0 absent, 1 normal, 2 special
    uint16_t stop[4];  // 0 absent, 1..65535 normalized time-stop charge
} OdEvents;
typedef struct { uint32_t site, draws; } OdRoll;
static inline uint32_t od_mix(uint32_t x){
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
static inline uint32_t od_roll(OdRoll *table,uint32_t salt,uint32_t site,uint32_t fallback){
    if(!salt || !site)return fallback;
    unsigned index=od_mix(site)&255u;
    for(unsigned i=0;i<256;i++){
        OdRoll *slot=&table[(index+i)&255u];
        if(slot->site && slot->site!=site)continue;
        slot->site=site;
        return od_mix(od_mix(site^salt)+slot->draws++)>>1;
    }
    return fallback;
}
static inline uint16_t od_charge(float fraction){
    return fraction>=0 && fraction<=1 ? (uint16_t)(1u+(unsigned)(fraction*65534.f+.5f)) : 0;
}
static inline float od_fraction(uint16_t charge,float fallback){
    return charge ? (float)(charge-1u)/65534.f : fallback;
}
typedef struct { float hp,x,y,z,recovery; } OdPose;
typedef struct {
    uint32_t serial,tick;
    uint8_t bars[4];
    uint8_t poses,cpus,pads,focus;
    OdControl control[2];
    OdIntent cpu[2];
    OdPose actor[4];
    uint16_t action[4]; // Diagnostic only. Never inject an action into the native state machine.
    OdCombat combat;
    OdEvents events;
} OdStep;
// A ledger belongs to one host step. Never consume a retransmission, other
// round, stale phase, or a result for a fighter with a different maximum.
typedef struct { uint32_t serial,tick; unsigned applied,life; uint8_t seen[4]; } OdLedger;
static inline int od_claim_hit(OdLedger *l,const OdStep *s,unsigned id,float maximum,int flush){
    if(id>=4 || !l->serial || l->serial!=s->serial || !l->tick || l->tick!=s->tick ||
       (l->applied&(1u<<id)) || !s->combat.contacts[id] ||
       !od_combat_valid(&s->combat,id,maximum))return 0;
    if(!flush && !!(s->combat.status[id]&OD_AFTER_LIFE)!=!!(l->life&(1u<<id)))return 0;
    l->applied|=1u<<id;
    return 1;
}

// A host can resolve several native contacts on the same fighter in one
// step. Let matching local calls run in order. Commit the wire result only
// on the final call, or at the phase boundary if a local call is missing.
enum { OD_IGNORE=0, OD_PARTIAL=1, OD_COMMIT=2 };
static inline int od_contact(OdLedger *l,const OdStep *s,unsigned id,float maximum){
    if(id>=4 || !l->serial || l->serial!=s->serial || !l->tick || l->tick!=s->tick ||
       (l->applied&(1u<<id)) || !od_combat_valid(&s->combat,id,maximum))return OD_IGNORE;
    unsigned count=s->combat.contacts[id];
    if(!count || l->seen[id]>=count)return OD_IGNORE;
    if(l->seen[id]+1u<count){
        l->seen[id]++;
        return OD_PARTIAL;
    }
    if(!od_claim_hit(l,s,id,maximum,0))return OD_IGNORE;
    l->seen[id]++;
    return OD_COMMIT;
}
static inline int od_life_due(const OdStep *s,unsigned serial,unsigned id){
    return id<4 && serial && s->serial==serial && s->tick && (s->poses&(1u<<id))!=0;
}
typedef struct { OdStep step[3]; } OdStream;
// Store a two-bit opponent selection for each fighter in the existing byte.
// 0 unknown, 1 unlocked, 2/3 opposing team's first/second slot.
static inline void od_set_focus(OdStep *s,unsigned id,unsigned focus){
    if(id>=4 || focus>3)return;
    unsigned shift=2*id;
    s->focus=(uint8_t)((s->focus&~(3u<<shift))|(focus<<shift));
}
static inline unsigned od_focus(const OdStep *s,unsigned id){
    return id<4 ? (s->focus>>(2*id))&3u : 0;
}
// CUSA04909 clamps HP to the remaining bars after the life callback.
// Send the three broken-bar flags separately from HP. Zero means absent.
static inline uint8_t od_bars(const uint32_t *flags){
    if(!flags || flags[0]>1 || flags[1]>1 || flags[2]>1)return 0;
    return (uint8_t)(1+flags[0]+2*flags[1]+4*flags[2]);
}
static inline int od_follow_bars(const OdStep *s,unsigned serial,unsigned id,
                                 float maximum,uint32_t *flags){
    if(!serial || s->serial!=serial || !s->tick || id>=4 ||
       !(s->poses&(1u<<id)) || !od_bars(flags) ||
       !(s->actor[id].hp>=0 && s->actor[id].hp<=maximum))return 0;
    unsigned packed=s->bars[id];
    if(!packed || packed>8 || packed==od_bars(flags))return 0;
    for(unsigned i=0;i<3;i++)flags[i]=((packed-1)>>i)&1u;
    return 1;
}
// One time base for combat powers. Frame matching is independent of
// packet delay, display rate, and how long either introduction took.
typedef struct { uint32_t serial,tick; unsigned held; } OdTriggers;
static inline unsigned od_press_r1(OdTriggers *before,const OdStep *s,unsigned serial){
    if(!serial || s->serial!=serial || !s->tick)return 0;
    if(before->serial!=serial)*before=(OdTriggers){.serial=serial};
    if(before->tick>=s->tick)return 0;
    unsigned held=0;
    for(unsigned i=0;i<2;i++){
        if((s->pads&(1u<<i)) && (s->control[i].buttons&0x800))held|=1u<<i;
    }
    unsigned pressed=held & ~before->held;
    before->held=held;
    before->tick=s->tick;
    return pressed;
}
static inline uint64_t od_clock_ms(uint32_t tick,unsigned hz){
    return (uint64_t)tick*1000/(hz?hz:30);
}

static inline OdControl od_pack_control(OdSample s){
    return (OdControl){s.buttons,s.lx,s.ly,s.rx,s.ry,0,s.x,s.y};
}
static inline OdysseyPartner od_unpack_control(OdControl s){
    return (OdysseyPartner){s.buttons&0xfff6,s.lx,s.ly,s.rx,s.ry,0,0,1};
}
// Each pair of pad bits encodes presence, heading validity and sign.
// Preserve both +/-180 degree endpoints (32768 native turn units).
static inline void od_store_angle(OdStep *s,unsigned id,int angle){
    if(id>=2 || !(s->pads&(1u<<id)) || angle < -32768 || angle > 32768)return;
    s->control[id].angle=(uint16_t)(angle<0?-angle:angle);
    s->pads=(uint8_t)((s->pads&~(16u<<id))|(4u<<id)|(angle<0?(16u<<id):0));
}
static inline int od_angle(const OdStep *s,unsigned serial,unsigned id,int fallback){
    if(!serial || s->serial!=serial || !s->tick || id>=2 ||
       (s->pads&(5u<<id))!=(5u<<id) || s->control[id].angle>32768)return fallback;
    int value=s->control[id].angle;
    return (s->pads&(16u<<id))?-value:value;
}
// Only the movement calculation uses this flat vector. The displayed
// camera and its pitch stay local.
static inline int od_project(const OdControl *pad,float *v){
    float x=pad->x/32766.f,y=pad->y/32766.f;
    float r=x*x+y*y;
    if(!(r>.99f && r<1.01f))return 0;
    float scale=1.f/sqrtf(r);
    v[0]=x*scale;v[1]=y*scale;v[2]=0.f;
    return 1;
}
static inline void od_record_cpu(OdStep *step,unsigned i,const uint32_t *raw,unsigned target){
    if(i>=2)return;
    OdDecision d=od_capture(raw,step->serial,step->tick,target);
    OdIntent *out=&step->cpu[i];
    memcpy(out->flags,d.flags,sizeof d.flags);
    memcpy(out->vectors,d.vectors,sizeof d.vectors);
    out->target=target;
    step->cpus|=1u<<i;
}
static inline int od_apply_cpu(const OdStep *step,unsigned i,unsigned serial,uint32_t *raw){
    if(i>=2 || !(step->cpus&(1u<<i)))return 0;
    const OdIntent *in=&step->cpu[i];
    OdDecision d={.serial=step->serial,.tick=step->tick,.target=in->target};
    memcpy(d.flags,in->flags,sizeof d.flags);
    memcpy(d.vectors,in->vectors,sizeof d.vectors);
    return od_replay(raw,&d,serial);
}
static inline int od_step_valid(const OdStep *s,unsigned serial){
    if(!serial || s->serial!=serial || !s->tick ||
       s->poses>15 || s->cpus>3 || s->pads>63)return 0;
    for(unsigned i=0;i<2;i++){
        if((s->pads&(4u<<i)) && !(s->pads&(1u<<i)))return 0;
        if((s->pads&(16u<<i)) && !(s->pads&(4u<<i)))return 0;
        if(s->control[i].angle>32768)return 0;
    }
    for(unsigned i=0;i<4;i++)if(s->events.erase[i]>2)return 0;
    for(unsigned i=0;i<4;i++)if(!od_combat_valid(&s->combat,i,1.e9f))return 0;
    for(unsigned i=0;i<4;i++)if(s->bars[i]>8 || (s->bars[i] && !(s->poses&(1u<<i))))return 0;
    for(unsigned i=0;i<4;i++)if(s->poses&(1u<<i)){
        const OdPose *p=&s->actor[i];
        if(!(p->hp>=0 && p->hp<=1.e9f && p->recovery>=0 && p->recovery<=1.e9f && fabsf(p->x)<50000 &&
             fabsf(p->y)<50000 && fabsf(p->z)<50000))return 0;
    }
    for(unsigned i=0;i<2;i++)if(s->cpus&(1u<<i)){
        if(s->cpu[i].target>2)return 0;
        for(unsigned j=0;j<9;j++)if(!(fabsf(s->cpu[i].vectors[j])<=1.01f))return 0;
    }
    return 1;
}
static inline void od_push_step(OdStream *history,const OdStep *s){
    history->step[2]=history->step[1];
    history->step[1]=history->step[0];
    history->step[0]=*s;
}
// Replay a missing tick from the redundant window. After a long outage
// resynchronize to the newest step rather than building an input queue.
static inline const OdStep *od_next_step(const OdStream *history,unsigned serial,unsigned previous){
    const OdStep *newest=&history->step[0];
    if(newest->tick<=previous || !od_step_valid(newest,serial))return NULL;
    if(newest->tick-previous<=3){
        for(unsigned i=1;i<3;i++){
            const OdStep *s=&history->step[i];
            if(s->tick==previous+1 && od_step_valid(s,serial))return s;
        }
    }
    return newest;
}
// Damage can leave recoverable life above current HP. Replaying only
// current HP lets local regeneration repeatedly undo a correction.
static inline int od_follow_recovery(const OdStep *s,unsigned serial,unsigned id,float maximum,float *target){
    if(!serial || serial!=s->serial || !s->tick || !target || id>=4 || !(s->poses&(1u<<id)))return 0;
    const OdPose *p=&s->actor[id];
    if(!(p->hp>=0 && p->hp<=maximum && p->recovery>=0 && p->recovery<=maximum))return 0;
    *target=p->recovery;
    return 1;
}
static inline int od_follow_pose(const OdStep *s,unsigned serial,unsigned id,float maximum,
                                 float *hp,float *pos){
    if(!serial || s->serial!=serial || !s->tick || id>=4 ||
       !(s->poses&(1u<<id)) || !pos || !hp)return 0;
    const OdPose *p=&s->actor[id];
    if(!(p->hp>=0 && p->hp<=maximum && fabsf(p->x)<50000 &&
         fabsf(p->y)<50000 && fabsf(p->z)<50000))return 0;
    *hp=p->hp;
    // This position is from the identical pre-command phase of the host
    // step. Never project a velocity through a turn, hit or jump.
    // A zero-life fighter can still move until the engine resolves the
    // final hit (falls, hit stop, delayed KO). Keep its position in step.
    if(s->tick>10){
        float dx=p->x-pos[0],dy=p->y-pos[1],dz=p->z-pos[2];
        float d2=dx*dx+dy*dy+dz*dz;
        if(d2>0.f && d2<16000000.f){
            pos[0]=p->x;pos[1]=p->y;pos[2]=p->z;
        }
    }
    return 1;
}
