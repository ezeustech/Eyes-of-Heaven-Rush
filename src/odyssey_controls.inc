/* Keep ownership changes on the game's battle thread. */
#include "odyssey_link.inc"
#include "odyssey_controls.h"
typedef uintptr_t (__attribute__((sysv_abi)) *OdysseySelect)(uintptr_t,int,int);
static struct {
    uintptr_t owner, reader;
    OdysseyFighterInput input;
    unsigned ticks, samples;
    int trace;
} od_partner;

#include "odyssey_sync.h"
static _Thread_local unsigned od_cpu_id;
static _Thread_local uintptr_t od_cpu_query;
static unsigned od_keys[2],od_alive[2],od_key_round[2];
static int od_visible(unsigned slot);
static int od_available(uintptr_t base,uintptr_t query,unsigned serial,unsigned slot){
    typedef int (__attribute__((sysv_abi)) *Check)(uintptr_t,unsigned);
    return slot<2 && od_key_round[slot]==serial && od_alive[slot] && od_visible(slot) &&
           od_keys[slot]!=UINT32_MAX && ((Check)(base+0x3a5290))(query,od_keys[slot]);
}
_Static_assert(sizeof(OdStream)<=OD_FRAME-OD_STEPS,"party step layout");
_Static_assert(sizeof(OdHistory)<=OD_FRAME-OD_INPUT,"party input layout");
static OdStream od_stream;
static OdStep od_step;
static OdHistory od_sent;
static OdSample od_remote;
static float od_forward[2];
static unsigned od_round,od_seen,od_wait_misses,od_gaps,od_steps;
static uint64_t od_last_input;
static int od_fresh;
static unsigned od_last_life,od_intro;

int od_in_fight(unsigned serial){
    return serial && serial==od_round && od_intro==3 && od_steps>0;
}

int od_actor_frame(unsigned serial,unsigned id,float maximum,float *hp,float *pos,unsigned action){
    if(!serial || id>=4 || !pos || !hp)return 0;
    if(!id){
        od_last_life=od_steps;
        if(od_intro==1)od_intro=2;
    }
    if(serial!=od_step.serial)return 0;
    if(od_role()==1){
        od_step.actor[id]=(OdPose){*hp,pos[0],pos[1],pos[2],*hp};
        od_step.action[id]=(uint16_t)action;
        od_step.poses|=1u<<id;
        return 0;
    }
    if(!od_fresh)return 0;
    if(od_partner.trace && (od_step.poses&(1u<<id))){
        const OdPose *s=&od_step.actor[id];
        float dx=s->x-pos[0],dy=s->y-pos[1],dz=s->z-pos[2];
        printf("Pair check %u %u act %x/%x hp %.0f/%.0f error %.2f\n",od_step.tick,id,
            action,od_step.action[id],*hp,s->hp,sqrtf(dx*dx+dy*dy+dz*dz));
    }
    return od_follow_pose(&od_step,serial,id,maximum,hp,pos);
}

static void od_recovery_tick(unsigned id,uintptr_t life){
    if(id>=4 || !od_round || od_step.serial!=od_round || !(od_step.poses&(1u<<id)))return;
    float *target=(float*)(life+0x8c);
    const float maximum=*(float*)(life+0x1c);
    if(od_role()==1){
        if(*target>=0 && *target<=maximum)od_step.actor[id].recovery=*target;
    }else if(od_fresh)od_follow_recovery(&od_step,od_round,id,maximum,target);
}

static void __attribute__((ms_abi)) od_cpu_commands(uint64_t a,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs) {
    (void)a;(void)b;(void)c;
    unsigned serial=rot_pair_sending(),id=od_cpu_id;
    uintptr_t q=od_cpu_query;
    od_cpu_id=0;
    if(id<2 || id>3 || !q || !serial || od_step.serial!=serial)return;
    unsigned i=id-2,tick=od_step.tick;
    unsigned *raw=(unsigned*)regs[0],target=0;
    unsigned *lock=(unsigned*)(q+0xa0),*active=(unsigned*)(q+0xac);
    if(od_role()==1){
        if(*active && (*lock==od_keys[0] || *lock==od_keys[1])){
            unsigned preferred=i^((tick/270)&1);
            if(od_available(base,q,serial,preferred))*lock=od_keys[preferred];
            else if(od_available(base,q,serial,preferred^1))*lock=od_keys[preferred^1];
            target=(*lock==od_keys[1])?2:1;
        }
        od_record_cpu(&od_step,i,raw,target);
    }else{
        if(!od_fresh || !od_apply_cpu(&od_step,i,serial,raw))return;
        target=od_step.cpu[i].target;
        if(target && od_available(base,q,serial,target-1)){
            *lock=od_keys[target-1];*active=1;
        }else if(!target && (*lock==od_keys[0] || *lock==od_keys[1]))*active=0;
    }
    if(od_partner.trace && tick%10==1){
        OdDecision d=od_capture(raw,serial,tick,target);
        printf("Decision %u %u target %u flags %x %x %x %x xy %.3f %.3f\n",id,tick,target,
               d.flags[0],d.flags[1],d.flags[2],d.flags[3],d.vectors[0],d.vectors[1]);
    }
}
// Let the native camera solver calculate the actual view basis. Substitute
// the sender's horizontal basis only for the remote movement calculation.
static void __attribute__((ms_abi)) od_view_basis(uint64_t ctrl,uint64_t out,
        uint64_t base,uint64_t c,uint64_t *regs) {
    (void)c;
    typedef int (__attribute__((sysv_abi)) *Basis)(uintptr_t,uintptr_t);
    regs[7]=(unsigned)((Basis)(base+0x7f2670))(ctrl,out);
    if(!regs[7] || !od_round || !rot_pair_sending())return;
    uintptr_t owner=*(uintptr_t*)(ctrl+0x18);
    if(!owner || *(unsigned*)(owner+0x100))return;
    unsigned id=*(unsigned*)(owner+0x104);
    if(id>1)return;
    float *v=(float*)out;
    if(id==(unsigned)od_role()-1){
        od_forward[0]=v[0];od_forward[1]=v[1];
    }
    if(od_step.serial!=od_round || !(od_step.pads&(1u<<id)))return;
    OdControl *pad=&od_step.control[id];
    if(od_role()==1 && id==0){
        OdSample s=od_sample(od_round,od_step.tick,(OdysseyPartner){0},v[0],v[1]);
        pad->x=s.x;pad->y=s.y;
    }else{
        float x=pad->x/32766.f,y=pad->y/32766.f;
        float len=sqrtf(v[0]*v[0]+v[1]*v[1]);
        if(x*x+y*y>.99f && x*x+y*y<1.01f && len>.01f && len<2){
            v[0]=x*len;v[1]=y*len;
        }else if(od_role()==1){
            // Save the actual fallback basis used by the host for the first step.
            OdSample s=od_sample(od_round,od_step.tick,(OdysseyPartner){0},v[0],v[1]);
            pad->x=s.x;pad->y=s.y;
        }
    }
}
static void od_send_controls(unsigned serial) {
    OdysseyPartner pad;
    runtime_odyssey_local(&pad);
    OdSample *s=od_sent.frame;
    s[2]=s[1];s[1]=s[0];
    s[0]=od_sample(serial,s[0].serial==serial?s[0].tick+1:1,pad,od_forward[0],od_forward[1]);
    od_publish(OD_INPUT,&od_sent,sizeof od_sent);
    if(od_partner.trace && s[0].tick%60==1)
        printf("Steering %u stick %d %d basis %d %d\n",s[0].tick,pad.lx,pad.ly,s[0].x,s[0].y);
}

static OdysseyPartner od_read_controls(unsigned serial){
    OdysseyPartner p={.lx=128,.ly=128,.rx=128,.ry=128,.connected=1};
    OdHistory h;
    unsigned prev=od_remote.tick;
    if(serial && od_receive_phase(OD_INPUT,&h,sizeof h,od_intro==3?serial:0) && od_next_sample(&h,serial,&od_remote,&p)){
        uint64_t now=GetTickCount64();
        if(prev!=od_remote.tick)od_last_input=now;
        if(now-od_last_input>220)p=(OdysseyPartner){.lx=128,.ly=128,.rx=128,.ry=128,.connected=1};
    }
    return p;
}

// Called once per native fighter pass on the battle thread, before P1.
// The shared-memory reader never holds a game or pad lock while waiting.
typedef struct { uint32_t serial,tick; } OdProgress;
static void od_pace_host(unsigned serial,unsigned tick){
    // Keep the oldest unacknowledged command in the three-frame window
    // when the guest stalls for shader compilation or stage loading.
    static unsigned previous=0,round=0;
    static int timedOut=0;
    if(round!=serial || tick==1){round=serial;previous=0;timedOut=0;}
    if(tick<=3 || tick-previous<=3)return;
    uint64_t started=GetTickCount64();
    while(rot_pair_live()){
        OdProgress ack;
        if(od_receive(OD_PROGRESS,&ack,sizeof ack) && ack.serial==serial &&
           ack.tick>previous && ack.tick<tick){
            previous=ack.tick;timedOut=0;
        }
        if(tick-previous<=3 || timedOut)return;
        if(GetTickCount64()-started>12000){
            timedOut=1;
            puts("Odyssey: guest stalled, releasing frame pacing");
            return;
        }
        Sleep(1);
    }
}
static void od_begin_step(unsigned serial){
    od_fresh=0;
    // Native character intros run for a random number of controller
    // passes. Life updates stop for the cinematic. Resume on the first
    // common gameplay frame, without counting the cinematic as combat.
    if(!od_intro && od_last_life && od_steps>od_last_life+8 && od_steps<700){
        od_intro=1;
        od_step=(OdStep){0};
        if(od_partner.trace)printf("Pair intro after %u\n",od_steps);
    }
    if(od_intro==1)return;
    if(od_intro==2){
        od_stream=(OdStream){0};
        OdProgress empty={0};
        od_publish(OD_PROGRESS,&empty,sizeof empty);
        if(od_role()==1)od_publish(OD_STEPS,&od_stream,sizeof od_stream);
        else {
            od_sent=(OdHistory){0};
            od_publish(OD_INPUT,&od_sent,sizeof od_sent);
        }
        // Publish readiness last. Neither peer may read the old input or
        // step window after its local gameplay tick resets to one.
        od_publish(OD_RESUME,&serial,sizeof serial);
        uint64_t started=GetTickCount64();
        unsigned other=0;
        uint64_t live=started;
        while(GetTickCount64()-started<30000){
            if(rot_pair_live()){
                live=GetTickCount64();
                if(od_receive(OD_RESUME,&other,sizeof other) && other==serial)break;
            }else if(GetTickCount64()-live>=2000)break;
            Sleep(2);
        }
        od_intro=3;
        od_last_life=od_steps=od_seen=od_gaps=od_wait_misses=0;
        od_sent=(OdHistory){0};od_remote=(OdSample){0};
        printf("Odyssey: intro rendezvous %u, %s after %llu ms\n",serial,other==serial?"ready":"timeout",
               (unsigned long long)(GetTickCount64()-started));
    }
    if(od_role()==1){
        if(od_step.serial==serial){
            od_pace_host(serial,od_step.tick);
            od_push_step(&od_stream,&od_step);
            od_publish(OD_STEPS,&od_stream,sizeof od_stream);
        }else{
            // Only the first pass waits for a slower peer to finish loading.
            uint64_t end=GetTickCount64()+3000;
            while(!rot_pair_live() && GetTickCount64()<end)Sleep(2);
        }
        ++od_steps;
        od_step=(OdStep){.serial=serial,.tick=od_steps};
        OdysseyPartner p;
        runtime_odyssey_local(&p);
        od_step.control[0]=od_pack_control(od_sample(serial,od_steps,p,od_forward[0],od_forward[1]));
        od_step.pads=1;
        return;
    }
    od_send_controls(serial);
    // A small bounded wait prevents the guest running one command twice
    // at packet boundaries. Stop blocking if the sender goes quiet.
    unsigned budget=!od_steps?3200:od_wait_misses>=2?0:od_intro==3?650:72;
    ++od_steps;
    uint64_t end=GetTickCount64()+budget;
    for(;;){
        OdStream packets;
        if(od_receive_phase(OD_STEPS,&packets,sizeof packets,od_intro==3?serial:0)){
            const OdStep *s=od_next_step(&packets,serial,od_seen);
            if(s){
                od_gaps+=s->tick-od_seen-1;
                od_seen=s->tick;
                OdProgress ack={serial,od_seen};
                od_publish(OD_PROGRESS,&ack,sizeof ack);
                od_step=*s;od_fresh=1;od_wait_misses=0;
                break;
            }
        }
        if(GetTickCount64()>=end || (od_intro==3 && !rot_pair_live())){
            od_wait_misses++;
            od_step=(OdStep){0};
            break;
        }
        Sleep(1);
    }
    if(od_partner.trace && (od_steps%120==1 || od_wait_misses==1))
        printf("Pair clock %u host %u gaps %u waits %u\n",od_steps,od_seen,od_gaps,od_wait_misses);
}

static OdysseyPartner od_guest_control(unsigned id){
    return od_fresh && id<2 && (od_step.pads&(1u<<id))?
           od_unpack_control(od_step.control[id]):
           (OdysseyPartner){.lx=128,.ly=128,.rx=128,.ry=128,.connected=1};
}

static uintptr_t od_primary_reader;
static OdysseyFighterInput od_primary;
static void odyssey_reset_seat(void) {
    od_partner.owner=od_partner.reader=0;
    od_partner.input=(OdysseyFighterInput){0};
    od_partner.samples=od_partner.ticks=0;
}

/* The human fighter reads the standard 32-byte command frame. Redirect only
 * its per-player copy, after the real input service has returned. */
static void __attribute__((ms_abi)) odyssey_read_pad(uint64_t a,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs) {
    (void)a; (void)b; (void)c; (void)base;
    if (od_primary_reader && regs[0]==od_primary_reader) {
        regs[7]=(uintptr_t)&od_primary;
        return;
    }
    if (!od_partner.reader) return;
    if (regs[0]==od_partner.reader) {
        regs[7]=(uintptr_t)&od_partner.input;
        ++od_partner.samples;
    } else if (od_partner.trace && regs[7]) {
        const OdysseyFighterInput *p=(const OdysseyFighterInput*)regs[7];
        static unsigned previous;
        if (p->held!=previous || (od_partner.ticks%60==1 && (p->sticks[0]||p->sticks[1]||p->sticks[2]||p->sticks[3]))) {
            printf("Partner test: primary %x %x %x, %d %d %d %d\n",p->pressed,p->released,p->held,
                   p->sticks[0],p->sticks[1],p->sticks[2],p->sticks[3]);
            previous=p->held;
        }
    }
}

static void __attribute__((ms_abi)) odyssey_unit_tick(uint64_t owner,uint64_t unused,
        uint64_t base,uint64_t other,uint64_t *regs) {
    (void)unused; (void)other; (void)regs;
    if(od_partner.trace && owner && rot_pair_live()){
        unsigned i=*(unsigned*)(owner+0x104),index=*(unsigned*)(owner+0xb0);
        static unsigned num[4];
        uintptr_t actor=index<12?*(uintptr_t*)(owner+0x50+8*index):0;
        if(i<4 && actor && ++num[i]%30==1){
            float *x=(float*)(actor+0x80);
            printf("Sync seat %u f%u state act %x pos %.0f %.0f %.0f\n",
                   i,num[i],*(unsigned*)(actor+0x5738),x[0],x[1],x[2]);
        }
    }
    od_cpu_id=owner?*(unsigned*)(owner+0x104):0;
    od_cpu_query=owner?*(uintptr_t*)(owner+0x608):0;
    if(owner && od_cpu_id<2 && rot_pair_sending()){
        unsigned idx=*(unsigned*)(owner+0xb0);
        uintptr_t pl=idx<12?*(uintptr_t*)(owner+0x50+8*idx):0;
        uintptr_t life=*(uintptr_t*)(owner+0x358);
        od_alive[od_cpu_id]=life && pl && *(float*)(life+0x18)>0;
        od_keys[od_cpu_id]=pl?*(unsigned*)(pl+0x48):UINT32_MAX;
        od_key_round[od_cpu_id]=rot_pair_sending();
    }
    if (!owner || *(unsigned*)(owner+0x100)!=0) return;
    unsigned id=*(unsigned*)(owner+0x104);
    unsigned serial=rot_pair_sending();
    if(od_round!=serial){
        od_stream=(OdStream){0};od_step=(OdStep){0};od_sent=(OdHistory){0};
        od_last_life=od_intro=0;
        od_seen=od_wait_misses=od_gaps=od_steps=od_fresh=0;
        od_round=serial;od_forward[0]=od_forward[1]=0;
        od_remote=(OdSample){0};od_primary=(OdysseyFighterInput){0};od_primary_reader=0;
        od_partner.input=(OdysseyFighterInput){0};
    }
    if(serial && !id)od_begin_step(serial);
    if (id>1 || (!id && od_role()!=2 && !serial)) return;
    uintptr_t ctrl=*(uintptr_t*)(owner+0xe8);
    if (!ctrl) return;
    int type=*(int*)(ctrl+0x20);
    OdysseyPartner p;
    int slot=runtime_odyssey_partner(&p);
    if(slot==1 && serial){
        if(od_role()==2 || od_intro==1 || od_intro==2)p=od_guest_control(id);
        else if(!id)p=od_unpack_control(od_step.control[0]);
        else if(id==1){
            p=od_read_controls(serial);
            od_step.control[1]=od_pack_control(od_sample(serial,od_step.tick,p,
                 od_remote.x/32766.f,od_remote.y/32766.f));
            od_step.pads|=2;
            od_step.consumed=od_remote.tick;
        }
    }
    if (!id) {
        od_primary_reader=0;
        if (slot==1 && type==1) {
            od_primary_reader=ctrl+0x30;
            odyssey_frame(&od_primary,p);
        } else od_primary=(OdysseyFighterInput){0};
        return;
    }
    OdysseySelect select=(OdysseySelect)(base+0x499a50);
    if (od_partner.owner && (od_partner.owner!=owner || type!=1 || od_partner.reader!=ctrl+0x30))
        odyssey_reset_seat();
    if (slot!=1) {
        if (od_partner.owner==owner && type==1) {
            odyssey_reset_seat();
            select(owner,2,-1);
            puts("Odyssey: ally returned to CPU");
        }
        return;
    }
    if (!od_partner.owner) {
        if (type!=2) return;
        // Both the CPU and human controllers already belong to this unit.
        // Port zero is the shared camera reference. Its input is overridden
        // at the fighter reader only, never in the UI or on the host pad.
        ctrl=select(owner,1,0);
        if (!ctrl || *(uintptr_t*)ctrl!=base+0x1f81e80 || *(uintptr_t*)(ctrl+0x18)!=owner) {
            select(owner,2,-1);
            return;
        }
        od_partner.owner=owner;
        od_partner.reader=ctrl+0x30;
        puts("Odyssey: player two controls ally 1");
    }
    odyssey_frame(&od_partner.input,p);
    ++od_partner.ticks;
    if (od_partner.trace && (od_partner.ticks%15==1 || od_partner.input.pressed)) {
        unsigned index=*(unsigned*)(owner+0xb0);
        uintptr_t actor=index<12?*(uintptr_t*)(owner+0x50+8*index):0;
        if (actor) {
            float *pos=(float*)(actor+0x80);
            printf("Partner test: tick %u reads %u pad %x stick %u %u act %x pos %.1f %.1f %.1f\n",
                od_partner.ticks,od_partner.samples,p.buttons,p.lx,p.ly,*(unsigned*)(actor+0x5738),pos[0],pos[1],pos[2]);
        }
    }
}

static void __attribute__((ms_abi)) odyssey_viewer(uint64_t a,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs) {
    (void)a;(void)b;(void)c;
    (void)base;
    // Local battle director only. Leave the global player and UI alone.
    if(rot_pair_focus() && (unsigned)regs[5]==0){
        regs[5]=1;
        if(od_partner.trace) puts("Partner test: guest director slot 1");
    }
}

static void odyssey_controls_install(uint64_t size) {
    const char *lab=getenv("BB_ODYSSEY_COOP_LAB"), *mode=getenv("BB_ODYSSEY");
    if (!lab || *lab!='1' || !mode || *mode!='1') return;
    if (!od_attach()) { puts("Odyssey: party link unavailable"); return; }
    od_partner.trace=getenv("BB_ODYSSEY_COOP_TRACE")!=NULL;
    if (size<0x22af8a8 ||
        memcmp(image+0x499a50,"\x55\x48\x89\xe5\x41\x57\x41\x56\x53\x50",10) ||
        memcmp(image+0x499c20,"\x55\x48\x89\xe5\x41\x57\x41\x56",8) ||
        memcmp(image+0x8ac6f5,"\x49\x89\xc6\x8b\x43\x10\x41\x8b\x0e",9) ||
        *(uintptr_t*)(image+0x1f81e80+0x48)!=(uintptr_t)(image+0x7f1220)) {
        puts("Odyssey: unsupported controller layout");
        return;
    }
    if (!callback_thunk(image+0x8ac6f5,6,(const void*)odyssey_read_pad)) return;
    if (!callback_thunk(image+0x499c20,8,(const void*)odyssey_unit_tick)) {
        memcpy(image+0x8ac6f5,"\x49\x89\xc6\x8b\x43\x10",6);
        return;
    }
    if (getenv("BB_ODYSSEY_GUEST") &&
        !memcmp(image+0x87e670,"\x55\x48\x89\xe5\x41\x57\x41\x56",8) &&
        callback_thunk(image+0x87e670,8,(const void*)odyssey_viewer))
        puts("Odyssey: guest viewer ready");
    if(od_role() && !memcmp(image+0x7f25a9,"\xe8\xc2\x00\x00\x00",5))
        callback_thunk_to(image+0x7f25a9,0,(const void*)od_view_basis,image+0x7f25ae);
    if(od_role() && !memcmp(image+0x4ff4d3,"\x48\x8b\x03\x48\x89\xdf",6))
        callback_thunk(image+0x4ff4d3,6,(const void*)od_cpu_commands);
    puts("Odyssey: partner input ready");
}
