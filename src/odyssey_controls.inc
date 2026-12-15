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
    if (!owner || *(unsigned*)(owner+0x100)!=0) return;
    unsigned id=*(unsigned*)(owner+0x104);
    if (id>1 || (!id && od_role()!=2)) return;
    uintptr_t ctrl=*(uintptr_t*)(owner+0xe8);
    if (!ctrl) return;
    int type=*(int*)(ctrl+0x20);
    OdysseyPartner p;
    int slot=runtime_odyssey_partner(&p);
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
    puts("Odyssey: partner input ready");
}
