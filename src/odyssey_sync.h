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
typedef struct { OdDecision frame[3]; } OdDecisions;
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
