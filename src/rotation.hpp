#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace Rotation {
enum Fighter {
#define CAST(id,...) id,
#include "rotation_cast.inc"
#undef CAST
    Count,
    OverHeaven=Count // CPU only. Never index the playable roster with this slot.
};
enum Effect { Force, Guard, Rush, Heal, Dodge, Burn, Drain, Echo, Clutch, Time, Erase, Heart, Effects };
struct Card { const char *name; Effect effect; };
inline bool timeBonuses=true;
inline bool duo=false;
// Session-only partner, independent of the solo or host save format.
inline int guestHero=-1,guestLook=0;
inline Card available(Card c){
    if(!timeBonuses && (c.effect==Time || c.effect==Erase)) c.effect=Dodge;
    return c;
}
struct Character { const char *name; Card first,second; };
constexpr Character characters[]={
#define CAST(id,n,a,b,c,d) {n,{a,b},{c,d}},
#include "rotation_cast.inc"
#undef CAST
};
constexpr Card common[]={
    {"Heavy Hitter",Force},{"Iron Nerve",Guard},{"Fast Track",Rush},{"Fresh Start",Heal},
    {"Close Call",Dodge},{"Payback",Drain},{"Slow Burn",Burn},{"One More",Echo},
    {"Against the Odds",Clutch},{"Lionheart",Heart}
};
constexpr const char *details[]={
    "Increase damage by 12%.","Reduce incoming damage by 10%.","Move 7% faster on foot.",
    "Recover 0.6% HP per second.","Avoid damage on periodic hits.","Hits deal 5% extra over time.",
    "Recover 5% of damage dealt.","Every 4th hit deals 45% extra.","Deal 35% more below 30% HP.",
    "Add 1s to maximum time stop.","Erase time for 1s longer.","Increase maximum HP by 16%."
};
constexpr const char *maps[]={"Joestar Residence","Air Supplena Island","Nightmare World","El Cairo City Rooftop","Morioh Town",
    "Boing-Boing Cape","Neapolis Train Station","Coliseum","G.D. St. Prison","Cape Canaveral",
    "Rocky Mountain Village","Higashikata House"};
constexpr const char *levels[]={"Rookie","Crusader","Gang-Star","Last Joestar"};
struct Encounter { int part; const char* name; std::vector<Fighter> a,b; bool remix; };
#define SIDE(...) {__VA_ARGS__}
#define MATCH(p,n,l,r,x) {p,n,SIDE l,SIDE r,x},
inline const Encounter fights[]={
#include "rotation_fights.inc"
};
#undef SIDE
#undef MATCH
constexpr int N=sizeof(fights)/sizeof(*fights), M=sizeof(maps)/sizeof(*maps);
constexpr int BossCode=100; // bdio01 in the EU characode table
constexpr unsigned BossChance=10, BreakoutChance=33;
inline const Encounter heaven{3,"DIO Over Heaven",{Jotaro},{OverHeaven},false};
constexpr int C=sizeof(common)/sizeof(*common);
enum Phase { Setup,Brief,Armed,Battle,Reward,Dead,Transit,Items,Recover,Archive,Report };
enum Route { Follow, Chronicle };
constexpr int codes[]={5,12,13,22,1,3,27,31,19,38,34,47,49,55,59,57,68,
 71,21,16,2,32,17,83,89,72,40,36,51,14,63,73,75,92,94,
 23,24,26,76,29,30,25,46,42,44,54,66,52,61,86,4,65};
constexpr int parts[]={1,2,2,2,3,3,3,3,4,4,4,5,5,5,6,6,8,1,1,2,3,3,3,3,3,4,4,4,5,5,6,6,7,7,8,1,2,2,3,3,3,2,4,4,4,5,7,5,6,6,7,7};
static_assert(std::size(codes)==Count && std::size(parts)==Count);
struct Wardrobe {int first; const char* models;};
constexpr Wardrobe wardrobe[]={
#include "rotation_skins.inc"
};
static_assert(std::size(wardrobe)==Count);
constexpr int Palettes=4;
inline int looks(int who){return int(std::strlen(wardrobe[who].models));}
inline int skinModel(int who,int choice){
    return wardrobe[who].models[std::clamp(choice/Palettes,0,looks(who)-1)]-'0';
}
inline std::string skinName(int who,int choice){
    int model=skinModel(who,choice);
    auto text=model?std::string("Costume ")+std::to_string(model):std::string("Original");
    return text+"   "+char('A'+choice%Palettes);
}
enum Item { Arrow, Disc, Pizza, Camera, Stone, Tea, Total };
constexpr const char* relics[]={"Beetle Arrow","Memory Disc","Mozzarella Salad","Polaroid Camera","Red Stone of Aja","Abbacchio's Tea"};
constexpr const char* uses[]={"Retry a fallen wave at full HP.","Restore a fallen run from the archive.","Heal before a reinforcement wave.","Reroll three upgrade cards.","Deal 25% more this wave.","Reduce damage by 25% this wave."};
struct Vault {
    uint64_t record[2][4]{}, cleared=0;
    int bag[Total]{1,0,1,0,0,0};
};
struct Run {
    uint64_t seed=0, rng=0, floor=1, best=0;
    int hero=DIO, level=1, route=Chronicle, encounter=-1, stage=-1, wave=0, side=0;
    int phase=Setup, pick=0, includeRemixes=0;
    int ranks[Effects]{}, options[3]{}, seen[N]{};
    // Reuse the retired stage history so archived profiles retain their layout.
    uint64_t score=0;
    uint32_t lastScore=0;
    int reserved[M-3]{};
    int outfits[Count]{}, breach=0, picks=0, drop=-1, relic=-1, usedStone=0, usedTea=0;
    float carry=1;
    unsigned random(unsigned range) {
        rng^=rng<<13; rng^=rng>>7; rng^=rng<<17;
        return unsigned((rng>>16)%range);
    }
    bool boss()const{return encounter==N;}
    const Encounter& fight()const{return boss()?heaven:fights[encounter];}
    int prizeCount()const{return boss()?5:breach?3:1;}
    const auto& allies()const{return side?fight().b:fight().a;}
    const auto& enemies()const{return side?fight().a:fight().b;}
    std::vector<Fighter> party()const{
        auto v=allies();
        auto it=std::find(v.begin(),v.end(),Fighter(hero));
        if(it==v.end()) v[0]=Fighter(hero);
        else std::rotate(v.begin(),it,it+1);
        return v;
    }
    struct Lineup {
        int ids[4]{-1,-1,-1,-1};
        int friends=0,foes=0;
        int size()const{return friends+foes;}
        int mode()const{return (friends-1)*3+foes-1;}
    };
    // The EU results scene crashes when a three-person team wins.
    int allyStride()const{return 1;}
    int enemyStride()const{return 2;}
    int waves()const{
        int a=allyStride(),b=enemyStride();
        return std::max((int(allies().size())-2+a)/a,(int(enemies().size())-1+b)/b);
    }
    Lineup lineup()const{
        auto team=party();Lineup result;
        result.ids[result.friends++]=hero;
        for(int j=0;j<allyStride();j++){
            int index=wave*allyStride()+1+j;
            if(index<int(team.size()))result.ids[result.friends++]=team[index];
        }
        if(duo && guestHero>=0 && guestHero<Count){
            result.ids[1]=guestHero;result.friends=2;
        }
        if(duo && result.friends==1){
            // Keep returning allies first. For a solo story chapter, look
            // for an established teammate, then a guest from the same Part.
            auto allowed=[&](int id){
                return id>=0 && id<Count && id!=hero &&
                    std::find(enemies().begin(),enemies().end(),id)==enemies().end();
            };
            int mate=-1;
            for(auto id:team)if(allowed(id)){mate=id;break;}
            for(auto& f:fights){
                if(mate>=0)break;
                for(auto* side:{&f.a,&f.b}){
                    if(std::find(side->begin(),side->end(),hero)==side->end())continue;
                    for(auto id:*side)if(allowed(id)){mate=id;break;}
                }
            }
            for(int i=0;i<Count && mate<0;i++)
                if(parts[i]==parts[hero] && allowed(i))mate=i;
            for(int i=0;i<Count && mate<0;i++)if(allowed(i))mate=i;
            if(mate>=0)result.ids[result.friends++]=mate;
        }
        for(int j=0;j<enemyStride();j++){
            int index=wave*enemyStride()+j;
            if(index<int(enemies().size())){
                result.ids[result.size()]=enemies()[index];++result.foes;
            }
        }
        if(!result.foes){result.ids[result.friends]=enemies().back();result.foes=1;}
        return result;
    }
    int cpu()const{
        if(boss())return 5;
        // Native difficulty has five settings. Keep the crowd penalty even
        // after escalation reaches its cap, including the last, smaller wave.
        int duel=std::min(5,2+level+breach+int(std::min<uint64_t>((floor-1)/6,3)));
        return std::max(1,duel-(lineup().foes-1));
    }
    int cpuSlot(int slot)const{
        return slot<lineup().friends?2:cpu()-1;
    }
    float threat()const{
        constexpr float difficulty[]={.68f,.88f,1.13f,1.52f};
        return difficulty[level]*(boss()?1.65f:breach?1.40f:1.f)*(1.f+.085f*std::log2(float(floor))+.023f*float(std::min<uint64_t>(floor-1,100)));
    }
    float foeHP()const{
        auto team=lineup();
        // Rotate reserve allies against one boss with a shared HP budget.
        // A fresh set of opponents receives its own HP each wave.
        float share=enemies().size()==1?1.f/waves():(waves()>1?.78f:1.f);
        return std::clamp((1.f+.52f*(team.friends-1))/(1.f+.64f*(team.foes-1)),.43f,2.04f)
             * std::sqrt(threat()) * share * (boss()?1.40f:1.f) * .90f;
    }
    int limit(Effect e)const{
        switch(e){case Time:case Erase:case Heal:case Dodge:case Rush:case Drain:return 4;
            case Clutch:case Burn:case Echo:return 6;default:return 100000000;}
    }
    Card card(int i)const{
        return available(i==C ? characters[hero].first : i==C+1 ? characters[hero].second : common[i]);
    }
    void reward(){
        phase=Reward; pick=0;
        bool used[Effects]{};
        for(int i=0;i<3;i++){
            int choices[C+2],n=0;
            auto add=[&](int j){
                auto e=card(j).effect;
                if(!used[e] && ranks[e]<limit(e)) choices[n++]=j;
            };
            if(!i && route==Follow){add(C);add(C+1);}
            if(!n)for(int j=0;j<C;j++)add(j);
            options[i]=choices[random(n)];
            used[card(options[i]).effect]=true;
        }
    }
    static int member(int id,int who){
        if(id==N)return who==OverHeaven?2:0;
        auto has=[&](auto& v){return std::find(v.begin(),v.end(),Fighter(who))!=v.end();};
        return has(fights[id].a)?1:has(fights[id].b)?2:0;
    }
    // An encounter's part is the era of its opponents, including a guest
    // from an earlier part who returns in that arc (e.g. Polnareff in Rome).
    int opponentArena()const {
        switch(fight().part){
        case 1:return 0;
        case 2:return 1;
        case 3:return 3; // all playable Part 3 encounters are outside the dream
        case 4:return member(encounter,Akira)||member(encounter,Yukako)?5:4;
        case 5:return member(encounter,Diavolo)?7:6;
        case 6:return member(encounter,Moon)?9:8;
        case 7:return 10;
        case 8:return 11;
        default:return 0;
        }
    }
    void dress(){
        // Keep the player's choice on this route. Roll opponents independently
        // of the encounter, reward and item random streams.
        uint64_t roll=rng^0x9e3779b97f4a7c15ULL;
        for(int i=0;i<Count;i++){
            roll^=roll<<13;roll^=roll>>7;roll^=roll<<17;
            if(i!=hero)outfits[i]=int((roll>>16)%(Palettes*looks(i)));
        }
    }
    static bool hasManga(int who){
        for(int i=0;i<N;i++)if(!fights[i].remix && member(i,who))return true;
        return false;
    }
    void prepare(){
        stage=opponentArena();
        if(route==Chronicle)outfits[hero]=0;
        dress();
        phase=Brief;wave=pick=0;carry=1;drop=relic=-1;usedStone=usedTea=0;
    }
    void next(){
        // A single mutually exclusive roll per chapter, never per retry or wave.
        unsigned event=random(100);
        breach=event>=BossChance && event<BossChance+BreakoutChance;
        if(event<BossChance){
            if(route==Chronicle)hero=int(random(Count));
            encounter=N;side=0;prepare();return;
        }
        if(breach && route==Chronicle)hero=int(random(Count));
        int eligible[N],n=0;
        // A few roster members have no playable manga opponent (e.g. Fugo).
        // Keep those custom routes playable and label their exceptions.
        bool alternate=includeRemixes || (route==Follow && !breach && !hasManga(hero));
        auto allowed=[&](int i){
            if(fights[i].remix && !alternate)return false;
            if(breach)return fights[i].part!=parts[hero] && !member(i,hero);
            if(route==Chronicle)return true;
            return member(i,hero)!=0;
        };
        for(int repeat=0;repeat<2 && !n;repeat++){
            for(int i=0;i<N;i++){
                if(seen[i] || (i==encounter && !repeat))continue;
                if(!allowed(i))continue;
                eligible[n++]=i;
            }
            if(!n)for(int j=0;j<N;j++)if(allowed(j))seen[j]=0;
        }
        if(n>1 && eligible[n-1]==encounter)--n;
        else if(n>1)for(int i=0;i<n;i++)if(eligible[i]==encounter){eligible[i]=eligible[--n];break;}
        if(!n){phase=Setup;return;}
        encounter=eligible[random(n)];
        seen[encounter]=1;
        int s=member(encounter,hero);
        side=(route==Chronicle || !s)?int(random(2)):s-1;
        if(route==Chronicle && !breach)hero=allies()[random(unsigned(allies().size()))];
        prepare();
    }
    void start(uint64_t s) {
        int h=hero,l=level,r=route,mix=includeRemixes,chosen=outfits[hero];uint64_t b=best;
        *this=Run{};hero=h;level=l;route=r;includeRemixes=mix;best=b;outfits[h]=chosen;
        seed=rng=s?s:12345;next();
    }
    void outcome(bool victory,float hp,Vault& vault,uint32_t points=0) {
        if(phase!=Battle)return;
        lastScore=points;
        score+=lastScore;
        usedStone=usedTea=0;
        if(!victory){phase=vault.bag[Arrow]?Recover:Dead;pick=0;return;}
        drop=-1;
        for(int i=lineup().foes;i>0;i--)if(random(100)<18){
            drop=int(random(Total)); ++vault.bag[drop];break;
        }
        if(wave+1<waves()){
            // Keep this wave selected until both choices are saved. A reload
            // between cards must neither skip the next enemy nor reroll it.
            carry=std::clamp(hp,.01f,1.f);
            picks=1;reward();return;
        }
        best=std::max(best,floor);
        auto& record=vault.record[route][level];record=std::max(record,floor);
        ++vault.cleared;
        picks=prizeCount();reward();
    }
    void take(){
        if(phase!=Reward)return;
        auto e=card(options[pick]).effect;
        ++ranks[e]; phase=Items;pick=0;
        for(int i=0;i<3;i++){
            int j;
            do{ j=int(random(Total)); }while(std::find(options,options+i,j)!=options+i);
            options[i]=j;
        }
    }
    void loot(Vault& vault){
        if(phase!=Items)return;
        relic=options[pick];++vault.bag[relic];
        if(--picks>0)reward();
        else if(wave+1<waves()){++wave;phase=Brief;pick=0;}
        else{++floor;next();phase=Transit;}
    }
    bool use(Vault& vault,int item){
        if(item<0 || item>=Total || vault.bag[item]<1)return false;
        if(phase==Recover && item==Arrow){carry=1;phase=Brief;}
        else if(phase==Reward && item==Camera)reward();
        else if(phase==Brief && item==Pizza && carry<1)carry=1;
        else if(phase==Brief && item==Stone && !usedStone)usedStone=1;
        else if(phase==Brief && item==Tea && !usedTea)usedTea=1;
        else return false;
        --vault.bag[item];return true;
    }
};
} // namespace Rotation
