#include "../src/odyssey_sync.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(sizeof(OdHistory)<=OD_AI-OD_INPUT);
    assert(sizeof(OdDecisions)*2<=OD_FRAME-OD_AI);
    OdysseyPartner raw={.lx=255,.ly=128,.rx=128,.ry=128,.connected=1},decoded={0};
    OdHistory h={0};
    OdSample last=od_sample(9,12,raw,0,1);
    h.frame[0]=od_sample(9,14,raw,0,1);
    raw.buttons=0x4008;
    h.frame[1]=od_sample(9,13,raw,1,0);
    assert(!od_next_sample(&h,10,&last,&decoded));
    assert(od_next_sample(&h,9,&last,&decoded) && decoded.buttons==0x4000);
    assert(last.tick==13 && last.x==32766 && last.y==0);
    assert(od_next_sample(&h,9,&last,&decoded) && !decoded.buttons);
    assert(last.tick==14 && last.y==32766 && last.x==0);
    h.frame[0].tick=2;
    assert(!od_next_sample(&h,9,&last,&decoded));
    uint32_t data[120]={0},copy[120]={0};
    data[0x20/4]=1;data[0x94/4]=1;data[0x114/4]=1;
    copy[0x114/4]=UINT32_MAX;copy[0x24/4]=1;
    float xy[]={-.6f,.8f};
    memcpy(data+0x3c/4,xy,sizeof xy);
    OdDecision d=od_capture(data,7,12,1);
    assert(!od_replay(copy,&d,6));
    assert(od_replay(copy,&d,7));
    assert(copy[0x20/4]==1 && copy[0x94/4]==1 && copy[0x24/4]==0);
    assert(copy[0x114/4]==UINT32_MAX && !memcmp(copy+0x3c/4,xy,sizeof xy));
    d.target=3;assert(!od_replay(copy,&d,7));
    d.target=1;d.vectors[0]=NAN;assert(!od_replay(copy,&d,7));
    puts("Party input history, round boundaries and CPU commands passed.");
}
