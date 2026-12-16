// Replay a rolling three-step window under one and two consecutive losses.
// This tests the receipt ledger, not the engine's local reactions.
#include "../src/odyssey_sync.h"
#include <assert.h>
#include <stdio.h>
static uint32_t state=0x479890d;
static uint32_t next(void) {
    state^=state<<13;state^=state>>17;state^=state<<5;return state;
}
int main(void) {
    unsigned calls=0, settled=0, unique=0,kos=0,loss=0,flushed=0,matched=0;
    OdStream st={0};
    for(unsigned serial=1;serial<=100;serial++){
        unsigned last=0;
        assert(!od_next_step(&st,serial,0));
        for(unsigned tick=1;tick<=10000;tick++){
            OdStep w={.tick=tick,.serial=serial};
            for(unsigned id=0;id<4;id++){
                unsigned n=next()%5==0 ? next()%7+1 : 0;
                w.combat.cooldown[id]=next()%7==0?OD_ACTIVE:next()%15001;
                unique+=n>0;
                for(unsigned i=0;i<n;i++){
                    unsigned ko=(i+1==n && next()%41==0);
                    float hp=ko?0:1+(next()%38000);
                    unsigned bars=1+next()%8,after=next()%2;
                    od_record_hit(&w.combat,id,hp,hp+500,bars,ko,after);
                    calls++;
                    kos+=ko;
                    assert(w.combat.contacts[id]==i+1 && w.combat.hp[id]==hp && w.combat.recovery[id]==hp+500);
                    assert(w.combat.status[id]==((bars<<4)|(after?OD_AFTER_LIFE:0)|ko));
                }
            }
            assert(od_step_valid(&w,serial));
            od_push_step(&st,&w);
            if(tick<10000 && tick-last<3 && next()%3==0){++loss;continue;}
            for(;;){
                const OdStep *s=od_next_step(&st,serial,last);
                if(!s)break;
                assert(s->tick==last+1 && s->serial==serial);
                OdLedger l={.serial=serial,.tick=++last};
                for(unsigned id=0;id<4;id++){
                    OdLedger stale=l;stale.serial--;
                    assert(!od_claim_hit(&stale,s,id,40000,1));
                    stale=l;stale.tick++;
                    assert(!od_claim_hit(&stale,s,id,40000,1));
                    int got=0;
                    for(unsigned j=0;j<2;j++){
                        for(unsigned i=next()%4;i;i--){
                            if(od_claim_hit(&l,s,id,40000,0)){
                                assert(j==!!(s->combat.status[id]&OD_AFTER_LIFE));
                                matched++;got++;
                            }
                        }
                        l.life|=1u<<id;
                    }
                    if(od_claim_hit(&l,s,id,40000,1)){flushed++;got++;}
                    assert(got==!!s->combat.contacts[id] && !od_claim_hit(&l,s,id,40000,1));
                    settled+=got;
                }
            }
            assert(last==tick && !od_next_step(&st,serial,last));
        }
    }
    assert(settled==unique && matched+flushed==unique);
    printf("100 rounds, 1000000 synthetic steps, %u skipped deliveries, %u calls, %u KO flags, %u unique results, %u inline, %u catch-up, %u settled\n",loss,calls,kos,unique,matched,flushed,settled);
}
