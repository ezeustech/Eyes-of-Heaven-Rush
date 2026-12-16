#include "../src/odyssey_round.hpp"
#include <cassert>
#include <set>
using namespace Rotation;
int main(){
    PairTrack track;
    float xyz[3]={10,10,0};
    PairActor sample{3,100,0,10,0,11,5,0,3,10};
    assert(!track.follow(sample,4,100,xyz,12));
    assert(track.follow(sample,3,100,xyz,12) && xyz[0]==10);
    sample.x=500;sample.tick++;
    assert(track.follow(sample,3,100,xyz,12) && xyz[0]>10 && xyz[0]<500);
    float corrected=xyz[0];
    assert(track.follow(sample,3,100,xyz,13) && xyz[0]==corrected);
    sample.tick--;
    assert(!track.follow(sample,3,100,xyz,14));
    sample.tick+=2;sample.vx=NAN;
    assert(!track.follow(sample,3,100,xyz,14));
    duo=true;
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