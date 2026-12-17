#include "../src/rotation_save.hpp"
#include <cassert>
#include <set>
#include <numeric>
using namespace Rotation;
int main(){
 std::set<int> ids;
 for(int c=0;c<Count;c++){
    assert(ids.insert(codes[c]).second);int found=0;
    for(int i=0;i<N;i++)found+=Run::member(i,c)!=0;
    assert(found);
    for(int option=0;option<Palettes*looks(c);option++){
        Profile dressed;auto& style=dressed.run;
        style.route=Follow;style.hero=c;style.outfits[c]=option;style.start(1025+c);
        assert(style.outfits[c]==option);
        auto& opponents=style.enemies();
        for(int who:opponents)if(who!=OverHeaven)assert(style.outfits[who]>=0&&style.outfits[who]<Palettes*looks(who));
        assert(dressed.save("out/rotation-style.test"));
        Profile restored;assert(restored.load("out/rotation-style.test"));
        restored.run.next();
        assert(restored.run.outfits[c]==option);
    }
 }
 for(int i=0;i<N;i++){
    auto& fight=fights[i];assert(!fight.a.empty() && !fight.b.empty());
    std::set<int> participants;
    for(auto id:fight.a)assert(participants.insert(id).second);
    for(auto id:fight.b)assert(participants.insert(id).second);
 }
 Profile p;
 int matches=0,bosses=0,breakouts=0;
 std::set<int> covered,colors;
 for(int mix=0;mix<2;mix++)
 for(int c=0;c<Count;c++)for(int mode=0;mode<2;mode++)for(int l=0;l<4;l++){
    Run& r=p.run;r.includeRemixes=mix;r.hero=c;r.route=mode;r.level=l;r.start(1000+c+100*mode+10000*l);
    int last=-1;
    for(int f=1;f<=160;f++){
      assert(Profile::valid(r));assert(r.stage==r.opponentArena());
      if(last==r.encounter&&!r.boss())assert(!mode&&!r.breach);
      last=r.encounter;constexpr int eras[]={1,2,3,3,4,4,5,5,6,6,7,8}; assert(eras[r.stage]==r.fight().part);
      if(!mode){assert(r.hero==c);
        if(r.boss())assert(r.side==0);
        else if(r.breach)assert(r.fight().part!=parts[c]);
        else assert(Run::member(r.encounter,c));}
      if(r.boss()){
          ++bosses;
          assert(!r.breach && r.cpu()==5 && r.waves()==1 && r.lineup().size()==2);
          assert(r.lineup().ids[1]==OverHeaven && r.prizeCount()==5);
      }else covered.insert(r.encounter);
      if(r.breach){++breakouts;assert(r.fight().part!=parts[r.hero]);}
      if(!mix && r.fight().remix)assert(!mode && !r.breach && !Run::hasManga(c));
      if(r.breach)assert(!Run::member(r.encounter,r.hero));
      assert(r.cpu()>=1 && r.cpu()<=5);assert(r.floor==unsigned(f));
      int picks=r.boss()?5:r.breach?3:1;
      for(int i=0;i<r.waves();i++){
        auto team=r.lineup();assert(team.friends>=1&&team.foes>=1&&team.size()<=4);
        assert(team.ids[0]==r.hero && team.ids[team.friends]>=0);
        std::set<int> field;
        for(int j=0;j<team.size();j++){
            assert(field.insert(team.ids[j]).second);
            assert(r.cpuSlot(j)==(j<team.friends?2:r.cpu()-1));
            if(j>=team.friends && team.ids[j]!=OverHeaven)colors.insert(r.outfits[team.ids[j]]%Palettes);
        }
        for(int j=0;j<4;j++)assert((team.ids[j]>=0)==(j<team.size()));
        BattleState wave;
        Run probe=r;probe.phase=Armed;
        for(int j=0;j<team.size();j++)wave.init(probe,j,50000);
        assert(!wave.result());
        for(int j=team.friends;j<team.size();j++)wave.tick(probe,j,0,30);
        assert(wave.result()==1);
        r.phase=Battle;r.outcome(true,.5f,p.vault);
        if(i+1<r.waves()){
            assert(r.phase==Reward && r.picks==1 && r.wave==i);
            r.take();r.loot(p.vault);
            assert(r.phase==Brief && r.wave==i+1 && r.carry==.5f);
        }
      }
      for(int k=0;k<picks;k++){
        assert(r.phase==Reward);
        std::set<Effect> choices;
        for(auto i:r.options){if(mode)assert(i<C);choices.insert(r.card(i).effect);}
        assert(choices.size()==3);r.pick=(k+f)%3;r.take();assert(r.phase==Items);
        std::set<int> items(std::begin(r.options),std::end(r.options));assert(items.size()==3);
        r.loot(p.vault);
      }
      assert(r.phase==Transit);r.phase=Brief;matches++;
    }
 }
 assert(covered.size()==N && colors.size()==Palettes);
 static_assert(BossChance==10 && BreakoutChance==33);
 printf("%d secret bosses, %d breakouts, %d regular fights.\n",bosses,breakouts,matches-bosses-breakouts);
 assert(std::abs(1.*bosses/matches-.10)<.005 && std::abs(1.*breakouts/matches-.33)<.005);
 // A lost boss, a saved retry and partially claimed rewards must not reroll.
 for(int route=0;route<2;route++){
    Profile event;event.run.route=route;event.run.hero=DIO;
    for(unsigned s=1;s<=500;s++){event.run.start(s);if(event.run.boss())break;}
    assert(event.run.boss());
    auto original=event.run.hero;
    event.run.phase=Battle;event.run.outcome(false,0,event.vault);
    assert(event.run.use(event.vault,Arrow));
    assert(event.run.boss() && event.run.hero==original);
    event.run.phase=Battle;event.run.outcome(true,1,event.vault,25400);
    for(int remaining=5;remaining;--remaining){
        assert(event.run.boss() && event.run.phase==Reward && event.run.picks==remaining);
        event.run.take();
        assert(event.save("out/rotation-heaven.test"));
        Profile restart;assert(restart.load("out/rotation-heaven.test"));
        assert(restart.run.phase==Items && restart.run.picks==remaining && restart.run.score==25400);
        event=restart;
        event.run.loot(event.vault);
    }
    assert(event.run.floor==2 && event.run.picks==0 && event.run.phase==Transit);
    assert(std::accumulate(std::begin(event.run.ranks),std::end(event.run.ranks),0)==5);
 }
 // A version 3 run and its archive packed two colors per model.
 Profile old;
 old.run.route=Follow;old.run.hero=Jotaro;old.run.start(33);
 old.run.outfits[Jotaro]=5;old.archive();
 uint32_t header[]={0x33433444u,sizeof(old),old.hash()};
 {
     std::ofstream legacy("out/rotation-v3.test",std::ios::binary);
     legacy.write((char*)header,sizeof header);legacy.write((char*)&old,sizeof old);
 }
 Profile migrated;assert(migrated.load("out/rotation-v3.test"));
 assert(migrated.run.outfits[Jotaro]==9 && migrated.past[0].outfits[Jotaro]==9);
 Run& r=p.run;r.phase=Battle;r.outcome(false,0,p.vault);
 assert(r.use(p.vault,Arrow));p.vault.bag[Arrow]=0;r.phase=Battle;r.outcome(false,0,p.vault);
 assert(r.phase==Dead);p.archive();int who=r.hero;r=Run{};p.vault.bag[Disc]=1;
 assert(p.recall(0)&&who==r.hero&&!p.fallen&&!p.vault.bag[Disc]);
 assert(p.save("out/rotation.test"));assert(p.save("out/rotation.test"));
 Profile q;assert(q.load("out/rotation.test") && q.run.hero==who);
 BattleState b;r.phase=Armed;
 for(int i=0;i<4;i++)b.init(r,i,50000);
 for(int i=b.team.friends;i<b.team.size();i++)b.tick(r,i,0,30);assert(b.result()==1);
 // Real solo cases: KO before the last tick, winner reset, and a stalled grade.
 for(int fighter:{Diavolo,Moon}){
    Profile test;Run& run=test.run;run.hero=fighter;run.route=Follow;run.start(423);
    for(int i=0;i<N;i++)if(std::string(fights[i].name)==(fighter==Diavolo?"The Arrow":"Gravity Reversed"))run.encounter=i;
    run.side=1;run.breach=0;run.prepare();run.phase=Armed;
    BattleState match;
    assert(match.init(run,0,36000)==36000);
    float enemy=match.init(run,1,42000);
    assert(std::abs(enemy-42000*.90f*std::sqrt(.88f)*(fighter==Diavolo?.78f:1.f)/1.64f)<.1f);
    match.init(run,2,45000);
    match.tick(run,0,17000,30);
    float carry=match.life[0].hp;
    match.knockout(1);match.knockout(1);
    assert(!match.result() && !match.stalledWin(30,-1));
    match.knockout(2);match.init(run,0,36000);
    assert(match.result()==1 && match.life[0].hp==carry);
    assert(!match.stalledWin(31,-1) && !match.stalledWin(999,4));
    assert(!match.stalledWin(1000,-1) && match.stalledWin(1450,-1));
    run.outcome(true,carry/36000,test.vault,6600);
    assert(run.phase==Reward && run.options[0]>=C && run.picks==1);
    assert(test.save("out/rotation-stall.test"));
    Profile saved;assert(saved.load("out/rotation-stall.test"));
    auto& restored=saved.run;
    assert(restored.phase==Reward && restored.score==6600);
    Effect effect=restored.card(restored.options[0]).effect;
    restored.take();assert(restored.ranks[effect]==1 && restored.phase==Items);
    saved.archive();restored=Run{};saved.vault.bag[Disc]=1;
    assert(saved.recall(0) && restored.phase==Items);
    restored.loot(saved.vault);
    assert(restored.ranks[effect]==1 && restored.score==6600);
    if(fighter==Diavolo){
        assert(restored.phase==Brief && restored.wave==1 && restored.floor==1 && restored.lineup().ids[1]==Giorno);
        restored.phase=Armed;
        match.init(restored,0,36000);match.init(restored,1,44000);
        assert(!match.result() && !match.retired && !match.stalledSince);
        restored.ranks[Force]=4;
        assert(match.tick(restored,1,2.f,30)>0 && !match.result());
        assert(match.tick(restored,1,0,30)==0 && match.result()==1);
    }else assert(restored.phase==Transit && restored.floor==2);
 }
 // Each distinct result counts once, even across waves and restores.
 static_assert(sizeof(Profile)==3784,"Keep the v3/v4 binary layout");
 Profile scoring;auto& sr=scoring.run;sr.route=Follow;sr.hero=DIO;sr.start(832);
 for(int i=0;i<N;i++)if(std::string(fights[i].name)=="The Final Road")sr.encounter=i;
 sr.side=1;sr.stage=3;sr.phase=Battle;
 sr.outcome(true,.8f,scoring.vault,26450);assert(sr.phase==Reward && sr.wave==0);
 sr.take();sr.loot(scoring.vault);assert(sr.phase==Brief && sr.wave==1);
 sr.outcome(true,.8f,scoring.vault,26450);assert(sr.score==26450);
 sr.phase=Battle;sr.outcome(true,.5f,scoring.vault,24800);
 assert(sr.score==51250 && sr.lastScore==24800 && sr.phase==Reward);
 scoring.archive();assert(scoring.save("out/rotation-points.test"));
 Profile totals;assert(totals.load("out/rotation-points.test"));
 assert(totals.run.score==51250&&totals.past[0].score==51250);
 totals.run.start(832);assert(!totals.run.score&&!totals.run.lastScore);
 // Check item gates, rerolls, full recovery and consumption.
 Profile items; Run& run=items.run;auto& v=items.vault;
 run.start(765);run.carry=.4f;
 v.bag[Stone]=v.bag[Tea]=v.bag[Camera]=2;
 assert(run.use(v,Pizza) && run.carry==1 && !run.use(v,Pizza));
 assert(run.use(v,Stone)&&!run.use(v,Stone)&&v.bag[Stone]==1);
 assert(run.use(v,Tea)&&!run.use(v,Tea)&&v.bag[Tea]==1);
 assert(!run.use(v,Camera)&&!run.use(v,Arrow)&&!run.use(v,Disc));
 run.phase=Reward;auto previous=run.rng;run.picks=3;
 assert(run.use(v,Camera)&&v.bag[Camera]==1&&run.rng!=previous&&run.picks==3);
 // Make sure every active actor is accounted for through the entire catalog.
 for(int i=0;i<N;i++)for(int side=0;side<2;side++){
     Run check;check.encounter=i; check.side=side;
     for(int id:check.allies()){
         check.hero=id;
         std::set<int> crew,rivals;
         float total=0;
         for(check.wave=0;check.wave<check.waves();check.wave++){
             auto team=check.lineup();assert(team.ids[0]==id);
             assert(team.friends>=1 && team.foes>=1 && team.friends<=2 && team.foes<=2);
             for(int k=0;k<team.size();k++)(k<team.friends?crew:rivals).insert(team.ids[k]);
             total+=check.foeHP();
             BattleState loss;check.phase=Armed;
             for(int k=0;k<team.size();k++)loss.init(check,k,50000);
             for(int k=0;k<team.friends;k++){
                 assert(loss.result()==0);loss.tick(check,k,0,30);
             }
             assert(loss.result()==-1);
         }
         if(check.enemies().size()==1 && check.allies().size()>1)assert(total<2);
         assert(crew==std::set<int>(check.allies().begin(),check.allies().end()));
         assert(rivals==std::set<int>(check.enemies().begin(),check.enemies().end()));
     }
 }
 Run regular;BattleState idle;
 assert(idle.init(regular,0,60000)==60000 && idle.tick(regular,0,40000,30)==40000);
 Run crusaders;crusaders.route=Follow;crusaders.hero=DIO;crusaders.start(721);
 for(int i=0;i<N;i++)if(fights[i].a.size()==6 && fights[i].b[0]==DIO)crusaders.encounter=i;
 crusaders.side=1;assert(crusaders.waves()==3);
 int gang=crusaders.cpu();std::set<int> rivals;
 for(int i=0;i<crusaders.waves();i++){
     crusaders.wave=i;auto t=crusaders.lineup();assert(t.mode()==1);
     for(int k=1;k<=2;k++)rivals.insert(t.ids[k]);
 }
 assert(rivals.size()==6 && rivals.count(Jotaro) && rivals.count(Iggy));
 crusaders.wave=0;crusaders.encounter=0;assert(gang<crusaders.cpu());
 for(int level=0;level<=3;level++){
    crusaders.level=level;
    crusaders.floor=100;
    for(int i=0;i<N;i++)if(std::string(fights[i].name)=="Inside the Mansion")crusaders.encounter=i;
    crusaders.wave=0;assert(crusaders.cpu()==4);
    crusaders.wave=1;assert(crusaders.cpu()==5);
 }
 assert(!q.load("out/does-not-exist.run"));
 printf("%d fights simulated, %d roster slots, %d encounters. Saves, drops, revival, CPU and KOs passed.\n",matches,Count,N);
}