#pragma once
#include "rotation_save.hpp"
#include "odyssey_link.h"
namespace Rotation {
// This is a battle descriptor, never a remote save or a native pointer.
struct PairChoice {
    uint32_t serial;
    uint8_t fighter,look;
    bool valid(unsigned round)const{
        return serial && serial==round && fighter<Count && look<Palettes*looks(fighter);
    }
};
static_assert(sizeof(PairChoice)<=OD_PLAN-OD_CHOICE);
// Host -> guest at OD_RESULT. OD_CHOICE occupies the same offset in the
// opposite direction. The previous round's result remains readable through
// stage selection until the next grade is published.
struct PairResult {
    uint32_t serial=0,points=0,advance=0,reinforce=0;
    bool valid(unsigned round)const{
        return serial && serial==round && points<=1000000 && advance<=1 && reinforce<=1;
    }
};
static_assert(sizeof(PairResult)<=OD_PLAN-OD_RESULT);
struct GradeSync {
    PairResult result{};
    unsigned ticks=0, together=0;
    bool host(unsigned round,int points,bool peer,bool advanced){
        if(!round || points>1000000)return false;
        if(result.serial!=round){
            if(points<0 && !advanced)return false;
            *this={};
            result.serial=round;
        }
        if(points>=0)result.points=unsigned(points);
        ++ticks;
        if(peer)++together;
        // Give both players time to read the grade. Keep a solo fallback
        // if the other player left or never reached a score screen.
        if(advanced || together>=75 || ticks>=360)result.advance=1;
        return true;
    }
    bool guest(unsigned round,const PairResult& packet){
        if(!packet.valid(round))return false;
        if(result.serial==round && result.advance && !packet.advance)return false;
        result=packet;
        return true;
    }
    bool pulse(unsigned age)const{return result.advance && age%22<4;}
};
struct PairRound {
    uint64_t seed,rng,floor,score;
    uint32_t serial;
    float carry;
    uint8_t hero,level,route,encounter,stage,wave,side,breach,stone,tea;
    uint8_t partner,costume;
    uint8_t looksByFighter[Count];
    uint16_t ranks[Effects];

    static PairRound from(const Run& r,uint32_t number){
        PairRound p{};
        p.seed=r.seed;p.rng=r.rng;p.floor=r.floor;p.score=r.score;
        p.serial=number;p.carry=r.carry;
        p.hero=r.hero;p.level=r.level;p.route=r.route;p.encounter=r.encounter;
        p.stage=r.stage;p.wave=r.wave;p.side=r.side;p.breach=r.breach;
        p.partner=r.lineup().ids[1];
        p.costume=guestHero>=0?guestLook:p.partner<Count?r.outfits[p.partner]:0;
        p.stone=r.usedStone;p.tea=r.usedTea;
        for(int i=0;i<Count;i++)p.looksByFighter[i]=r.outfits[i];
        for(int i=0;i<Effects;i++)p.ranks[i]=std::min(65535,r.ranks[i]);
        return p;
    }
    bool unpack(Run& dest)const{
        Run r;
        r.phase=Brief;r.seed=seed;r.rng=rng;r.floor=floor;r.score=score;
        r.hero=hero;r.level=level;r.route=route;r.encounter=encounter;r.carry=carry;
        r.stage=stage;r.wave=wave;r.side=side;r.breach=breach;
        if(!serial || !std::isfinite(carry) || !Profile::valid(r) || stone>1 || tea>1)return false;
        r.usedStone=stone;r.usedTea=tea;
        if(std::find(r.enemies().begin(),r.enemies().end(),hero)!=r.enemies().end())return false;
        for(int i=0;i<Count;i++){
            if(looksByFighter[i]>=Palettes*looks(i))return false;
            r.outfits[i]=looksByFighter[i];
        }
        for(int i=0;i<Effects;i++){
            if(ranks[i]>r.limit(Effect(i)))return false;
            r.ranks[i]=ranks[i];
        }
        if(!duo || !PairChoice{serial,partner,costume}.valid(serial))return false;
        guestHero=partner;guestLook=costume;
        dest=r;
        return true;
    }
};
static_assert(sizeof(PairRound)<=OD_ACK-OD_PLAN && Count<256 && N<256 && M<256);
}
