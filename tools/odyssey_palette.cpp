// Read matched BC1/BC3 blocks in the four installed body textures. Generate
// a small RGB lookup volume per palette for the costume selection renderer.
// No edited pictures or additional copies of the game textures are needed.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>
#include <cassert>
using namespace std;
struct RGB {
    float r,g,b;
    RGB operator+(RGB x) const{return {r+x.r,g+x.g,b+x.b};}
    RGB operator-(RGB x) const{return {r-x.r,g-x.g,b-x.b};}
    RGB operator*(float k) const{return {r*k,g*k,b*k};}
    float dot(RGB x) const{return r*x.r+g*x.g+b*x.b;}
    float norm() const{return dot(*this);}
};
struct Block {
    RGB pal[4]; unsigned indices;
    static RGB color(unsigned c){return {float(c>>11)*255/31,float((c>>5)&63)*255/63,float(c&31)*255/31};}
    void read(const uint8_t* p,bool bc3){
        int a=p[0]|(p[1]<<8),b=p[2]|(p[3]<<8);
        pal[0]=color(a);pal[1]=color(b);
        if(bc3||a>b){
            pal[2]=(pal[0]*2+pal[1])*(1.f/3);pal[3]=(pal[0]+pal[1]*2)*(1.f/3);
        }else{pal[2]=(pal[0]+pal[1])*.5f;pal[3]={};}
        indices=p[4]|(p[5]<<8)|(p[6]<<16)|(unsigned(p[7])<<24);
    }
    RGB pixel(int i) const{return pal[(indices>>(2*i))&3];}
};
struct Sample {RGB base{},alt[3]{};int n=0;float weight=0;};
int main(){
    ifstream in("odyssey-colors.index");
    string path,id;getline(in,path);ifstream file(filesystem::path(u8string(path.begin(), path.end())),ios::binary);assert(file);
    ofstream out("odyssey-palettes.tmp",ios::binary);out.write("PAL1",4);
    int total=0;
    while(in>>id){
        vector<uint8_t> tex[4];int stride[4],blocks=0;
        for(int j=0;j<4;j++){
            long long at;int codec,w,h;in>>at>>codec>>w>>h;assert(in);
            if(!j)blocks=w*h/16;
            assert(blocks==w*h/16);
            stride[j]=codec?16:8;tex[j].resize(blocks*stride[j]);
            file.seekg(at);file.read((char*)tex[j].data(),tex[j].size());assert(file);
        }
        vector<Sample> bins(32768);
        for(int k=0;k<blocks;k++){
            Block b[4];for(int j=0;j<4;j++)b[j].read(tex[j].data()+(k+1)*stride[j]-8,stride[j]==16);
            for(int i=0;i<16;i+=3){
                RGB src=b[0].pixel(i);
                if(src.norm()<450)continue;
                int key=(min(31,int(src.r)/8)*32+min(31,int(src.g)/8))*32+min(31,int(src.b)/8);
                auto& s=bins[key];s.base=s.base+src;s.n++;
                for(int j=0;j<3;j++)s.alt[j]=s.alt[j]+b[j+1].pixel(i);
            }
        }
        sort(bins.begin(),bins.end(),[](auto& a,auto& b){return a.n>b.n;});
        bins.resize(320);
        while(!bins.empty()&&bins.back().n<6)bins.pop_back();
        assert(!bins.empty());
        for(auto& s:bins){
            s.base=s.base*(1.f/s.n);s.weight=pow(float(s.n),.47f);
            for(auto& c:s.alt)c=c*(1.f/s.n);
        }
        // Fit a smoothly varying color displacement. Allow shaded and lit
        // versions of the same cloth to follow the same change in hue.
        for(int k=0;k<17*17*17;k++){
            RGB x=RGB{float(k/289),float(k/17%17),float(k%17)}*(255.f/16);
            float mass=0;RGB delta[3]{};
            for(auto& s:bins){
                float scale=clamp(x.dot(s.base)/s.base.norm(),.40f,1.65f);
                float dist=(x-s.base*scale).norm()+.057f*(x-s.base).norm();
                float denom=360+dist;
                float w=s.weight/(denom*denom*denom);
                mass+=w;
                for(int j=0;j<3;j++)delta[j]=delta[j]+(s.alt[j]-s.base)*(w*scale);
            }
            float lum=max({x.r,x.g,x.b});
            float fade=clamp((lum-12)/37.f,0.f,1.f)*clamp((sqrt((x-RGB{255,255,255}).norm())-14)/54.f,0.f,1.f);
            for(auto c:delta){
                auto rgb=x+c*(fade/max(mass,1.e-10f));
                for(float channel:{rgb.r,rgb.g,rgb.b})out.put(char(clamp(int(channel+.5f),0,255)));
            }
        }
        ++total;
    }
    assert(out&&total==157);printf("Compiled %d costume palette tables.\n",total);
}