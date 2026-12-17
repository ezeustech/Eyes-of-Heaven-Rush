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
static unsigned od_keys[4],od_alive[4],od_key_round[4];
static int od_visible(unsigned slot);
static int od_available(uintptr_t base,uintptr_t query,unsigned serial,unsigned slot){
    typedef int (__attribute__((sysv_abi)) *Check)(uintptr_t,unsigned);
    return slot<4 && od_key_round[slot]==serial && od_alive[slot] && od_visible(slot) &&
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
    int applied=od_follow_pose(&od_step,serial,id,maximum,hp,pos);
    if(od_partner.trace && (od_step.poses&(1u<<id))){
        const OdPose *s=&od_step.actor[id];
        if(!applied || *hp!=s->hp || (od_step.tick>10 &&
            (pos[0]!=s->x || pos[1]!=s->y || pos[2]!=s->z)))
            printf("Pair residual %u %u applied %d life %.2f/%.2f\n",od_step.tick,id,applied,*hp,s->hp);
    }
    return applied;
}

/* CUSA04909 1.00. The three fighter damage paths tail-call the same life
 * method. Let the host resolve shields, nonlethal hits, recovery and KO
 * first. The guest must not turn a speculative contact into a local KO.
 * The wire carries only numbers, never an owner, pointer or function ID. */
static OdLedger od_ledger;
typedef unsigned (__attribute__((sysv_abi)) *OdDamageFn)(uintptr_t,float,float,unsigned,unsigned);
static unsigned od_life_slot(uintptr_t base,uintptr_t life){
    if(!life || *(uintptr_t*)life!=base+0x1f5ca00)return 4;
    uintptr_t owner=*(uintptr_t*)(life+0x78);
    // +0x100 is the team, not a disabled flag. Both sides share the
    // life method. Validate membership by the owner's active life pointer.
    if(!owner || *(uintptr_t*)(owner+0x358)!=life)return 4;
    return *(unsigned*)(owner+0x104);
}
static uint32_t *od_bar_flags(uintptr_t life){
    if(*(unsigned*)(life+0x80))return NULL;
    uintptr_t start=*(uintptr_t*)(life+0xb8),end=*(uintptr_t*)(life+0xc0);
    if(!start || start%4 || end<=start || end-start!=3*sizeof(uint32_t))return NULL;
    return (uint32_t*)start;
}
static int od_authority(void){
    return od_role() && od_intro==3 && od_round && rot_pair_sending()==od_round;
}
// Party simulation only. Preserve native RNG consumption for menus,
// non-battle threads and all callers outside the gameplay image.
static _Thread_local OdRoll od_rolls[256];
static _Thread_local unsigned od_roll_count,od_roll_salt;
static unsigned od_erase_done;
static int od_erase_installed;
static void __attribute__((ms_abi)) od_random(uint64_t a,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)a;(void)b;(void)c;
    typedef uint64_t (__attribute__((sysv_abi)) *Random)(void);
    regs[7]=((Random)(base+0xaf1960))();
    uintptr_t site=regs[25]-base;
    if(!od_roll_salt || site>=0x9d0000 || !od_authority())return;
    regs[7]=od_roll(od_rolls,od_roll_salt,(uint32_t)site,(uint32_t)regs[7]);
    ++od_roll_count;
}
static void od_start_events(void){
    od_roll_count=od_erase_done=0;
    od_roll_salt=od_intro==3 ? od_step.events.salt:0;
    if(od_roll_salt)memset(od_rolls,0,sizeof od_rolls);
}
typedef uintptr_t (__attribute__((sysv_abi)) *OdEraseFn)(uintptr_t,unsigned);
static unsigned od_diavolo(uintptr_t base,uintptr_t pl){
    if(!pl || *(uintptr_t*)pl!=base+0x1f11480)return 4;
    uintptr_t owner=*(uintptr_t*)(pl+0x6140);
    if(!owner)return 4;
    unsigned idx=*(unsigned*)(owner+0xb0);
    if(idx>=12 || *(uintptr_t*)(owner+0x50+8*idx)!=pl)return 4;
    return *(unsigned*)(owner+0x104);
}
static uintptr_t od_erase_call(uintptr_t base,uintptr_t pl,unsigned kind,int late){
    OdEraseFn original=(OdEraseFn)(base+0x453de0);
    unsigned id=od_authority() && od_step.serial==od_round ? od_diavolo(base,pl):4;
    if(id>=4)return late?0:original(pl,kind);
    if(od_role()==2){
        if(!od_fresh || !kind || od_step.events.erase[id]!=kind || (od_erase_done&(1u<<id))){
            if(od_partner.trace)printf("Pair erase suppressed %u %u %u\n",od_step.tick,id,kind);
            return 0;
        }
        od_erase_done|=1u<<id;
    }
    uintptr_t result=original(pl,kind);
    if(od_role()==1)od_step.events.erase[id]=(uint8_t)kind;
    if(od_partner.trace)printf("Pair erase %u %u %u %s\n",od_step.tick,id,kind,late?"late":"native");
    return result;
}
static void __attribute__((ms_abi)) od_erase_primary(uint64_t pl,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)b;(void)c;
    regs[7]=od_erase_call(base,pl,1,0);
}
static void __attribute__((ms_abi)) od_erase_secondary(uint64_t pl,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)b;(void)c;
    regs[7]=od_erase_call(base,pl,2,0);
}
static void od_close_events(void){
    if(od_roll_salt && od_partner.trace && od_roll_count)
        printf("Pair rolls %u %u\n",od_step.tick,od_roll_count);
    od_roll_salt=0;
    if(!od_erase_installed || od_role()!=2 || !od_fresh || !od_authority() ||
       od_step.serial!=od_round)return;
    for(unsigned id=0;id<4;id++){
        unsigned kind=od_step.events.erase[id];
        if(!kind || kind>2 || (od_erase_done&(1u<<id)))continue;
        // Only replay the normal, locally supported Style Action. Scripted
        // variants must originate in the matching local animation callback.
        typedef uintptr_t (__attribute__((sysv_abi)) *Fighter)(unsigned);
        uintptr_t pl=((Fighter)(image+0x8a6470))(id);
        if(kind==1 && od_diavolo((uintptr_t)image,pl)==id && !*(int*)(pl+0x6414)){
            uintptr_t owner=*(uintptr_t*)(pl+0x6140),life=*(uintptr_t*)(owner+0x358);
            if(od_life_slot((uintptr_t)image,life)==id && *(float*)(life+0x18)>0 &&
               !od_step.combat.cooldown[id]){
                od_erase_call((uintptr_t)image,pl,kind,1);
                continue;
            }
        }
        if(od_partner.trace)printf("Pair erase missing %u %u %u\n",od_step.tick,id,kind);
    }
}
static void od_erase_install(void){
    if(!od_role() || image[0x51a2dc]!=0xc3 ||
       memcmp(image+0x453dd0,"\xbe\x01\x00\x00\x00\xe9\x06\x00\x00\x00",10) ||
       memcmp(image+0x453de0,"\x55\x48\x89\xe5\x41\x57\x41\x56",8) ||
       memcmp(image+0x1a27ed,"\xe8\xee\x15\x2b\x00",5))return;
    if(!callback_thunk_to(image+0x453dd0,0,(const void*)od_erase_primary,image+0x51a2dc))return;
    if(!callback_thunk_to(image+0x1a27ed,0,(const void*)od_erase_secondary,image+0x1a27f2)){
        memcpy(image+0x453dd0,"\xbe\x01\x00\x00\x00",5);
        return;
    }
    od_erase_installed=1;
    puts("Odyssey: host time erasure ready");
}
static int od_host_lock(unsigned id,int local){
    if(id>=4 || !od_authority() || od_role()!=2 || !od_fresh ||
       od_step.serial!=od_round)return local;
    int locked=od_step.combat.cooldown[id]!=0;
    if(od_partner.trace && locked!=!!local)
        printf("Authority lock %u %u %u %d/%d\n",od_round,od_step.tick,id,!!local,locked);
    return locked;
}
static void od_store_life(uintptr_t life,unsigned id,const char *source){
    const OdCombat *c=&od_step.combat;
    float *hp=(float*)(life+0x18),*recovery=(float*)(life+0x8c);
    *hp=c->hp[id];*recovery=c->recovery[id];
    uint32_t *bars=od_bar_flags(life);
    unsigned pack=c->status[id]>>4;
    if(pack && od_bars(bars)){
        for(unsigned i=0;i<3;i++)bars[i]=((pack-1)>>i)&1;
    }
    if(od_partner.trace)
        printf("Authority applied %u %u %u %u %.3f %.3f %s %u %u\n",od_step.serial,od_step.tick,id,
               c->contacts[id],*hp,*recovery,source,od_bars(bars),!!(c->status[id]&OD_KO));
}
// No local contact was reported. Complete the authoritative transaction
// before the next life callback or the next controller pass, whichever
// comes first. Never repeat it after a retransmission.
static int od_before_life(unsigned id,uintptr_t life){
    if(!od_fresh || !od_authority() || id>=4 || od_role()!=2 ||
       od_life_slot((uintptr_t)image,life)!=id)return 1;
    // The guest may still receive life callbacks while the host pauses
    // its fighter loop. Keep native processing but don't advance Odyssey's
    // per-fighter clock or mark a damage phase that the host never entered.
    if(!od_life_due(&od_step,od_round,id)){
        if(od_partner.trace)printf("Pair hold %u %u\n",od_step.tick,id);
        return 0;
    }
    if(od_claim_hit(&od_ledger,&od_step,id,*(float*)(life+0x1c),0))
        od_store_life(life,id,"early");
    od_ledger.life|=1u<<id;
    return 1;
}
static void od_close_step(void){
    if(!od_fresh || !od_authority() || od_role()!=2 || od_step.serial!=od_round)return;
    typedef uintptr_t (__attribute__((sysv_abi)) *Fighter)(unsigned);
    for(unsigned id=0;id<4;id++){
        if(!od_step.combat.contacts[id] || (od_ledger.applied&(1u<<id)))continue;
        uintptr_t pl=((Fighter)(image+0x8a6470))(id);
        uintptr_t owner=pl?*(uintptr_t*)(pl+0x6140):0;
        uintptr_t life=owner?*(uintptr_t*)(owner+0x358):0;
        if(od_life_slot((uintptr_t)image,life)==id &&
           od_claim_hit(&od_ledger,&od_step,id,*(float*)(life+0x1c),1))
            od_store_life(life,id,"late");
        else if(od_partner.trace)printf("Authority missing %u %u %u\n",od_round,od_step.tick,id);
    }
}
static void __attribute__((ms_abi)) od_damage(uint64_t life,uint64_t nonlethal,
        uint64_t base,uint64_t unused,uint64_t *regs){
    (void)unused;
    OdDamageFn damage=(OdDamageFn)(base+0x51a160);
    float amount=*runtime_callback_xmm(regs,0),ratio=*runtime_callback_xmm(regs,1);
    unsigned force=(unsigned)regs[5];
    unsigned id=od_authority()?od_life_slot(base,life):4;
    if(id>=4){
        unsigned ko=damage(life,amount,ratio,(unsigned)nonlethal,force);
        regs[7]=ko;
        if(ko && !od_role() && *(float*)(life+0x18)==0.f){
            unsigned local=od_life_slot(base,life);
            if(local<4)rot_knockout(local);
        }
        return;
    }
    OdCombat *c=&od_step.combat;
    float maximum=*(float*)(life+0x1c);
    if(od_role()==1){
        unsigned ko=damage(life,amount,ratio,(unsigned)nonlethal,force);
        regs[7]=ko;
        if(ko && *(float*)(life+0x18)==0.f)rot_knockout(id);
        if(od_step.serial!=od_round || !od_step.tick)return;
        float hp=*(float*)(life+0x18),recovery=*(float*)(life+0x8c);
        if(!(hp>=0 && hp<=maximum))return;
        if(!(recovery>=0 && recovery<=maximum))recovery=hp;
        od_record_hit(c,id,hp,recovery,od_bars(od_bar_flags(life)),ko,od_step.poses&(1u<<id));
        if(od_partner.trace)
            printf("Authority host %u %u %u %u %.3f %.3f %u %u\n",od_round,od_step.tick,id,
                   c->contacts[id],hp,recovery,c->status[id]>>4,!!(c->status[id]&OD_KO));
        return;
    }
    regs[7]=0;
    int path=od_fresh?od_contact(&od_ledger,&od_step,id,maximum):OD_IGNORE;
    if(path==OD_IGNORE){
        if(od_partner.trace)printf("Authority suppressed %u %u %u\n",od_round,od_step.tick,id);
        return;
    }
    // Keep the local engine's linked meters on a matching native contact.
    // Use only the guest's own call arguments, never invoke a remote payload.
    if(path==OD_PARTIAL){
        // An earlier local hit cannot decide a KO before the final result.
        damage(life,amount,ratio,1,0);
        if(od_partner.trace)printf("Authority intermediate %u %u %u %u %.3f %.3f %u\n",
            od_round,od_step.tick,id,od_ledger.seen[id],*(float*)(life+0x18),
            *(float*)(life+0x8c),od_bars(od_bar_flags(life)));
        return;
    }
    unsigned native_ko=damage(life,amount,ratio,(unsigned)nonlethal,force);
    if(od_partner.trace){
        float hp=*(float*)(life+0x18),recovery=*(float*)(life+0x8c);
        if(!(recovery>=0 && recovery<=maximum))recovery=hp;
        if(hp!=c->hp[id] || recovery!=c->recovery[id] ||
           !!(native_ko && !hp)!=!!(c->status[id]&OD_KO) || od_bars(od_bar_flags(life))!=(c->status[id]>>4))
            printf("Authority correction %u %u %u %.3f/%.3f %.3f/%.3f\n",od_round,
                   od_step.tick,id,hp,c->hp[id],recovery,c->recovery[id]);
    }
    od_store_life(life,id,"contact");
    regs[7]=!!(c->status[id]&OD_KO);
}
static int od_damage_install(void){
    static const unsigned branches[]={0x20b418,0x3adc98,0x49a7a7};
    if(image[0x51a2dc]!=0xc3 || memcmp(image+0x51a160,"\x55\x48\x89\xe5\x41\x57",6))return 0;
    for(int i=0;i<3;i++){
        int32_t rel;
        memcpy(&rel,image+branches[i]+1,4);
        if(image[branches[i]]!=0xe9 || (int64_t)branches[i]+5+rel!=0x51a160)return 0;
    }
    for(int i=0;i<3;i++){
        if(callback_thunk_to(image+branches[i],0,(const void*)od_damage,image+0x51a2dc))continue;
        for(int k=0;k<i;k++){
            int32_t rel=(int32_t)(0x51a160-branches[k]-5);
            memcpy(image+branches[k]+1,&rel,4);
        }
        return 0;
    }
    return 1;
}

static void od_recovery_tick(unsigned id,uintptr_t life){
    if(id>=4 || !od_round || od_step.serial!=od_round || !(od_step.poses&(1u<<id)))return;
    float *target=(float*)(life+0x8c);
    const float maximum=*(float*)(life+0x1c);
    if(od_role()==1){
        if(*target>=0 && *target<=maximum)od_step.actor[id].recovery=*target;
    }else if(od_fresh)od_follow_recovery(&od_step,od_round,id,maximum,target);
    uint32_t *flags=od_bar_flags(life);
    if(!flags)return;
    if(od_role()==1)od_step.bars[id]=od_bars(flags);
    else if(od_fresh && od_follow_bars(&od_step,od_round,id,maximum,flags) && od_partner.trace)
        printf("Pair bars %u %u synced %u\n",od_step.tick,id,od_step.bars[id]);
}

// Resolve only known, live local fighters. Never put game pointers or native
// object IDs on the link. AI decisions can update these locks later in the pass.
static void od_match_target(uintptr_t base,unsigned serial,unsigned id,uintptr_t q){
    if(!q || id>=4 || !serial || od_step.serial!=serial || od_intro!=3)return;
    unsigned *key=(unsigned*)(q+0xa0),*active=(unsigned*)(q+0xac);
    unsigned first=id<2?2:0;
    unsigned found=0;
    for(unsigned i=first;i<first+2;++i)
        if(od_key_round[i]==serial && od_keys[i]!=UINT32_MAX && od_keys[i]==*key)found=2+i-first;
    if(od_role()==1){
        od_set_focus(&od_step,id,*active?found:1);
        return;
    }
    if(!od_fresh)return;
    unsigned want=od_focus(&od_step,id);
    if(want==1){
        if(found)*active=0;
        return;
    }
    if(want<2 || want>3 || (*active && !found) || (want==found && *active))return;
    unsigned dest=first+want-2;
    if(od_available(base,q,serial,dest)){
        *key=od_keys[dest];*active=1;
    }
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
// The controller has separate view queries for locomotion and directional
// actions. Resolve both from one movement basis per player per host tick.
// These callbacks never write to the actual viewer or camera.
static unsigned od_basis_set;
static void od_basis(uint64_t ctrl,uint64_t out,uint64_t addr,uint64_t *regs){
    typedef int (__attribute__((sysv_abi)) *Basis)(uintptr_t,uintptr_t);
    regs[7]=(unsigned)((Basis)addr)(ctrl,out);
    if(!od_round || !rot_pair_sending() || !ctrl || !out)return;
    uintptr_t owner=*(uintptr_t*)(ctrl+0x18);
    if(!owner || *(unsigned*)(owner+0x100))return;
    unsigned id=*(unsigned*)(owner+0x104);
    if(id>1)return;
    float *v=(float*)out;
    if(regs[7] && id==(unsigned)od_role()-1){
        od_forward[0]=v[0];od_forward[1]=v[1];
    }
    if(od_step.serial!=od_round || !(od_step.pads&(1u<<id)))return;
    OdControl *pad=&od_step.control[id];
    if(regs[7] && od_role()==1 && !(od_basis_set&(1u<<id)) && (id==0 || (!pad->x && !pad->y))){
        OdSample s=od_sample(od_round,od_step.tick,(OdysseyPartner){0},v[0],v[1]);
        pad->x=s.x;pad->y=s.y;
    }
    if(od_project(pad,v)){
        od_basis_set|=1u<<id;
        regs[7]=1;
    }
}
static void __attribute__((ms_abi)) od_view_basis(uint64_t ctrl,uint64_t out,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)c;
    od_basis(ctrl,out,base+0x7f2670,regs);
}
static void __attribute__((ms_abi)) od_action_basis(uint64_t ctrl,uint64_t out,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)c;
    od_basis(ctrl,out,base+0x7f3ec0,regs);
}
// Read the native fighter's final signed angle after its own controller
// update. Remain on the original path outside an active shared frame.
static void __attribute__((ms_abi)) od_controller_angle(uint64_t ctrl,uint64_t b,
        uint64_t base,uint64_t c,uint64_t *regs){
    (void)b;(void)c;
    typedef int (__attribute__((sysv_abi)) *Angle)(uintptr_t);
    int local=((Angle)(base+0x7f15d0))(ctrl);
    regs[7]=(uint32_t)local;
    if(!od_round || od_intro!=3 || od_step.serial!=od_round ||
       rot_pair_sending()!=od_round)return;
    uintptr_t owner=*(uintptr_t*)(ctrl+0x18);
    if(!owner || *(unsigned*)(owner+0x100))return;
    unsigned id=*(unsigned*)(owner+0x104);
    if(id>=2)return;
    if(od_role()==1)od_store_angle(&od_step,id,local);
    else if(od_fresh){
        int resolved=od_angle(&od_step,od_round,id,local);
        if(od_partner.trace && local!=resolved)
            printf("Pair heading %u %u %d/%d\n",od_step.tick,id,local,resolved);
        regs[7]=(uint32_t)resolved;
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
    od_close_step();
    od_close_events();
    od_ledger=(OdLedger){0};
    od_basis_set=0;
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
        if(od_intro==3){
            static unsigned seed;
            if(od_steps==1)seed=od_mix((unsigned)GetTickCount64()^serial);
            od_step.events.salt=od_mix(seed+od_steps)|1u;
        }
        od_start_events();
        if(od_intro==3)for(unsigned i=0;i<4;i++)
            od_step.combat.cooldown[i]=od_cooldown(od_clock_ms(od_steps,rush_stop_hz),
                                                   rush_locks[i].until_ms,rush_locks[i].active);
        OdysseyPartner p;
        runtime_odyssey_local(&p);
        od_step.control[0]=od_pack_control(od_sample(serial,od_steps,p,od_forward[0],od_forward[1]));
        od_step.pads=1;
        return;
    }
    od_send_controls(serial);
    // Give an established battle a chance to resume through a short stall.
    // A cleared round ends the wait immediately. Avoid repeating long
    // waits if the host has stopped sending steps at the score screen.
    unsigned budget=!od_steps?3200:od_wait_misses>=2?0:od_intro==3?3400:72;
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
                od_start_events();
                od_ledger=(OdLedger){.serial=serial,.tick=s->tick};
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

static void od_prepare_reader(unsigned id,OdysseyFighterInput *f){
    if(!od_authority() || od_step.serial!=od_round)return;
    // The life callback precedes this fighter's reader on a live step.
    // Freeze locomotion on both PCs for the exact same skipped callbacks.
    if(!od_life_due(&od_step,od_round,id))odyssey_hold_movement(f);
    if(!od_partner.trace)return;
    printf("Pair input %u %u %x %x %x %d %d %d %d %d %d %d %d\n",
           od_step.tick,id,f->held,f->pressed,f->released,
           f->sticks[0],f->sticks[1],f->sticks[2],f->sticks[3],
           f->sticks[4],f->sticks[5],f->sticks[6],f->sticks[7]);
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
        od_prepare_reader(0,&od_primary);
        regs[7]=(uintptr_t)&od_primary;
        return;
    }
    if (!od_partner.reader) return;
    if (regs[0]==od_partner.reader) {
        od_prepare_reader(1,&od_partner.input);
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
    if(owner && od_cpu_id<4 && rot_pair_sending()){
        unsigned idx=*(unsigned*)(owner+0xb0);
        uintptr_t pl=idx<12?*(uintptr_t*)(owner+0x50+8*idx):0;
        uintptr_t life=*(uintptr_t*)(owner+0x358);
        od_alive[od_cpu_id]=life && pl && *(float*)(life+0x18)>0;
        od_keys[od_cpu_id]=pl?*(unsigned*)(pl+0x48):UINT32_MAX;
        od_key_round[od_cpu_id]=rot_pair_sending();
    }
    if(!owner)return;
    if(*(unsigned*)(owner+0x100)!=0){
        od_match_target(base,rot_pair_sending(),od_cpu_id,od_cpu_query);
        return; // never change the enemy's controller type
    }
    unsigned id=*(unsigned*)(owner+0x104);
    unsigned serial=rot_pair_sending();
    if(od_round!=serial){
        od_stream=(OdStream){0};od_step=(OdStep){0};od_sent=(OdHistory){0};
        od_last_life=od_intro=0;
        od_roll_salt=0;
        od_seen=od_wait_misses=od_gaps=od_steps=od_fresh=0;
        od_round=serial;od_forward[0]=od_forward[1]=0;
        od_remote=(OdSample){0};od_primary=(OdysseyFighterInput){0};od_primary_reader=0;
        od_partner.input=(OdysseyFighterInput){0};
    }
    if(serial && !id)od_begin_step(serial);
    od_match_target(base,serial,id,od_cpu_query);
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
    if (!mode || *mode!='1') return;
    if (!lab || *lab!='1'){
        if(size>=0x22af8a8 && od_damage_install())puts("Odyssey: solo KO tracking ready");
        else puts("Odyssey: using life ticks for KOs");
        return;
    }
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
    if(od_role() && !od_damage_install()){
        puts("Odyssey: unsupported life layout, party disabled");
        return;
    }
    if(od_role())puts("Odyssey: host damage authority installed");
    if(od_role() && !memcmp(image+0xa6f180,"\xe9\xdb\x27\x08\x00",5) &&
       !memcmp(image+0xaf1960,"\x55\x48\x89\xe5\xe8\x17\xfe\xff\xff\x48\xd1\xe8\x5d\xc3",14) &&
       callback_thunk_to(image+0xa6f180,0,(const void*)od_random,image+0xaf196d))
        puts("Odyssey: shared battle rolls ready");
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
    if(od_role()){
        unsigned char *heading=image+0x7f127b;
        if(!memcmp(heading,"\xe8\x50\x03\x00\x00",5) &&
           callback_thunk_to(heading,0,(const void*)od_controller_angle,heading+5))
            puts("Odyssey: shared controller angle ready");
        static const unsigned calls[]={0x7f1634,0x7f3fdb,0x7f406b,0x7f410b,0x7f41ab};
        unsigned installed=0;
        for(unsigned i=0;i<sizeof calls/sizeof *calls;++i){
            unsigned char *site=image+calls[i];
            int32_t rel;
            memcpy(&rel,site+1,sizeof rel);
            if(*site==0xe8 && (int64_t)calls[i]+5+rel==0x7f3ec0 &&
               callback_thunk_to(site,0,(const void*)od_action_basis,site+5))++installed;
        }
        if(od_partner.trace)printf("Pair direction queries %u/5\n",installed);
    }
    if(od_role() && !memcmp(image+0x4ff4d3,"\x48\x8b\x03\x48\x89\xdf",6))
        callback_thunk(image+0x4ff4d3,6,(const void*)od_cpu_commands);
    puts("Odyssey: partner input ready");
}
