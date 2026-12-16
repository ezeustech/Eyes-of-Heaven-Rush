#include "../src/odyssey_round.hpp"
#include "../src/rotation_bridge.h"
#include <cassert>
#include <set>
using namespace Rotation;
int main(){
    auto fields=[](uint32_t lo,uint32_t hi){return lo|(uint64_t(hi)<<32);};
    assert(rot_score_total(fields(0,6400),fields(3640,500),fields(10040,10540))==10540);
    assert(rot_score_total(fields(0,6400),fields(3640,0),fields(10040,10040))==10040);
    assert(rot_score_total(fields(0,6400),fields(3640,500),fields(10040,10040))==-1);
    assert(rot_score_total(fields(0,6400),fields(3640,500),fields(9999,10540))==-1);
    assert(rot_score_total(0,0,0)==0 && rot_score_total(UINT64_MAX,1,0)==-1);
    duo=true;
    GradeSync hostGrade{},guestGrade{};
    assert(!hostGrade.host(1,-1,true,false));
    for(unsigned n=1;n<=4096;++n){
        auto old=hostGrade.result;
        unsigned points=n*13;
        for(int f=0;f<20;f++){
            assert(hostGrade.host(n,points,false,false));
            assert(!hostGrade.result.advance);
        }
        for(int f=1;f<=75;f++){
            assert(hostGrade.host(n,points,true,false));
            assert(hostGrade.result.advance==(f==75));
            assert(guestGrade.guest(n,hostGrade.result));
            assert(!guestGrade.guest(n,old));
            assert(guestGrade.result.points==points);
        }
        auto stale=hostGrade.result;stale.advance=0;
        assert(!guestGrade.guest(n,stale));
        assert(guestGrade.pulse(22) && !guestGrade.pulse(28));
    }
    assert(!guestGrade.guest(1,{1,1000001,1,0}));
    assert(!guestGrade.guest(1,{1,100,1,3}));
    for(int i=0;i<360;i++)hostGrade.host(4100,250,false,false);
    assert(hostGrade.result.advance);
    printf("4096 consecutive score handoffs passed.\n");
    // Reuse both run objects across real transitions, including reinforcements,
    // random routes, recovery, boss rewards and guest character changes.
    uint32_t serial=0;
    unsigned extra=0,retries=0,bonuses=0;
    for(int i=0;i<Count;i++){
        Run host,guest;
        Vault items{};
        bool retriesOnFloor=false;
        items.bag[Arrow]=2;
        host.hero=i;host.route=i%2;host.level=i%4;
        host.start(501+i);
        uint64_t expected=0;
        while(host.floor<=64){
            assert(host.phase==Brief);
            if(!host.wave){
                guestHero=(i+int(host.floor))%Count;
                guestLook=looks(guestHero)*Palettes-1;
            }else ++extra;
            auto packet=PairRound::from(host,++serial);
            assert(packet.unpack(guest));
            assert(guest.floor==host.floor && guest.wave==host.wave && guest.stage==host.stage);
            assert(guest.score==host.score && guest.carry==host.carry && guest.cpu()==host.cpu());
            assert(!memcmp(host.ranks,guest.ranks,sizeof host.ranks));
            for(int k=0;k<4;k++)assert(host.lineup().ids[k]==guest.lineup().ids[k]);
            bool lost=(host.floor==5 && !host.wave && items.bag[Arrow]>=2 && !retriesOnFloor);
            host.phase=Battle;
            uint32_t pts=serial%50000+100;
            expected+=pts;
            host.outcome(!lost,.65f,items,pts);
            host.outcome(!lost,.65f,items,pts);
            assert(host.score==expected);
            if(lost){
                ++retries;retriesOnFloor=true;
                assert(host.phase==Recover && host.use(items,Arrow));
                continue;
            }
            while(host.phase==Reward){
                host.take();assert(host.phase==Items);
                host.loot(items);++bonuses;
            }
            if(host.phase==Transit)host.phase=Brief;
        }
    }
    printf("Continuity: %u fights, %u extra waves, %u retries, %u rewards.\n",serial,extra,retries,bonuses);
    assert(extra && retries==Count && bonuses>=Count*64);
    std::set<int> chapters,heroes;
    int count=0;
    for(int hero=0;hero<Count;hero++){
        Run r;
        r.hero=hero;r.route=Follow;r.includeRemixes=1;
        r.start(hero+11);
        for(int fight=0;fight<256;fight++,r.next()){
            assert(r.phase==Brief);
            heroes.insert(r.hero);chapters.insert(r.encounter);
            for(int wave=0;wave<r.waves();wave++){
                r.wave=wave;
                guestHero=-1;
                auto host=r.lineup();
                assert(host.friends==2 && host.foes>=1 && host.foes<=2);
                assert(host.ids[0]!=host.ids[1] && host.ids[1]>=0 && host.ids[1]<Count);
                auto p=PairRound::from(r,1234);
                Run guest;
                assert(p.unpack(guest));
                auto other=guest.lineup();
                for(int j=0;j<4;j++)assert(host.ids[j]==other.ids[j]);
                assert(guest.stage==r.stage && guest.cpu()==r.cpu());
                assert(!memcmp(guest.outfits,r.outfits,sizeof r.outfits));
                auto bad=p;bad.encounter=255;assert(!bad.unpack(guest));
                bad=p;bad.side=2;assert(!bad.unpack(guest));
                bad=p;bad.looksByFighter[0]=255;assert(!bad.unpack(guest));
                bad=p;bad.carry=NAN;assert(!bad.unpack(guest));
                guestHero=(hero+fight)%Count;guestLook=looks(guestHero)*Palettes-1;
                auto choice=PairRound::from(r,1235);
                guestHero=-1;
                assert(choice.unpack(guest) && guestHero==(hero+fight)%Count);
                assert(guest.lineup().ids[1]==guestHero && guestLook==looks(guestHero)*Palettes-1);
                assert(!memcmp(guest.outfits,r.outfits,sizeof r.outfits));
                choice.costume=255;assert(!choice.unpack(guest));
                choice.partner=255;choice.costume=0;assert(!choice.unpack(guest));
                count++;
            }
        }
    }
    printf("Party round trips: %d waves, %zu heroes, %zu chapters including boss.\n",count,heroes.size(),chapters.size());
    assert(heroes.size()==Count && chapters.size()==N+1);
}