#include "../src/odyssey_sync.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(sizeof(OdHistory)<=OD_FRAME-OD_INPUT);
    assert(sizeof(OdStream)<=OD_FRAME-OD_STEPS);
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
    OdStream stream={0};
    OdStep step={.serial=7,.pads=3,.poses=1};
    step.actor[0]=(OdPose){100,11,12,13,100};
    step.action[0]=3;
    step.control[1]=od_pack_control(od_sample(7,11,raw,0,1));
    od_record_cpu(&step,0,data,1);
    for(int i=1;i<=5;i++){
        step.tick=i;
        od_push_step(&stream,&step);
    }
    const OdStep *s=od_next_step(&stream,7,2);
    assert(s && s->tick==3 && s->serial==7 && s->cpu[0].target==1);
    assert(od_unpack_control(s->control[1]).buttons==0x4000);
    assert(od_apply_cpu(s,0,7,copy) && !od_apply_cpu(s,1,7,copy));
    assert(!od_next_step(&stream,7,5) && !od_next_step(&stream,8,4));
    assert(od_next_step(&stream,7,1)->tick==5);
    float xyz[]={1,2,3},hp=23;
    step.tick=12;
    assert(od_follow_pose(&step,7,0,100,&hp,xyz) && hp==100 && xyz[0]==11);
    float recovery=33;
    assert(!od_follow_recovery(&step,8,0,100,&recovery) && recovery==33);
    assert(od_follow_recovery(&step,7,0,100,&recovery) && recovery==100);
    step.actor[0].recovery=NAN;
    assert(!od_step_valid(&step,7) && !od_follow_recovery(&step,7,0,100,&recovery));
    step.actor[0].recovery=110;
    assert(!od_follow_recovery(&step,7,0,100,&recovery));
    step.actor[0].recovery=100;
    // A tiny drift on a close hit must not accumulate into different hitboxes.
    xyz[0]=11.12f;
    assert(od_follow_pose(&step,7,0,100,&hp,xyz) && xyz[0]==11);
    step.actor[0].hp=0;xyz[1]=923;
    assert(od_follow_pose(&step,7,0,100,&hp,xyz) && hp==0 && xyz[1]==12);
    step.actor[0].x=NAN;
    assert(!od_step_valid(&step,7) && !od_follow_pose(&step,7,0,100,&hp,xyz));
    step.actor[0].x=0;
    step.cpu[0].target=3;
    assert(!od_step_valid(&step,7));
    puts("Party frame history, boundary checks, input replay, poses and CPU commands passed.");
}
