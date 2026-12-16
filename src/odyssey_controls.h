#pragma once
#include "odyssey_partner.h"

/* CUSA04909 1.00 fighter input, after the native menu/controller remap.
 * Each signed stick is split into four positive directional magnitudes. */
typedef struct {
    uint32_t pressed, released, held, up;
    int16_t sticks[8];
} OdysseyFighterInput;

// During a host-side action pause, the guest's local camera can leave
// locomotion active. Keep button edges (including frozen R1 counters)
// and the camera stick intact until the host resumes this fighter.
static inline void odyssey_hold_movement(OdysseyFighterInput *frame) {
    for(unsigned i=0;i<4;i++)frame->sticks[i]=0;
}

static inline int odyssey_axis(int v) {
    return (v-128)*32767/(v>=128?127:128);
}
static inline void odyssey_stick(int16_t *out,int x,int y) {
    x=odyssey_axis(x);
    y=-odyssey_axis(y);
    out[0]=y>0?y:0; out[1]=y<0?-y:0;
    out[2]=x<0?-x:0; out[3]=x>0?x:0;
}
static inline void odyssey_frame(OdysseyFighterInput *frame, OdysseyPartner p) {
    uint32_t before=frame->held;
    // The host owns pause and touchpad menus.
    uint32_t now=p.connected ? p.buttons & 0xfff6u : 0;
    frame->pressed=now&~before; frame->released=before&~now;
    frame->held=now; frame->up=~now;
    odyssey_stick(frame->sticks,p.connected?p.lx:128,p.connected?p.ly:128);
    odyssey_stick(frame->sticks+4,p.connected?p.rx:128,p.connected?p.ry:128);
}
