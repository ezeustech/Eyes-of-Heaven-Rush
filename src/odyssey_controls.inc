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
_Static_assert(OD_AI+2*sizeof(OdDecisions)<=OD_FRAME,"party AI layout");
static void __attribute__((ms_abi)) od_cpu_commands(uint64_t a,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs) {
    (void)a;(void)b;(void)c;
    unsigned serial=rot_pair_sending(),id=od_cpu_id;
    uintptr_t q=od_cpu_query;
    od_cpu_id=0;
    if(id<2 || id>3 || !q || !serial || !rot_pair_live())return;
    static OdDecisions sent[2];
    static unsigned used[2],round[2],inactive[2];
    unsigned i=id-2,offset=OD_AI+i*sizeof(OdDecisions);
    unsigned *raw=(unsigned*)regs[0],target=0,tick=0;
    unsigned *lock=(unsigned*)(q+0xa0),*active=(unsigned*)(q+0xac);
    if(od_role()==1){
        OdDecision *s=sent[i].frame;
        tick=s->serial==serial?s->tick+1:1;
        // Start in separate lanes. Periodically trade pressure so that
        // a lone boss engages both players. Never redirect to a KO or
        // an invisible player, or force a lock during a native unlock.
        if(*active && (*lock==od_keys[0] || *lock==od_keys[1])){
            unsigned preferred=i^((tick/270)&1);
            if(od_available(base,q,serial,preferred))*lock=od_keys[preferred];
            else if(od_available(base,q,serial,preferred^1))*lock=od_keys[preferred^1];
            target=(*lock==od_keys[1])?2:1;
        }
        s[2]=s[1];s[1]=s[0];s[0]=od_capture(raw,serial,tick,target);
        od_publish(offset,&sent[i],sizeof sent[i]);
    }else{
        OdDecisions h;
        if(!od_receive(offset,&h,sizeof h))return;
        if(round[i]!=serial){round[i]=serial;used[i]=inactive[i]=0;}
        const OdDecision *d=h.frame;
        if(d->serial!=serial || d->tick<used[i])return;
        if(d->tick==used[i]){
            if(++inactive[i]>4)return;
        }else{
            inactive[i]=0;
            if(used[i] && d->tick-used[i]<=3){
                for(int j=2;j>0;j--)if(h.frame[j].serial==serial && h.frame[j].tick==used[i]+1){
                    d=&h.frame[j];break;
                }
            }
        }
        if(!od_replay(raw,d,serial))return;
        tick=used[i]=d->tick;target=d->target;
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
_Static_assert(sizeof(OdHistory)<=OD_AI-OD_INPUT,"party input layout");
static OdHistory od_sent;
static OdSample od_remote;
static float od_forward[2];
static unsigned od_round;
static uint64_t od_last_input;
unsigned od_input_tick(void){
    return od_role()==1?od_remote.tick:od_sent.frame[0].tick;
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
    }else if(od_remote.serial==od_round){
        float x=od_remote.x/32766.f,y=od_remote.y/32766.f;
        float len=sqrtf(v[0]*v[0]+v[1]*v[1]);
        if(x*x+y*y>.99f && x*x+y*y<1.01f && len>.01f && len<2){
            v[0]=x*len;v[1]=y*len;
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
    if(serial && od_receive(OD_INPUT,&h,sizeof h) && od_next_sample(&h,serial,&od_remote,&p)){
        uint64_t now=GetTickCount64();
        if(prev!=od_remote.tick)od_last_input=now;
        if(now-od_last_input>220)p=(OdysseyPartner){.lx=128,.ly=128,.rx=128,.ry=128,.connected=1};
    }
    return p;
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
        od_round=serial;od_forward[0]=od_forward[1]=0;
        od_remote=(OdSample){0};od_primary=(OdysseyFighterInput){0};od_primary_reader=0;
        od_partner.input=(OdysseyFighterInput){0};
    }
    if(serial && id==(unsigned)od_role()-1)od_send_controls(serial);
    if (id>1 || (!id && od_role()!=2)) return;
    uintptr_t ctrl=*(uintptr_t*)(owner+0xe8);
    if (!ctrl) return;
    int type=*(int*)(ctrl+0x20);
    OdysseyPartner p;
    int slot=runtime_odyssey_partner(&p);
    if(slot==1 && serial && id!=(unsigned)od_role()-1)p=od_read_controls(serial);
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
    if (od_role()==2) runtime_odyssey_local(&p);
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
