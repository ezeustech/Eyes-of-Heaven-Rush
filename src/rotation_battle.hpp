#pragma once
#include "rotation.hpp"
namespace Rotation {
struct BattleState {
    struct Life {float max=0,hp=0,dot=0,x=0,y=0; bool moved=false,carried=false; int ticks=0;};
    Life life[4]{};
    int mask=0,hits=0,taken=0;
    Run::Lineup team{};
    float leech=0;
    // Retired actors can disappear before their last life tick. The results
    // scene can also initialize the winners again before Odyssey sees it.
    int retired=0;
    void knockout(unsigned id){
        if(id<4 && (mask&(1<<id)))retired|=1<<id;
    }
    int stalledSince=0;
    bool stalledWin(int frame,int resultState){
        if(resultState>=0 || result()!=1){stalledSince=0;return false;}
        if(!stalledSince)stalledSince=frame;
        return frame-stalledSince>=450;
    }
    float init(Run& run,unsigned id,float vanilla) {
        if(id>=4 || (run.phase!=Armed && run.phase!=Battle))return vanilla;
        if(run.phase==Armed){*this={}; team=run.lineup(); run.phase=Battle;}
        float k=id==0?1+.16f*run.ranks[Heart] : int(id)<team.friends?.85f:run.foeHP();
        if(int(id)>=team.size())return vanilla;
        if(result()!=0)return vanilla*k;
        Life& l=life[id]; l={}; l.hp=l.max=vanilla*k;
        mask|=1<<id;
        return l.hp;
    }
    // Only amplify short on-foot steps. Exclude knockback, vertical movement and warps.
    void movement(Run& r,unsigned action,float* xy){
        Life& p=life[0];
        if(r.phase!=Battle || !r.ranks[Rush] || !xy)return;
        float dx=xy[0]-p.x,dy=xy[1]-p.y,d2=dx*dx+dy*dy;
        if(p.moved && (action==2 || action==3) && d2>.05f && d2<900.f){
            xy[0]+=.07f*r.ranks[Rush]*dx; xy[1]+=.07f*r.ranks[Rush]*dy;
        }
        p.x=xy[0];p.y=xy[1];p.moved=true;
    }
    float tick(Run& r,unsigned id,float hp,unsigned hz){
        if(id>=4 || r.phase!=Battle || !(mask&(1<<id)) || !hz || !std::isfinite(hp))return hp;
        auto& l=life[id];auto& me=life[0];int* rank=r.ranks;
        const float original=hp;
        const bool living=original>0;
        const float delta=l.hp-hp;
        ++l.ticks;
        if(hp>0 && delta>.01f){
            if(id==0){
                ++taken;
                float reduction=(r.usedTea?.75f:1.f)*std::pow(.90f,float(rank[Guard]));
                if(rank[Dodge] && taken%std::max(3,12/rank[Dodge])==0)reduction=0;
                // 2x base HP. Leave more room for counterplay against a crowd.
                hp=l.hp-delta*r.threat()*(team.foes==2?.69f:.94f)*reduction;
            }else if(int(id)<team.friends){
                hp=l.hp-.86f*delta;
            }else{
                ++hits;
                float boost=.25f*r.usedStone+.12f*rank[Force]+(hits%4==0?.45f*rank[Echo]:0);
                if(me.hp<.3f*me.max)boost+=.35f*rank[Clutch];
                hp-=delta*boost;
                leech+=.05f*rank[Drain]*delta;
                l.dot+=delta*.05f*rank[Burn];
            }
        }
        if(hp>0 && id==0){
            if(!l.carried){hp=std::min(hp,l.max*r.carry);l.carried=true;}
            hp+=leech+rank[Heal]*.006f*l.max/hz;leech=0;
        }
        if(int(id)>=team.friends && l.dot>0 && hp>0){
            float part=std::min(l.dot,std::max(.05f,l.dot*2.f/hz));
            hp-=part;l.dot-=part;
        }
        // Only the native damage path can retire a fighter and advance
        // the victory scene. Bonus damage must not silently set HP to zero.
        if(living && hp<=0)hp=std::min(1.f,original);
        l.hp=std::clamp(hp,0.f,l.max);
        return l.hp;
    }
    // Outcomes are deduplicated by Run::outcome. A true KO on both slots
    // is required. Timeout and mode-specific endings can be confirmed manually.
    int result()const{
        if(!team.size()||mask!=(1<<team.size())-1)return 0;
        bool alive=false,opponent=false;
        for(int i=0;i<team.size();i++)if(!(retired&(1<<i)) && life[i].hp>0)(i<team.friends?alive:opponent)=true;
        if(!alive)return -1;
        if(!opponent)return 1;
        return 0;
    }
};

}
