#pragma once
#include "rotation_battle.hpp"
#include <filesystem>
#include <fstream>
#include <type_traits>
namespace Rotation {
struct Profile {
    Vault vault;
    Run run;
    Run past[4]{};
    int fallen=0;
    void archive(){
        for(int i=3;i>0;i--)past[i]=past[i-1];
        past[0]=run;fallen=std::min(4,fallen+1);
    }
    bool recall(int n){
        if(n<0||n>=fallen || !vault.bag[Disc] || run.phase!=Setup)return false;
        --vault.bag[Disc]; run=past[n];
        if(run.phase!=Reward && run.phase!=Items){run.carry=1;run.phase=Brief;run.pick=0;}
        for(int i=n+1;i<fallen;i++)past[i-1]=past[i];
        --fallen;return true;
    }
    static bool valid(const Run& r){
        if(r.includeRemixes<0||r.includeRemixes>1)return false;
        if(r.phase==Setup)return r.hero>=0&&r.hero<Count && r.route>=0&&r.route<=1 && r.level>=0&&r.level<=3;
        if(!r.rng || !r.floor || r.hero<0 || r.hero>=Count || r.level<0 || r.level>3 ||
           r.route<0 || r.route>1 || r.side<0 || r.side>1 || r.encounter<0 || r.encounter>N ||
           (r.boss() && (r.side || r.breach)) || (r.breach!=0 && r.breach!=1) ||
           r.stage<0 || r.stage>=M || r.wave<0 || r.wave>=r.waves() || r.phase<0 || r.phase>Report ||
           r.pick<0 || r.pick>2 || !(r.carry>0 && r.carry<=1))return false;
        if((r.phase==Reward||r.phase==Items) && (r.picks<1 || r.picks>r.prizeCount()))return false;
        if(r.phase==Reward || r.phase==Items)for(auto o:r.options)if(o<0 || o>=(r.phase==Reward?C+2:Total))return false;
        return true;
    }
    uint32_t hash()const{
        auto bytes=reinterpret_cast<const unsigned char*>(this);
        uint32_t h=2166136261u;for(size_t i=0;i<sizeof(*this);i++)h=(h^bytes[i])*16777619u;
        return h;
    }
    bool save(const std::string& file)const{
        if(file.empty())return false;
        std::ofstream f(file+".tmp",std::ios::binary|std::ios::trunc);
        const uint32_t header[]={0x35433444u,sizeof(*this),hash()};
        f.write((const char*)header,sizeof header);f.write((const char*)this,sizeof(*this));f.close();
        if(!f)return false;
        std::error_code ec;
        if(std::filesystem::exists(file,ec)){
            std::filesystem::copy_file(file,file+".bak",std::filesystem::copy_options::overwrite_existing,ec);
            if(ec)return false;
        }
        std::filesystem::rename(file+".tmp",file,ec);
        return !ec;
    }
    bool load(const std::string& file){
        static_assert(std::is_trivially_copyable_v<Profile>);
        std::ifstream f(file,std::ios::binary);
        Profile p;uint32_t h[3];
        if(!f.read((char*)h,sizeof h)||(h[0]!=0x31433444u&&h[0]!=0x32433444u&&h[0]!=0x33433444u&&h[0]!=0x34433444u&&h[0]!=0x35433444u)||h[1]!=sizeof(p)
            || !f.read((char*)&p,sizeof p)||h[2]!=p.hash()||p.fallen<0||p.fallen>4)return false;
        auto migrate=[&](Run& saved){
            if(h[0]<0x34433444u && h[0]!=0x31433444u && saved.phase!=Setup && saved.encounter>=0 &&
               saved.encounter<N && saved.wave>0 && saved.wave<Count){
                // Translate the index of the first unfinished fighter.
                if(saved.enemies().size()==1)saved.wave*=2;
                else if(saved.allies().size()==1)saved.wave=(saved.wave*3)/2;
            }
            if(h[0]<0x34433444u)saved.includeRemixes=0;
            if(h[0]<0x35433444u){saved.score=0;saved.lastScore=0;}
            if(!valid(saved))return false;
            if(h[0]<0x33433444u && saved.phase!=Setup)saved.dress();
            for(int j=0;j<Count;j++){
                auto& x=saved.outfits[j];
                if(h[0]==0x33433444u)x=(x>=0 && x<2*looks(j))?Palettes*(x/2)+x%2:0;
                if(x<0||x>=Palettes*looks(j))x=0;
            }
            return true;
        };
        if(!migrate(p.run))return false;
        for(int i=0;i<p.fallen;i++)if(p.past[i].phase==Setup||!migrate(p.past[i]))return false;
        *this=p;
        if(run.phase==Armed||run.phase==Battle||run.phase==Report)run.phase=Brief;
        if(run.phase==Transit)run.phase=Brief;
        if(run.phase!=Setup)run.stage=run.opponentArena();
        for(int i=0;i<fallen;i++)past[i].stage=past[i].opponentArena();
        return true;
    }
};
}
