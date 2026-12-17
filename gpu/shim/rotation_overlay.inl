// Bizarre Odyssey. This overlay is scoped to the verified EU Free Battle stack.
#include "../../src/odyssey_round.hpp"
#include "../../src/rotation_bridge.h"
extern "C" const char *runtime_file_user_dir(void);
namespace Rotation {
static std::atomic<bool> visible=false;
static std::mutex gate;
static Profile profile;
static Run& r=profile.run;
static Vault& vault=profile.vault;
static BattleState battle;
static std::string file;
static bool panel=false, pending=false, hide=false, archive=false, inventory=false, loaded=false, saveError=false;
static int scene=0, page=0, bagIndex=0, archiveIndex=0, inputLast=0, started=0;
static int clockFrame=0, sceneSince=0, transitionAt=0, stageAt=0, autoPad=0, battleAt=0;
static int feedback=0, fitting=0;
static bool dressing=false;
// A new run stays provisional until the player confirms archiving the current one.
static Run draft;
static bool browsing=false,confirmNew=false;
static constexpr int rowStart[]={0,17,35,Count};
static int portraitStep(int who,int horizontal,int vertical){
    int line=who<17?0:who<35?1:2;
    int col=who-rowStart[line];
    int dest=(line+vertical+3)%3, width=rowStart[dest+1]-rowStart[dest];
    return rowStart[dest]+(vertical?std::min(col,width-1):(col+horizontal+width)%width);
}
static bool continuing=false,scoreVisible=false,scoreBridge=false,scoreBypass=false;
static int resultAt=0,menuAt=0,nextAt=0,roundPoints=0;
static GradeSync grade;
static int gradeAt=0,hostDoneAt=0;
static bool catchUp=false;
static bool gradeDriving=false;
static bool applied=false;
static unsigned pairSerial=0;
static bool waitAck=false,offered=false,lockedIn=false;
static Run partnerPick;
static PairChoice chosen{};
static bool guestMenu(){return od_role()==2 && !pending && (scene==0x7c||scene==0x1b);}
static std::atomic<unsigned> pairBattle=0;
extern "C" unsigned rot_pair_sending(){return pairBattle.load();}
extern "C" int rot_pair_live(){
    unsigned serial=pairBattle.load(), remote=0;
    return serial && od_receive(OD_BATTLE,&remote,sizeof remote) && serial==remote;
}
static std::atomic<bool> focusPartner=false;
extern "C" int rot_pair_focus(){return focusPartner.load(std::memory_order_relaxed);}
static std::atomic<bool> fastMenu=false;
static bool manual=false;
static std::chrono::steady_clock::time_point launch;
extern "C" int odyssey_preparing(){return fastMenu.load(std::memory_order_relaxed);}
static int elapsed(){return int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-launch).count());}
static bool routing=false,routed=false,guestHud=false;
static void refresh(){visible=routing || guestHud || catchUp || gradeDriving || scoreVisible || scoreBridge || panel || (scene==0x7c) || pending || (r.phase==Battle && scene==0x12);}
static void persist(){
    if(od_role()==2)return;
    saveError=!profile.save(file);
    if(saveError)std::printf("Odyssey: cannot save to %s\n",file.c_str());
}
static void load(){
    const char* rule=std::getenv("BB_RUSH_TIME_STOP");
    timeBonuses=!rule || *rule=='1';
    if(loaded)return;
    loaded=true;
    const char *pairMode=std::getenv("BB_ODYSSEY_COOP_LAB");
    duo=pairMode && *pairMode=='1';
    file=std::string(runtime_file_user_dir())+(duo?"/odyssey-pair.dat":"/infinite-rotation.dat");
    if(od_role()!=2 && !profile.load(file))profile.load(file+".bak");
    if(od_role()){
        panel=true;
        hide=true;
        printf("Odyssey: direct entry for seat %d\n",od_role());
    }
    printf("Odyssey: Free Battle ready, %d characters, %d encounters\n",Count,N);
}
static void arm(){
    grade={};gradeAt=hostDoneAt=0;catchUp=false;gradeDriving=guestHud=false;
    roundPoints=0;resultAt=menuAt=nextAt=0;scoreBypass=scoreBridge=scoreVisible=false;
    launch=std::chrono::steady_clock::now();manual=false;
    panel=false;pending=true;applied=false;stageAt=0;started=clockFrame;autoPad=0;
    if(od_role()==1){
        offered=false;waitAck=true;
    }
    r.phase=Armed;persist();
    printf("Odyssey: armed %s / %s, %s, CPU %d\n",r.fight().name,characters[r.hero].name,maps[r.stage],r.cpu());
}
static void finish(bool won){
    if(r.phase!=Battle && r.phase!=Report)return;
    r.phase=Battle;
    const auto& first=battle.life[0];
    r.outcome(won,first.max>0 ? first.hp/first.max : 1,vault,roundPoints);
    nextAt=0;
    if(r.phase==Dead)profile.archive();
    continuing=true;applied=false;panel=true;pending=false;feedback=0;hide=true;persist();refresh();
    printf("Odyssey: result %s, phase %d, floor %llu\n",won?"win":"loss",r.phase,(unsigned long long)r.floor);
}
static bool apply(uintptr_t address,uintptr_t base){
    if(!address || !base || *(uint16_t*)(address+16)!=4 || *(int*)(address+4)!=4)return false;
    auto team=r.lineup();
    for(int i=0;i<4;i++){
        auto p=address+24+i*0xa84;
        if(*(uint16_t*)(p+4)!=i || *(uint8_t*)p!=i/2 ||
           *(uint16_t*)(p+2)==0 || *(uint16_t*)(p+2)>107)return false;
    }
    for(int i=0;i<2;i++){
        auto a=address+0x2a38+i*64,start=*(uintptr_t*)a;
        if(!start || *(uintptr_t*)(a+8)!=start+8 || *(uintptr_t*)(a+16)<start+8 ||
           ((int*)start)[0]!=i*2 || ((int*)start)[1]!=i*2+1)return false;
    }
    // More than two winners corrupts the native results sequence.
    if(team.friends>2 || team.foes>2)return false;
    for(int i=0;i<2;i++){
        auto a=address+0x2a38+i*64,start=*(uintptr_t*)a;
        int count=i?team.foes:team.friends;
        for(int k=0;k<count;k++)((int*)start)[k]=i*team.friends+k;
        *(uintptr_t*)(a+8)=start+4*count;
    }
    *(int*)(address+4)=team.mode();
    *(uint16_t*)(address+16)=team.size();
    for(int i=0;i<4;i++){
        auto p=address+24+i*0xa84;
        int who=team.ids[i];
        *(int8_t*)p=who<0?-1:int(i>=team.friends);
        bool secret=who==OverHeaven;
        int code=secret?BossCode:who<0?0:codes[who];
        int look=secret||who<0?0:i==1 && duo && guestHero>=0?guestLook:r.outfits[who];
        int model=secret||who<0?0:skinModel(who,look);
        int color=look%Palettes;
        *(uint16_t*)(p+2)=uint16_t(code);
        *(uint16_t*)(p+0x568)=uint16_t(model);
        *(uint16_t*)(p+0x56a)=uint16_t(color);
        if(who<0)continue;
        if(i>0){
            int strength=r.cpuSlot(i);
            *(int*)(p+0x8c)=strength;
            *(uint8_t*)(p+0x94)=strength;
        }
        printf("Odyssey: slot %d, %s code %d model %d color %d controller %s level %d\n",i,secret?heaven.name:characters[who].name,code,model,color,i?"CPU":"1P",i?int(*(uint8_t*)(p+0x94))+1:0);
    }
    focusPartner=duo && team.friends==2 && std::getenv("BB_ODYSSEY_GUEST");
    printf("Odyssey: %dv%d, mode %d\n",team.friends,team.foes,team.mode());
    return true;
}
extern "C" void rot_scene(int next,uintptr_t address,uintptr_t base,int resultState,int menuState,int points){
    std::lock_guard lk(gate);clockFrame++;
    // Keep listening even during local combat. A missed native KO can
    // otherwise leave the guest fighting after the host has moved on.
    if(od_role()==2 && r.phase==Battle && pairSerial){
        PairResult packet{};
        if(od_receive(OD_RESULT,&packet,sizeof packet) && grade.guest(pairSerial,packet)){
            roundPoints=packet.points;
            if(!hostDoneAt)hostDoneAt=clockFrame;
        }
    }
    catchUp=hostDoneAt && clockFrame-hostDoneAt>150 && next==0xe &&
            resultState<0 && r.phase==Battle && !gradeAt;
    if(scene!=next){
        printf("Odyssey: scene %02x at %d, setup %d ms\n",next,clockFrame,pending?elapsed():0);
        if(scene==0xe || next==0x7c || next==0x1b)focusPartner=false;
        scene=next;sceneSince=clockFrame;
        if(manual && (scene==0x1b||scene==0x7c)){manual=false;applied=false;r.phase=Brief;persist();}
        if(scene==0x7c)load();
        if(continuing && !pending && !panel && (scene==0x1b || scene==0x7c) && r.phase==Brief && loaded)panel=true;
        if(r.phase==Battle && next!=14 && battleAt && clockFrame-battleAt>80){
            // Only the host can settle a wave or spend inventory. The
            // guest waits for the following descriptor, even on a timeout.
            if(od_role()==2){
                r.phase=Brief;panel=true;pending=applied=continuing=false;
                hide=true;dressing=lockedIn=false;
                if(grade.result.valid(pairSerial) && grade.result.reinforce && chosen.valid(pairSerial)){
                    ++chosen.serial;
                    od_publish(OD_CHOICE,&chosen,sizeof chosen);
                    lockedIn=true;
                    printf("Odyssey: retaining partner for reinforcement %u\n",chosen.serial);
                }
                printf("Odyssey: guest staged after round %u\n",pairSerial);
            }else if(battle.result())finish(battle.result()>0);
            else {r.phase=Report;r.pick=0;panel=true;hide=true;
                printf("Odyssey: manual result, life mask %x, retired mask %x, score %d\n",battle.mask,battle.retired,roundPoints);}
        }
    }
    // Solo only. A retired enemy can leave the arena running forever
    // without a native grade. Settle once, without fabricating a score.
    if(!od_role() && scene==0xe && applied && r.phase==Battle && !resultAt &&
       battle.stalledWin(clockFrame,resultState)){
        printf("Odyssey: recovering stalled victory, retired mask %x\n",battle.retired);
        finish(true);
    }
    int t=clockFrame-sceneSince;
    if(panel && r.phase==Transit && clockFrame-transitionAt>30){r.phase=Brief;persist();}

    autoPad=0;
    scoreVisible=false;
    if(scene!=0xe || resultState>=0 || !applied)guestHud=false;
    // Enter Free Battle once from the initial, unobstructed Mode Select.
    // Never send menu input on a later visit or after a stack change.
    if(next==ROT_PARTY_START && !routed && !loaded && od_role()){
        routed=routing=true;
        printf("Odyssey: opening party menu\n");
    }
    if(routing){
        if(next!=ROT_PARTY_START || t>=230)routing=false;
        else if(t>=116 && t<121)autoPad=0x20;
        else if(t>=157 && t<162)autoPad=0x4000;
    }
    gradeDriving=false;
    if(scene!=0xe || r.phase!=Battle){
        scoreBridge=false;resultAt=menuAt=0;
    }else if(resultState>=4){
        if(od_role() && pairSerial && !scoreBypass){
            if(!gradeAt){
                gradeAt=clockFrame;
                printf("Odyssey: grade %u, local points %d, outcome %d\n",pairSerial,points,battle.result());
                if(od_role()==2)od_publish(OD_GRADE,&pairSerial,sizeof pairSerial);
            }
            if(od_role()==1){
                unsigned peer=0;
                bool ready=od_receive(OD_GRADE,&peer,sizeof peer) && peer==pairSerial;
                if(grade.host(pairSerial,points,ready,resultState>=5)){
                    grade.result.reinforce=battle.result()>0 && r.wave+1<r.waves();
                    od_publish(OD_RESULT,&grade.result,sizeof grade.result);
                }
            }
            if(grade.result.valid(pairSerial))roundPoints=grade.result.points;
            gradeDriving=resultState==4;
            if(gradeDriving && (grade.pulse(clockFrame-gradeAt) ||
                (clockFrame-gradeAt>480 && (clockFrame-gradeAt)%22<4)))autoPad=0x4000;
        }else if(points>=0)roundPoints=points;
        scoreVisible=resultState==4 && points>=0;
        // Let the player read the native grade and advance it. From the
        // points popup on, cover the rematch prompts with a running tally.
        if(resultState>=5 && !scoreBypass){
            if(!resultAt){
                resultAt=clockFrame;
                printf("Odyssey: score %d, run %llu\n",roundPoints,(unsigned long long)r.score+roundPoints);
            }
            scoreBridge=true;
            const int age=clockFrame-resultAt;
            if(menuState==2 && !menuAt){
                menuAt=clockFrame;
                printf("Odyssey: leaving results via Character Select\n");
            }
            if(!menuAt && resultState==5 && age%22>=10 && age%22<14)autoPad=0x4000;
            if(menuAt && menuState==2){
                int f=clockFrame-menuAt;
                if(f>=17 && f<21)autoPad=0x40;
                else if(f>=29 && f<33)autoPad=0x4000;
                else if(f>=51 && f<55)autoPad=0x10;
                else if(f>=62 && f<66)autoPad=0x4000;
            }
            if(age>230 || (menuAt && clockFrame-menuAt>117)){
                scoreBridge=false;scoreBypass=true;autoPad=0;
                printf("Odyssey: returning result controls to player\n");
            }
        }
    }
    const bool staging=scene==0x7c || scene==0x1b;
    if(od_role()==1 && staging && !offered && (!pending || waitAck)){
        PairChoice choice{};
        if(od_receive(OD_CHOICE,&choice,sizeof choice) && choice.valid(pairSerial+1)){
            guestHero=choice.fighter;guestLook=choice.look;
            if(waitAck && pending){
                PairRound descriptor=PairRound::from(r,++pairSerial);
                od_publish(OD_PLAN,&descriptor,sizeof descriptor);
                offered=true;
            }
        }else guestHero=-1;
    }
    if(guestMenu()){
        panel=true;continuing=false;
        PairRound offer{};
        if(t>12 && lockedIn && od_receive(OD_PLAN,&offer,sizeof offer) &&
           chosen.valid(offer.serial) && offer.serial==pairSerial+1 &&
           offer.partner==chosen.fighter && offer.costume==chosen.look && offer.unpack(r)){
            lockedIn=false;
            pairSerial=offer.serial;
            od_publish(OD_ACK,&pairSerial,sizeof pairSerial);
            hide=false;arm();
            printf("Odyssey: received party round %u\n",pairSerial);
        }
    }
    if(od_role()==1 && pending && waitAck){
        unsigned ack=0;
        if(offered && od_receive(OD_ACK,&ack,sizeof ack) && ack==pairSerial){
            waitAck=false;offered=false;
            printf("Odyssey: guest accepted round %u\n",ack);
        }else{
            started=clockFrame;
            launch=std::chrono::steady_clock::now();
        }
    }
    if(panel && r.phase==Brief && !pending && !browsing && !inventory && !dressing &&
       continuing && (scene==0x1b || scene==0x7c)){
        if(!nextAt)nextAt=clockFrame+60;
        if(nextAt>0 && clockFrame>=nextAt)arm();
    }
    if(pending){
        const int age=clockFrame-started;
        if((age>1250 || elapsed()>(od_role()?60000:11000)) && scene!=0x12 && scene!=0xe){
            manual=applied;pending=false;panel=false;hide=true;
            if(!applied){r.phase=Brief;persist();}
            printf("Odyssey: released menu to player after %d ms\n",elapsed());
        }else if(scene==0x7c && age>=3 && age<8)autoPad=0x4000;
        else if(scene==0x1b){
            int f=std::min(t,age);
            if(f>=168 && f<173)autoPad=8; // Options > Select the rest
            if(f>=190 && f<195)autoPad=0x10;
            if(f>=209 && f<214)autoPad=0x4000;
        }else if(scene==0x1d && t>=8){
            if(!applied && apply(address,base)){applied=true;stageAt=clockFrame;}
            if(applied){
                int f=clockFrame-stageAt-150;
                int count=std::min(r.stage,M-r.stage);
                if(f>=0 && f<34*count && f%34<5)autoPad=r.stage<=M/2?0x20:0x80;
                if(f>=34*count+14 && (f-34*count-14)%55<5)autoPad=0x4000;
            }else if(t>105){pending=false;panel=true;r.phase=Brief;feedback=2;}
        }
    }
    if(od_role()){
        unsigned n=(scene==0xe && r.phase==Battle && applied && !gradeAt && !resultAt)?pairSerial:0;
        if(pairBattle.exchange(n)!=n)od_publish(OD_BATTLE,&n,sizeof n);
    }
    fastMenu.store(pending && !waitAck && (scene==0x7c || scene==0x1b || scene==0x1d),std::memory_order_relaxed);
    refresh();
}
extern "C" int rot_active_allies(){
    std::lock_guard lk(gate);
    if(scene!=0xe || !applied || r.phase!=Battle || panel || scoreBridge || scoreVisible || resultAt)
        return 0;
    return battle.team.friends;
}
extern "C" int rot_input(uint32_t* buttons){
    std::lock_guard lk(gate);
    int b=int(*buttons),press=b&~inputLast;inputLast=b;
    if(routing){
        if(press&0x2000){routing=false;autoPad=0;hide=true;refresh();}
        *buttons=autoPad;return 1;
    }
    if(gradeDriving){*buttons=autoPad;return 1;}
    if(scoreBridge){
        if(!od_role() && (press&0x2000)){scoreBridge=false;scoreBypass=true;autoPad=0;hide=true;refresh();}
        *buttons=autoPad;return 1;
    }
    if(hide){if(!b)hide=false;*buttons=0;return 1;}
    if(pending){
        if((press&0x2000) && (!od_role() || (waitAck && !offered)) && (scene==0x1b||scene==0x1d||scene==0x7c)){
            waitAck=false;
            fastMenu=false;manual=applied;pending=false;panel=false;hide=true;autoPad=0;
            if(!applied){r.phase=Brief;persist();}
        }
        *buttons=autoPad;return 1;
    }
    if(od_role()==2 && (guestMenu() || panel)){
        if(guestMenu() && panel && !lockedIn && press && clockFrame-sceneSince>12){
            int d=!!(press&0x20)-!!(press&0x80),v=!!(press&0x40)-!!(press&0x10);
            int& hero=partnerPick.hero;
            if(!dressing){
                hero=portraitStep(hero,d,v);
                if(press&0xc00)hero=(hero+(press&0x800?1:-1)+Count)%Count;
                if(press&0x4000){dressing=true;fitting=partnerPick.outfits[hero];}
            }else{
                int n=looks(hero);
                fitting=Palettes*((fitting/Palettes+d+n)%n)+(fitting%Palettes+v+Palettes)%Palettes;
                if(press&0x2000)dressing=false;
                else if(press&0x4000){
                    partnerPick.outfits[hero]=fitting;
                    chosen={pairSerial+1,uint8_t(hero),uint8_t(fitting)};
                    od_publish(OD_CHOICE,&chosen,sizeof chosen);
                    dressing=false;lockedIn=true;
                    printf("Odyssey: guest ready %s costume %d for round %u\n",characters[hero].name,fitting,chosen.serial);
                }
            }
        }
        *buttons=0;return 1;
    }
    if(!panel){
        if(scene==0x7c && (press&0x8000)){panel=true;feedback=0;refresh();}
        else return 0;
    }else if(press){
        bool ok=press&0x4000,back=press&0x2000,tri=press&0x1000,sq=press&0x8000;
        int d=(press&0x20?1:0)-(press&0x80?1:0);
        int v=(press&0x40?1:0)-(press&0x10?1:0);
        int dir=d?d:v;
        feedback=0;
        if(nextAt>0 && r.phase==Brief){
            nextAt=-1;
            if(back){*buttons=0;return 1;}
        }
        if(dressing){
            int count=looks(r.hero);
            fitting=Palettes*((fitting/Palettes+d+count)%count)+(fitting%Palettes+v+Palettes)%Palettes;
            if(back)dressing=false;
            else if(ok){r.outfits[r.hero]=fitting;dressing=false;persist();}
        }else if(inventory){
            bagIndex=(bagIndex+dir+Total)%Total;
            if(back||tri)inventory=false;
            if(ok){if(r.use(vault,bagIndex)){feedback=1;inventory=false;persist();}else feedback=3;}
        }else if(archive){
            if(back)archive=false;
            if(profile.fallen)archiveIndex=(archiveIndex+dir+profile.fallen)%profile.fallen;
            if(ok){if(profile.recall(archiveIndex)){archive=false;page=0;persist();}else feedback=3;}
        }else if(r.phase==Setup || browsing){
            auto& pick=browsing?draft:r;
            auto begin=[&](){
                if(browsing){profile.archive();r=draft;browsing=false;}
                confirmNew=false;continuing=false;nextAt=0;page=0;
                r.start(uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count()));persist();
            };
            if(confirmNew){
                if(back)confirmNew=false;
                else if(ok)begin();
            }else if(back){
                if(page==2)page=0;
                else if(browsing)browsing=false;
                else {panel=false;hide=true;}
            }else if(sq&&!browsing){archive=true;archiveIndex=0;}
            else if(tri&&!browsing){inventory=true;bagIndex=0;}
            else {
                if(page==2){
                    pick.hero=portraitStep(pick.hero,d,v);
                    if(press&0xc00)pick.hero=(pick.hero+(press&0x800?1:-1)+Count)%Count;
                }else{
                    if(v){
                        constexpr int rows[]={0,1,3};
                        page=rows[((page==3?2:page)+v+3)%3];
                    }
                    if(page==3 && d)pick.includeRemixes=1-pick.includeRemixes;
                    if(page==0 && d)pick.route=1-pick.route;
                    if(page==1 && d)pick.level=(pick.level+d+4)%4;
                }
                if(ok){
                    if(pick.route==Follow && page!=2)page=2;
                    else if(browsing)confirmNew=true;
                    else begin();
                }
            }
        }else if(tri && (r.phase==Brief || r.phase==Reward)){
            inventory=true;bagIndex=0;
        }else switch(r.phase){
        case Brief:
            if(dir){dressing=true;fitting=r.outfits[r.hero];break;}
            if(back){continuing=false;panel=false;hide=true;persist();}
            if(sq && (b&0x300)==0x300){r.phase=Dead;profile.archive();persist();break;}
            if(sq){draft=Run{};draft.route=Follow;draft.hero=r.hero;draft.level=r.level;browsing=true;page=0;break;}
            if(ok){
                if(scene==0x7c||scene==0x1b)arm();
                else{panel=false;hide=true;persist();}
            }
            break;
        case Items:case Reward:
            r.pick=(r.pick+dir+3)%3;
            if(ok){
                if(r.phase==Items)r.loot(vault);else r.take();
                if(r.phase==Transit){transitionAt=clockFrame;nextAt=0;}
                persist();
            }break;
        case Transit:if(ok){r.phase=Brief;persist();}break;
        case Report:
            if(dir)r.pick=1-r.pick;
            if(ok)finish(r.pick==1);
            if(back){r.phase=Brief;feedback=0;persist();}
            break;
        case Recover:
            if(ok){r.use(vault,Arrow);nextAt=0;persist();}
            if(back){r.phase=Dead;profile.archive();persist();}
            break;
        case Dead:
            if(ok||back){r=Run{};page=0;persist();}
            break;
        default:break;
        }
        refresh();
    }
    *buttons=0;return 1;
}
extern "C" void rot_knockout(unsigned id){
    std::lock_guard lk(gate);
    if(scene==0xe && applied && r.phase==Battle && id<4){
        battle.knockout(id);
        printf("Odyssey: KO slot %u, retired mask %x, result %d\n",id,battle.retired,battle.result());
    }
}
extern "C" float rot_life(unsigned id,float hp){
    std::lock_guard lk(gate);
    if(hp<(timeBonuses?24000:12000) || !applied || (r.phase!=Armed && r.phase!=Battle))return hp;
    if(r.phase==Armed){manual=false;pending=false;panel=false;battleAt=clockFrame;refresh();}
    return battle.init(r,id,hp);
}
extern "C" float rot_tick(unsigned id,float hp,unsigned hz,unsigned action,float* pos){
    std::lock_guard lk(gate);
    if(r.phase!=Battle)return hp;
    if(!id)battle.movement(r,action,pos);
    float value=battle.tick(r,id,hp,hz);
    if(id>=4 || !pos || !pairBattle.load() || !(battle.mask&(1<<id)))return value;
    auto& life=battle.life[id];
    if(id==1 && od_role()==2 && !resultAt && !scoreVisible)
        guestHud=od_in_fight(pairSerial)!=0;
    if(od_actor_frame(pairSerial,id,life.max,&value,pos,action)){
        life.hp=value;
        life.x=pos[0];life.y=pos[1];
    }
    return value;
}
extern "C" unsigned rot_bonus(unsigned id,int erase){
    std::lock_guard lk(gate);
    return id==0 && r.phase==Battle?unsigned(r.ranks[erase?Erase:Time]):0;
}
// Bizarre Odyssey. Draw on a 1920 x 1080 safe area, even on ultrawide displays.
static ImFont *poster=nullptr,*bold=nullptr;
static void initType(ImGuiIO& io){
#ifdef _WIN32
    char sys[MAX_PATH]{};
    auto length=GetWindowsDirectoryA(sys,MAX_PATH);
    if(!length || length>=MAX_PATH)return;
    auto font=[&](const char* name)->ImFont*{
        std::string path=std::string(sys)+"/Fonts/"+name;
        if(GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES)return nullptr;
        return io.Fonts->AddFontFromFileTTF(path.c_str(),24.f);
    };
    poster=font("georgiab.ttf");bold=font("georgia.ttf");
#else
    (void)io;
#endif
}

struct Art {
    struct Entry {uint32_t id,x,y,w,h;};
    std::array<Entry,128+Count> uv{};
    ImTextureData *atlas=nullptr,*actors[2]{};
    int active[2]={-1,-1};
    std::ifstream stream,skins,palettes;
    // The game supplies one neutral shop render per outfit. Sample the
    // installed color volume with trilinear filtering for variants B-D.
    std::vector<unsigned char> backdrop;
    bool shade(unsigned char* pixels,int thumb,int color){
        if(!color)return true;
        if(!palettes.is_open())return false;
        constexpr int bytes=512*512*4;
        if(backdrop.empty()){
            // Identify recurring pixels of the blue shop background.
            std::vector<unsigned char> sample(bytes);
            backdrop.assign(bytes,0);
            for(int i:{0,13,28,51,72,83,109,121,133,142,151}){
                skins.clear();skins.seekg(4+std::streamoff(i)*bytes);
                if(!skins.read((char*)sample.data(),bytes))continue;
                for(int j=0;j<bytes;j+=4){
                    if(sample[j+2]<sample[j]+22 || sample[j+1]<sample[j]+6)continue;
                    if(!backdrop[j+3] || sample[j+2]>backdrop[j+2]){
                        memcpy(backdrop.data()+j,sample.data()+j,4);
                    }
                }
            }
        }
        unsigned char lut[17*17*17*9];
        palettes.clear();palettes.seekg(4+std::streamoff(thumb)*sizeof(lut));
        if(!palettes.read((char*)lut,sizeof(lut)))return false;
        for(int j=0;j<bytes;j+=4){
            auto* rgb=pixels+j;
            auto* bg=backdrop.data()+j;
            if(bg[3] && std::abs(int(bg[0])-rgb[0])+std::abs(int(bg[1])-rgb[1])+std::abs(int(bg[2])-rgb[2])<32)continue;
            if(j/4%512<8 || j/4%512>503 || j<512*4*8 || j>=512*4*504)continue;
            const int pos=((rgb[0]>>4)*289+(rgb[1]>>4)*17+(rgb[2]>>4))*9+3*(color-1);
            const float u=(rgb[0]&15)/16.f,v=(rgb[1]&15)/16.f,w=(rgb[2]&15)/16.f;
            for(int k=0;k<3;k++){
                const auto* cell=lut+pos+k;
                auto z=[&](int off){return cell[off]+w*(cell[off+9]-cell[off]);};
                auto y=[&](int off){return (1-v)*z(off)+v*z(off+153);};
                rgb[k]=(unsigned char)((1-u)*y(0)+u*y(2601)+.5f);
            }
        }
        return true;
    }
    ImTextureData* samples[3]{};
    int pictured[3]={-1,-1,-1};
    ImTextureData* costume(int slot,int thumb,int color){
        if(!skins.is_open())return nullptr;
        auto& tex=samples[slot];
        int key=thumb*Palettes+color;
        if(pictured[slot]==key)return tex;
        bool fresh=!tex;
        if(fresh){tex=IM_NEW(ImTextureData)();tex->Create(ImTextureFormat_RGBA32,512,512);}
        constexpr int pixels=512*512*4;
        skins.clear();skins.seekg(4+std::streamoff(thumb)*pixels);
        if(!skins.read((char*)tex->Pixels,pixels)){
            if(fresh){IM_DELETE(tex);tex=nullptr;}
            pictured[slot]=-1;return nullptr;
        }
        shade(tex->Pixels,thumb,color);
        if(fresh)ImGui::RegisterUserTexture(tex);
        else if(tex->Status==ImTextureStatus_OK){
            tex->UpdateRect={0,0,512,512};tex->Updates.push_back(tex->UpdateRect);
            tex->Status=ImTextureStatus_WantUpdates;
        }
        pictured[slot]=key;return tex;
    }
    std::streamoff base=0;
    bool attempted=false;
    void open(){
        if(attempted)return;
        attempted=true;
#ifdef ODYSSEY_PREVIEW
        palettes.open("dist/RushNative/bin/odyssey-palettes.bin",std::ios::binary);
        skins.open("dist/RushNative/bin/odyssey-skins.bin",std::ios::binary);
        stream.open("dist/RushNative/bin/odyssey-art.bin",std::ios::binary);
#elif defined(_WIN32)
        wchar_t path[32768]{};
        if(!GetModuleFileNameW(nullptr,path,32768))return;
        palettes.open(std::filesystem::path(path).parent_path()/"odyssey-palettes.bin",std::ios::binary);
        skins.open(std::filesystem::path(path).parent_path()/"odyssey-skins.bin",std::ios::binary);
        stream.open(std::filesystem::path(path).parent_path()/"odyssey-art.bin",std::ios::binary);
#endif
        char tag[4];
        if(!palettes.read(tag,4)||memcmp(tag,"PAL1",4))palettes.close();
        if(!skins.read(tag,4)||memcmp(tag,"SKN1",4))skins.close();
        uint32_t hdr[3];
        if(!stream.read((char*)hdr,12)||hdr[0]!=0x31484f45||hdr[1]>uv.size()||hdr[2]!=Count){
            printf("Odyssey: local artwork cache unavailable\n");return;
        }
        auto data=IM_NEW(ImTextureData)();
        data->Create(ImTextureFormat_RGBA32,4096,4096);
        for(unsigned j=0;j<hdr[1];j++){
            Entry e{};
            if(!stream.read((char*)&e,sizeof e)||e.id>=uv.size()||e.x>=4096||e.y>=4096||
               e.w>4096-e.x||e.h>4096-e.y){IM_DELETE(data);return;}
            uv[e.id]=e;
            for(unsigned i=0;i<e.h;i++)
                if(!stream.read((char*)data->GetPixelsAt(e.x,e.y+i),4*e.w)){IM_DELETE(data);return;}
        }
        base=stream.tellg();
        ImGui::RegisterUserTexture(data);atlas=data;
        printf("Odyssey: loaded %u menu sprites, %u character illustrations\n",hdr[1],hdr[2]);
    }
    ImTextureData* actor(int slot,int id){
        if(!atlas||id<0||id>OverHeaven)return nullptr;
        auto& t=actors[slot];
        if(active[slot]==id)return t;
        bool create=!t;
        if(create){t=IM_NEW(ImTextureData)();t->Create(ImTextureFormat_RGBA32,1024,1024);}
        constexpr int bytes=1024*1024*4;
        stream.clear();stream.seekg(base+id*bytes);
        if(!stream.read((char*)t->Pixels,bytes)){
            if(create){IM_DELETE(t);t=nullptr;}
            active[slot]=-1;return nullptr;
        }
        if(create)ImGui::RegisterUserTexture(t);
        else if(t->Status==ImTextureStatus_OK){
            t->UpdateRect={0,0,1024,1024};t->Updates.push_back(t->UpdateRect);
            t->Status=ImTextureStatus_WantUpdates;
        }
        active[slot]=id;return t;
    }
};
static void draw(){
    std::lock_guard lk(gate);
    bool loading=pending||(r.phase==Battle && scene==0x12);
    if(!routing&&!guestHud&&!catchUp&&!gradeDriving&&!scoreVisible&&!scoreBridge&&!panel&&!loading&&scene!=0x7c)return;
    static Art art;
    art.open();
    auto list=ImGui::GetForegroundDrawList();
    auto size=ImGui::GetIO().DisplaySize;
    float s=std::min(size.x/1920,size.y/1080),ox=(size.x-1920*s)/2,oy=(size.y-1080*s)/2;
    if(s<=0)return;
    constexpr unsigned white=IM_COL32_WHITE,ink=IM_COL32(13,7,8,255),gold=IM_COL32(255,227,104,255);
    auto p=[&](float x,float y){return ImVec2(ox+s*x,oy+s*y);};
    auto pic=[&](int n,float x,float y,float w,float h,float a=0,float b=0,float u=0,float v=0,unsigned tint=IM_COL32_WHITE){
        if(!art.atlas)return;
        auto e=art.uv[n];if(!e.w)return;
        if(!u)u=e.w;if(!v)v=e.h;
        list->AddImage(art.atlas->GetTexRef(),p(x,y),p(x+w,y+h),
          {(e.x+a+.5f)/4096,(e.y+b+.5f)/4096},{(e.x+a+u-.5f)/4096,(e.y+b+v-.5f)/4096},tint);
    };
    auto model=[&](int id,float x,float y,float d,int side=0){
        if(auto* t=art.actor(side,id))list->AddImage(t->GetTexRef(),p(x,y),p(x+d,y+d));
    };
    auto label=[&](float x,float y,float h,const std::string& str,float width,unsigned color=IM_COL32_WHITE,bool center=false,bool heavy=false){
        auto* font=heavy?poster:bold;if(!font)font=ImGui::GetFont();
        auto length=font->CalcTextSizeA(h*s,FLT_MAX,0,str.c_str()).x/s;
        float scale=std::min(1.f,width/std::max(length,1.f));
        if(center)x-=length*scale*.5f;
        auto textAt=[&](float dx,float dy,unsigned c){
            int start=list->VtxBuffer.Size;
            list->AddText(font,h*s,p(x+dx,y+dy),c,str.c_str());
            if(scale<1.f)for(int k=start;k<list->VtxBuffer.Size;k++){
                float& z=list->VtxBuffer[k].pos.x;z=ox+x*s+(z-ox-x*s)*scale;
            }
        };
        if(color!=ink){float d=h*.045f;textAt(d,d*1.5f,ink);textAt(-d,d,ink);textAt(-d,-d,ink);textAt(d,-d,ink);}
        textAt(0,0,color);
    };
    auto bar=[&](float y,bool on,float w=1110,float h=82){
        pic(15,w,y,-w,h,28,on?111:18,753,on?78:63,on?IM_COL32(255,255,255,195):IM_COL32(255,255,255,165));
    };
    auto face=[&](int id,float x,float y,float d){
        if(id<0)return;
        int ring=parts[id]-1;
        pic(128+id,x+d*.044f,y+d*.044f,d*.912f,d*.912f);
        pic(122,x,y,d,d,ring%3*120,ring/3*136+8,120,120);
    };
    if(catchUp){
        bar(46,true,1350,90);
        label(85,58,51,"Host finished   /   Options > Character Select to rejoin",1180,gold);
        return;
    }
    if(guestHud && !scoreVisible && !scoreBridge && !panel && !loading){
        const auto& hp=battle.life[1];
        if(hp.max<=0 || guestHero<0 || guestHero>=Count)return;
        float f=std::clamp(hp.hp/hp.max,0.f,1.f);
        auto slab=[&](float l,float y,float w,float h,unsigned color){
            list->AddQuadFilled(p(l+12,y),p(l+w+12,y),p(l+w,y+h),p(l,y+h),color);
        };
        slab(68,42,442,77,ink);
        slab(73,46,432,68,IM_COL32(36,21,68,242));
        slab(143,49,65,36,gold);
        label(181,48,35,"2P",50,ink,true,true);
        label(228,46,37,characters[guestHero].name,184,white,false,true);
        label(460,49,30,fmt::format("{}%",int(f*100+.5f)),77,gold,true,true);
        slab(139,89,348,21,ink);
        if(f>0)slab(142,92,342*f,15,f>.25f?IM_COL32(91,234,153,255):IM_COL32(255,85,91,255));
        for(int i=1;i<10;i++)list->AddLine(p(154+i*34.2f,92),p(142+i*34.2f,107),ink,2*s);
        face(guestHero,48,26,107);
        return;
    }
    if(routing){
        list->AddRectFilled({0,0},size,ink);
        pic(7,0,0,1920,1080);
        pic(100,-120,566,2164,514);
        bar(439,true,1470,148);
        label(918,451,111,"Bizarre Odyssey",1010,gold,true,true);
        label(918,615,44,od_role()==1?"Opening your run":"Opening fighter select",940,white,true,true);
        return;
    }
    auto itemArt=[&](int item,float x,float y,float d){
        if(item==Arrow||item==Pizza||item==Stone){
            pic(item==Arrow?125:item==Pizza?126:127,x-d*.6f,y-d*.54f,d*1.2f,d*1.08f);
        }else face(item==Disc?Pucci:item==Camera?Old:Bruno,x-d*.49f,y-d*.49f,d*.98f);
    };
    auto button=[&](int key,float x,float y,float d){
        if(key<4)pic(78,x,y,d,d,92*key,2,91,91);
        else pic(78,x,y,d,d,414,0,98,98);
    };
    auto tally=[](uint64_t total){
        auto text=std::to_string(total);
        for(int i=int(text.size())-3;i>0;i-=3)text.insert(i,",");
        return text;
    };
    const bool partyGrade=od_role() && (gradeDriving || scoreBridge);
    if(scoreVisible&&!scoreBridge && !partyGrade){
        pic(39,1920,26,-671,93);
        label(1600,45,47,fmt::format("Run Score    {}",tally(r.score+roundPoints)),545,gold,true,true);
        return;
    }
    const bool picking=guestMenu() && panel && !loading && !scoreBridge;
    if(od_role()==2 && panel && !loading && !scoreBridge && !picking){
        bar(599,false,1010,75);
        label(102,609,48,"PARTY    /    Waiting for host to choose a fight",904,gold);
        return;
    }
    if(!partyGrade&&!scoreBridge&&!panel&&!loading){
        bar(599,false,941,75);button(3,94,611,53);
        label(158,609,55,"Bizarre Odyssey",690);return;
    }
    list->AddRectFilled({0,0},size,IM_COL32(0,23,39,255));
    pic(7,0,0,1920,1080);
    // Crop the calendar, gate and statues separately from the Free Battle sheet.
    pic(5,2,666,1152,414,966,1175,1152,489);
    pic(5,170,386,492,281,1134,845,492,331);
    pic(5,1518,131,402,851,1740,21,457,933);
    pic(5,171,661,442,540,503,1098,462,550);
    pic(5,247,545,237,117,582,980,247,119);
    pic(5,1218,492,394,638,38,980,390,665);
    list->AddRectFilled(p(0,0),p(1920,1080),IM_COL32(2,6,23,79));
    pic(101,-308,0,2120,529);
    pic(3,0,0,804,77);
    pic(99,0,3,1190,113);
    pic(5,0,-99,1244,199,20,24,1700,275);
    pic(5,85,32,172,239,284,669,208,292);
    for(int k=0;k<3;k++)pic(5,244+k*183.f,83,186,171,540,724,256,212);
    // Original Free Battle title lettering, stored in pieces on the English title sheet.
    auto pivot=p(176,137);
    int start=list->VtxBuffer.Size;
    pic(14,75,34,194,215,4,9,177,192);
    for(int k=start;k<list->VtxBuffer.Size;k++){
        auto& pos=list->VtxBuffer[k].pos;float x=pos.x-pivot.x,y=pos.y-pivot.y;
        pos={pivot.x+.42f*x-.9075f*y,pivot.y+.9075f*x+.42f*y};
    }
    pic(14,233,77,134,113,227,46,140,117);
    pic(14,347,68,93,98,451,52,94,96);
    pic(14,446,57,147,143,12,218,164,162);
    pic(14,571,48,165,135,204,228,179,149);
    pic(14,723,31,122,150,433,214,140,177);
    pic(100,-120,566,2164,514);
    pic(5,639,919,1281,187,20,24,1700,275);
    auto title=[&](const std::string& name,const std::string& desc){
        list->AddQuadFilled(p(916,92),p(1810,92),p(1855,181),p(874,181),ink);
        list->AddQuadFilled(p(874,181),p(1855,181),p(1810,270),p(916,270),ink);
        unsigned tan=IM_COL32(224,195,134,255);
        list->AddQuadFilled(p(919,97),p(1807,97),p(1849,181),p(880,181),tan);
        list->AddQuadFilled(p(880,181),p(1849,181),p(1807,265),p(919,265),tan);
        pic(38,883,65,535,88);
        label(1150,87,36,name,320,ink,true,true);
        label(955,162,38,desc,656,ink,false,true);
        face(Valentine,1640,104,190);
    };
    auto help=[&](std::string msg){
        if(saveError)msg="Unable to save this run.";
        else if(feedback==3)msg="This item is unavailable right now.";
        else if(feedback==1)msg="Item used.";
        else if(feedback==2)msg="Fighter selection failed. Return to 1P vs COM and retry.";
        pic(39,0,869,965,101);pic(39,1920,869,-965,101);
        label(960,893,42,msg,1734,white,true);
    };
    auto featured=[&](int id,bool random=false){
        model(id,991,256,596);
        pic(90,941,625,782,265);
        label(1320,726,59,random?"Random":characters[id].name,502,white,true,true);
    };
    auto keys=[&](std::initializer_list<std::pair<int,const char*>> a){
        auto spacing=[&](const char* t){
            auto* f=bold?bold:ImGui::GetFont();
            return f->CalcTextSizeA(39*s,FLT_MAX,0,t).x/s;
        };
        float width=46;
        for(auto& [key,t]:a)width+=93+spacing(t);
        float x=1854-width;
        pic(32,x-163,943,170,103,0,0,100,128,IM_COL32(255,244,135,255));
        pic(32,x+6,943,width-89,103,105,0,47,128,IM_COL32(255,244,135,255));
        pic(32,1854-85,943,102,103,155,0,101,128,IM_COL32(255,244,135,255));
        for(auto& [key,t]:a){
            button(key,x,970,49);label(x+56,973,39,t,spacing(t)+1,ink);x+=93+spacing(t);
        }
    };
    if(scoreBridge || partyGrade){
        title(partyGrade?"Party Score":"Run Score",fmt::format("Chapter {}     {}",r.floor,r.fight().name));
        featured(r.hero);
        if(partyGrade && !grade.result.valid(pairSerial)){
            bar(450,true,1220,110);
            label(146,468,58,"Waiting for the host's score",958,gold);
            return;
        }
        const int elapsed=std::max(0,clockFrame-(partyGrade?gradeAt:resultAt));
        float f=std::clamp((elapsed-5)/36.f,0.f,1.f);
        uint64_t earned=uint64_t(roundPoints*(1.f-(1.f-f)*(1.f-f))+.5f);
        label(146,345,51,"Previous",450);
        label(795,345,55,tally(r.score),448,white,true);
        label(146,450,51,"Battle Score",448);
        label(795,450,55,fmt::format("+ {}",tally(roundPoints)),448,gold,true);
        bar(585,true,1220,110);
        label(146,602,65,"Run Score",454);
        label(795,599,69,tally(r.score+earned),463,gold,true,true);
        if(partyGrade)help(grade.result.reinforce?"Reinforcements incoming! Your fighters carry over.":"Returning to the party...");
        else help(battle.result()<0?"Battle over":r.wave+1<r.waves()?"Choose an upgrade and item before the next wave.":"Choose your rewards next.");
        if(!od_role())keys({{0,"Manual results"}});
        return;
    }
    if(archive||inventory){
        int cur=archive?archiveIndex:bagIndex,n=archive?profile.fallen:int(Total);
        title(archive?"Fallen Fighters":"Inventory",archive?"Use a Memory Disc to restore a run.":"Items carry over between runs.");
        featured(archive&&n?profile.past[cur].hero:r.hero);
        if(!n){bar(443,false);label(155,456,56,"No fallen fighters",800);}
        for(int j=0;j<n;j++){
            float y=320+j*(archive?130.f:90.f);
            bar(y,cur==j,1200,archive?114:71);
            if(archive){
                auto& z=profile.past[j];
                face(z.hero,83,y+3,107);
                label(215,y+2,50,characters[z.hero].name,500);
                label(219,y+61,35,fmt::format("{}    /    {} pts",z.fight().name,tally(z.score)),690,gold);
                label(746,y+16,48,fmt::format("Ch. {}",z.floor),195);
            }else{
                itemArt(j,132,y+35,68);label(193,y+8,51,relics[j],559);
                label(771,y+10,48,fmt::format("x {}",vault.bag[j]),190,gold);
            }
        }
        help(archive?fmt::format("Memory Discs held    {}",vault.bag[Disc]):uses[cur]);
        keys({{4,"Select"},{1,archive?"Restore":"Use"},{0,"Back"}});return;
    }
    if(picking && lockedIn){
        title("Player 2 Ready","Waiting for the host to start the fight");
        featured(chosen.fighter);
        bar(393,true);label(150,401,62,characters[chosen.fighter].name,785);
        label(150,517,50,skinName(chosen.fighter,chosen.look),785,gold);
        help("Both players will load the same matchup automatically.");return;
    }
    if((picking && !dressing)||(!picking && (r.phase==Setup||browsing))){
        auto& a=picking?partnerPick:browsing?draft:r;
        bool random=a.route==Chronicle;
        if(confirmNew){
            title("New Run","Archive your current run and begin?");
            featured(a.hero);
            bar(398,true);label(157,409,53,"Start a new run",815);
            bar(498,false);label(157,509,53,fmt::format("Current fighter    {}",characters[r.hero].name),830);
            help("You will need a Memory Disc to return to the archived run.");
            keys({{1,"Archive and start"},{0,"Cancel"}});return;
        }
        if(picking||page==2){
            title("Character Select",picking?"Player 2     /     Pick your fighter":"Who will you take to the next world?");
            model(a.hero,1250,269,360);
            pic(90,1114,416,671,200);
            label(1443,483,58,characters[a.hero].name,480,white,true,true);
            bar(303,false,1071,80);
            label(140,312,57,fmt::format("Part {}     {}",parts[a.hero],characters[a.hero].name),750);
            bar(398,false,1171,74);bar(483,false,1171,74);
            auto special=[&](float y,Card c){
                label(140,y+4,42,c.name,402,gold);
                label(570,y+11,33,details[c.effect],554);
            };
            special(402,available(characters[a.hero].first));special(487,available(characters[a.hero].second));
            list->AddRectFilled(p(0,574),p(1920,881),IM_COL32(0,4,18,144));
            for(int row=0;row<3;row++)for(int j=rowStart[row];j<rowStart[row+1];j++){
                float x=77+(row==1?0:49)+(j-rowStart[row])*98,y=581+row*95;
                face(j,x,y,100);
            }
            int row=a.hero<17?0:a.hero<35?1:2;
            float x=77+(row==1?0:49)+(a.hero-rowStart[row])*98,y=581+row*95;
            pic(90,x-59,y-32,236,178);face(a.hero,x-15,y-15,132);
            pic(72,x+50,y+53,83,80);
            label(x+82,y+78,28,picking?"2P":"1P",39,ink,true,true);
            if(picking){
                help("Choose your partner fighter with the D-pad or L1 and R1.");
                keys({{4,"Select"},{1,"Costume"}});return;
            }
            help(Run::hasManga(a.hero)?fmt::format("{}     /     Choose a fighter with the D-pad or L1 and R1.",levels[a.level]):"No playable manga matchup. This fighter uses What If battles.");
            keys({{4,"Select"},{1,"Confirm"},{0,"Back"}});return;
        }
        title("Bizarre Odyssey","Choose how your adventure begins.");
        featured(random?Jotaro:a.hero,random);
        constexpr const char* grades[]={"Easy","Normal","Hard","Extreme"};
        constexpr const char* fields[]={"Run Type","Difficulty","Battles"};
        for(int j=0;j<3;j++){
            float y=310+103*j;
            bool focused=page==(j==2?3:j);
            bar(y,focused,1281,89);
            label(139,y+13,57,fields[j],333);
            const char* value=j==2?(a.includeRemixes?"Manga + What If":"Manga"):j==1?levels[a.level]:random?"Random Fights":"Custom Run";
            label(784,y+13,57,value,462,white,true);
            if(focused){pic(29,547,y+16,-58,58);pic(29,1021,y+16,58,58);}
        }
        bar(646,false,1108,74);
        label(141,657,46,"Best Record",343);
        label(785,657,46,fmt::format("{} cleared",vault.record[a.route][a.level]),408,gold,true);
        label(141,755,42,random?"A different fighter in every battle":"Choose from all 52 fighters",883);
        help(page==3?(a.includeRemixes?"Adds alternate lineups and full crews.":"Story matchups where available. Watch for breakouts and a secret boss."):
             page==1?fmt::format("{}    /    {}",levels[a.level],grades[a.level]):
             random?"Play random battles and earn upgrades for the whole roster.":"Keep your fighter, earn unique upgrades and cross into other Parts.");
        if(browsing)keys({{4,"Change"},{1,random?"Start":"Choose fighter"},{0,"Back"}});
        else keys({{4,"Change"},{1,random?"Start":"Choose fighter"},{2,"Items"},{3,"Archive"},{0,"Back"}});
        return;
    }
    auto chapter=fmt::format("Chapter {}",r.floor);
    if(!picking && r.phase==Transit){
        title("Funny Valentine","On to the next world!");
        featured(Valentine);
        bar(410,true);label(148,417,62,chapter,820);
        label(148,530,55,r.boss()?"A secret challenger!":r.breach?"Page Break":r.fight().name,774,gold);
        help(fmt::format("{}    /    Run Score   {}",maps[r.stage],tally(r.score)));keys({{1,"Continue"}});return;
    }
    if(dressing){
        int who=picking?partnerPick.hero:r.hero;
        int n=looks(who),selected=fitting/Palettes,color=fitting%Palettes;
        title("Costume Select",fmt::format("{}     {} of {}",characters[who].name,selected+1,n));
        for(int k=0;k<3;k++){
            if((n==1&&k!=1)||(n==2&&k==0))continue;
            int index=(selected+k-1+n)%n;
            float mid=n==2?688+(k-1)*588.f:960+(k-1)*568.f;
            float d=k==1?446:344,y=k==1?282:337;
            auto* tex=art.costume(k,wardrobe[who].first+index,color);
            list->AddRectFilled(p(mid-d/2-9,y-9),p(mid+d/2+9,y+d+9),ink);
            list->AddRectFilled(p(mid-d/2-5,y-5),p(mid+d/2+5,y+d+5),k==1?gold:white);
            if(tex)list->AddImage(tex->GetTexRef(),p(mid-d/2,y),p(mid+d/2,y+d),{0,0},{1,1},
                        k==1?white:IM_COL32(180,176,192,255));
            else face(who,mid-128,y+45,256);
            if(k==1&&n>1){
                pic(29,mid-d/2-12,y+190,-78,78);
                pic(29,mid+d/2+12,y+190,78,78);
            }
            label(mid,y+d+12,k==1?48:39,skinName(who,Palettes*index+color),478,k==1?gold:white,true,true);
        }
        for(int c=0;c<Palettes;c++){
            float x=960+(c-1.5f)*102;
            list->AddRectFilled(p(x-46,799),p(x+46,856),ink);
            if(c==color)list->AddRectFilled(p(x-42,803),p(x+42,852),gold);
            label(x,804,42,std::string(1,char('A'+c)),71,c==color?ink:white,true,true);
        }
        help(n>1?"Left / Right    Costume      Up / Down    Color      Colors are approximate.":"Up / Down    Color      This fighter has one costume. Colors are approximate.");
        keys({{4,"Change"},{1,picking?"Ready":"Equip"},{0,"Back"}});return;
    }
    if(r.phase==Brief||loading){
        title(r.boss()?"Secret Boss":r.breach?"Page Break":chapter,r.boss()?fmt::format("{}    /    Five upgrades for victory",chapter):fmt::format("{}Part {}    {}",r.fight().remix?"What If     ":"",r.fight().part,r.fight().name));
        auto team=r.lineup();
        for(int i=0;i<2;i++){
            int first=i?team.friends:0,id=team.ids[first],count=i?team.foes:team.friends;
            float x=i?1422:481;
            model(id,x-281,245,544,i);
            pic(90,x-405,552,801,290);
            label(x,661,63,id==OverHeaven?heaven.name:characters[id].name,546,id==OverHeaven?gold:white,true,true);
            if(count==1)label(x,766,42,id==OverHeaven?"Secret Boss":"Solo",340,white,true);
            for(int j=1;j<count;j++){
                int mate=team.ids[first+j];float mid=x+(count==2?0:j==1?-163:163);
                if(!i && od_role()==1 && guestHero<0){
                    label(mid,768,39,"P2    Selecting fighter",452,gold,true);continue;
                }
                face(mate,mid-157,743,97);
                if(!i && duo)label(mid+47,768,39,fmt::format("P2  {}",characters[mate].name),238,gold,true);
                else label(mid+47,768,41,characters[mate].name,211,white,true);
            }
        }
        pic(12,797,317,326,325);
        label(962,670,47,fmt::format("{} vs {}",team.friends,team.foes),300,gold,true,true);
        if(r.boss()||r.breach)label(962,722,35,fmt::format("{} upgrades",r.prizeCount()),310,gold,true,true);
        else if(r.waves()>1)label(962,722,35,fmt::format("Wave {} of {}",r.wave+1,r.waves()),310,white,true);
        label(962,782,33,fmt::format("HP  {}%     CPU  {}/5",int(r.carry*100+.5f),r.cpu()),340,white,true);
        label(962,825,32,fmt::format("{} pts",tally(r.score)),348,gold,true,true);
        if(loading){
            const char* what=waitAck?(offered?"Confirming lineup":"Waiting for Player 2 to choose a fighter"):scene==0x7c?"Opening battle":scene==0x1b?"Selecting fighters":scene==0x1d?"Selecting stage":"Loading";
            help(fmt::format("{}{}     {}",what,std::string((clockFrame/10)%3+1,'.'),maps[r.stage]));
            if(waitAck && !offered)keys({{0,"Back"}});
            else if(!od_role() && (scene==0x7c||scene==0x1b||scene==0x1d))keys({{0,"Manual setup"}});
        }else{
            std::string info=r.boss()?"Win five upgrades and five items.":r.breach?"Win three upgrades and three items.":levels[r.level];
            if(r.drop>=0)info=fmt::format("Found {}",relics[r.drop]);
            if(r.usedStone||r.usedTea)info=fmt::format("Equipped    {}    {}",r.usedStone?relics[Stone]:"",r.usedTea?relics[Tea]:"");
            if(nextAt>0)info=fmt::format("Next battle in {}",std::max(1,(nextAt-clockFrame+29)/30));
            help(fmt::format("{}     /     {}     /     {}",maps[r.stage],skinName(r.hero,r.outfits[r.hero]),info));
            if(nextAt>0)keys({{4,"Skin"},{1,"Fight now"},{2,"Items"},{0,"Pause countdown"}});
            else if(scene==0x7c||scene==0x1b)keys({{4,"Skin"},{1,"Fight"},{2,"Items"},{3,"New run"},{0,"Save and exit"}});
            else keys({{1,"Resume, then Options > Character Select"},{2,"Items"}});
        }
        return;
    }
    if(r.phase==Reward||r.phase==Items){
        bool item=r.phase==Items;
        title(item?"Choose an Item":"Choose an Upgrade",fmt::format("{}    {} pick{} left    /    {} pts",characters[r.hero].name,r.picks,r.picks==1?"":"s",tally(r.score)));
        for(int i=0;i<3;i++){
            int j=r.options[i];Card c=item?Card{relics[j],Force}:r.card(j);
            bool on=i==r.pick;
            float x=348+612*i,y=on?316:351;
            // The game's four-corner window, loot badges and support banners.
            auto window=[&](float l,float t,float w,float h){
                float edge=63;
                for(int a=0;a<3;a++)for(int b=0;b<3;b++){
                    float xs[]={l,l+edge,l+w-edge,l+w},ys[]={t,t+edge,t+h-edge,t+h},uv[]={26,86,141,202};
                    pic(53,xs[a],ys[b],xs[a+1]-xs[a],ys[b+1]-ys[b],uv[a],uv[b],uv[a+1]-uv[a],uv[b+1]-uv[b]);
                }
            };
            window(x-280,y,560,514);
            if(on)pic(90,x-257,y+3,523,258);
            if(item)itemArt(j,x,y+130,160);
            else if(j>=C)face(r.hero,x-86,y+45,172);
            else {
                constexpr int badges[]={4,11,13,21,12,10,20,14,1,13,13,0};
                int icon=badges[c.effect];
                pic(124,x-80,y+48,160,160,128*(icon%5),128*(icon/5),128,128);
            }
            pic(on?94:93,x-245,y+191,490,135,0,0,512,153);
            int first=list->VtxBuffer.Size;
            label(x,y+230,38,c.name,310,ink,true,true);
            for(int k=first;k<list->VtxBuffer.Size;k++){
                auto& pt=list->VtxBuffer[k].pos;
                pt.y-=(pt.x-ox-x*s)*.075f;
            }
            std::string desc=item?uses[j]:details[c.effect];
            if(!item&&c.effect==Dodge)desc=fmt::format("Avoid damage every {} hits.",std::max(3,12/(1+r.ranks[Dodge])));
            label(x,y+334,37,desc,470,white,true);
            label(x,y+410,39,item?fmt::format("Held    {}",vault.bag[j]):fmt::format("Rank {}    >    {}",r.ranks[c.effect],r.ranks[c.effect]+1),445,gold,true);
            if(on)pic(72,x-293,y+206,80,80);
        }
        help(r.drop>=0?fmt::format("Enemy drop     {}",relics[r.drop]):item?"Items carry over between runs.":"Your choice lasts for this run.");
        if(item)keys({{4,"Select"},{1,"Take item"}});
        else keys({{4,"Select"},{1,"Take upgrade"},{2,"Items"}});
        return;
    }
    bool report=r.phase==Report,recover=r.phase==Recover;
    title(report?"Battle Result":recover?"One More Chance":"End of the Road",fmt::format("{}    {} battles cleared",characters[r.hero].name,r.floor-1));
    featured(r.hero);
    label(147,680,57,fmt::format("Run Score     {}",tally(r.score)),832,gold,true,true);
    if(report){
        for(int i=0;i<2;i++){bar(389+i*106,r.pick==i);label(141,398+i*106,59,i?"Victory":"Defeat",650);}
        help("The result could not be read. How did the battle end?");
        keys({{4,"Select"},{1,"Confirm"},{0,"Replay"}});
    }else if(recover){
        bar(387,true);label(141,397,56,"Use a Beetle Arrow?",820);
        label(144,518,48,fmt::format("Arrows held     {}",vault.bag[Arrow]),810,gold);
        help("Retry this wave with full health.");keys({{1,"Revive"},{0,"End run"}});
    }else{
        bar(403,true);label(146,415,53,fmt::format("Personal best     {}",vault.record[r.route][r.level]),798);
        label(148,532,46,"Your items and record are saved.",758);
        help("Use a Memory Disc in the archive to return to this fight.");keys({{1,"Return to setup"}});
    }
}
} // namespace Rotation
