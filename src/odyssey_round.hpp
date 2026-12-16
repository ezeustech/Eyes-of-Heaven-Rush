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
struct PairActor {
    uint32_t serial;
    float hp,x,y,z;
    uint32_t tick;
    float vx,vy;
    uint32_t action,input;
    bool valid(unsigned round,float maximum)const{
        return serial==round && round && tick && hp>=0 && hp<=maximum &&
               std::abs(x)<50000 && std::abs(y)<50000 && std::abs(z)<50000 &&
               std::abs(vx)<=100 && std::abs(vy)<=100;
    }
};
static_assert(OD_ACTORS+sizeof(PairActor)*4<=OD_INPUT);
struct PairTrack {
    PairActor last{};
    unsigned stalled=0;
    // Extrapolate only short, grounded movement. Do not predict hits,
    // jumps, teleports or a position through a round boundary.
    bool follow(PairActor s,unsigned round,float maximum,float *pos,unsigned localTick){
        if(!s.valid(round,maximum))return false;
        bool same=last.serial==round;
        if(same && s.tick<last.tick)return false;
        bool repeated=same && s.tick==last.tick;
        stalled=repeated?stalled+1:0;
        if(stalled>6)return false;
        last=s;
        if(repeated || s.tick<=10 || !s.hp)return true;
        bool moving=s.action==2 || s.action==3;
        unsigned lead=localTick && s.input && localTick>=s.input?
                      std::min(5u,localTick-s.input):0;
        float dx=s.x-pos[0],dy=s.y-pos[1],dz=s.z-pos[2];
        if(moving && lead && std::abs(dz)<36){
            dx+=lead*s.vx;dy+=lead*s.vy;
        }
        if(std::abs(dz)<6)dz=0;
        float dist=std::sqrt(dx*dx+dy*dy+dz*dz);
        float dead=localTick?12.f:3.f;
        if(dist>dead && dist<100000){
            // Ease small steering errors, catch up quickly after knockback.
            float gain=dist>180?.75f:localTick?.24f:.68f;
            float step=std::min(gain,180.f/dist);
            pos[0]+=dx*step;pos[1]+=dy*step;pos[2]+=dz*step;
        }
        return true;
    }
};
}
