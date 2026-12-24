// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_flare.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
static float maximumFloatError=0;
static void near(float a,float b){maximumFloatError=std::max(maximumFloatError,std::abs(a-b));require(std::abs(a-b)<.000003f,"Sun/flare float differs from owned routine");}
int main(int argc,char **argv) {
    try {
        require(argc==4,"sun_flare_tests executable spriteBlock fixtures");const auto rules=readSunFlareRules(argv[1]);const std::string root=argv[3];
        require(rules.flashScale==.9,"Original final glare multiplier differs");
        std::ifstream setups(root+"/sun-flare-setup-oracle.txt");char marker;unsigned setupCount=0,sunCount=0,flareCount=0;
        while(setups>>marker) {
            unsigned planet,course,players,count;setups>>planet>>course>>players>>count;const auto actual=originalCourseSuns(rules,planet,course,players);
            require(marker=='C'&&actual.size()==count,"Original course sun presence differs");
            for(const auto &s:actual) {
                unsigned slot,r,g,b,a,n;int sprite;Vec3 position;float scale;
                setups>>marker>>slot>>sprite>>position.x>>position.y>>position.z>>scale>>r>>g>>b>>a>>n;
                require(marker=='S'&&s.slot==slot&&s.sprite==sprite&&s.colour==std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)},"Original sun colour/slot differs");
                near(position.x,s.position.x);near(position.y,s.position.y);near(position.z,s.position.z);near(scale,s.scale);
                unsigned seen=0;
                for(unsigned i=0;i<s.flares.size();++i)if(s.flares[i].sprite>=0) {
                    unsigned index;float factor,size;setups>>marker>>index>>sprite>>factor>>size>>r>>g>>b;
                    require(marker=='F'&&index==i&&sprite==s.flares[i].sprite&&s.flares[i].colour==std::array<uint8_t,3>{uint8_t(r),uint8_t(g),uint8_t(b)},"Original flare assignment differs");near(factor,s.flares[i].factor);near(size,s.flares[i].scale);++seen;++flareCount;
                }require(seen==n,"Original flare count differs");++sunCount;
            }require(bool(setups),"Truncated sun setup reference");++setupCount;
        }require(setupCount==128,"Incomplete sun setup references");
        std::ifstream frames(root+"/sun-flare-frame-oracle.txt");unsigned frameCount=0,sprites=0;
        while(frames>>marker) {
            unsigned planet,course,slot,occ,paused,enabled,count;int w,h,x,y,flash;float scroll;
            frames>>planet>>course>>slot>>w>>h>>x>>y>>occ>>paused>>scroll>>enabled>>flash>>count;
            const auto suns=originalCourseSuns(rules,planet,course);const auto s=std::find_if(suns.begin(),suns.end(),[&](const auto &v){return v.slot==slot;});require(s!=suns.end(),"Missing reference sun");
            const auto result=originalSunFlareFrame(rules,*s,w,h,x,y,occ,paused,scroll,enabled);
            require(marker=='C'&&result.flashAlpha==flash&&result.sprites.size()==count,"Original sun frame/flash differs");
            for(const auto &d:result.sprites) {
                int id,visible,px,py;float sx,sy;unsigned r,g,b,a;frames>>marker>>id>>visible>>px>>py>>sx>>sy>>r>>g>>b>>a;
                if(marker!='D'||d.sprite!=id||d.visible!=bool(visible)||d.x!=px||d.y!=py||d.colour!=std::array<uint8_t,4>{uint8_t(r),uint8_t(g),uint8_t(b),uint8_t(a)}){
                    std::cerr<<"Frame "<<frameCount<<" planet "<<planet<<" course "<<course<<" slot "<<slot<<" xy "<<x<<','<<y<<" occ "<<occ<<" sprite "<<id<<" expected "<<visible<<','<<px<<','<<py<<','<<a<<" actual "<<d.visible<<','<<d.x<<','<<d.y<<','<<unsigned(d.colour[3])<<'\n';throw std::runtime_error("Original sun/flare sprite state differs");}
                near(d.sx,sx);near(d.sy,sy);++sprites;
            }require(bool(frames),"Truncated sun frame reference");++frameCount;
        }require(frameCount==2304,"Incomplete sun frame references");
        std::ifstream occlusion(root+"/sun-flare-occlusion-oracle.txt");int w,h,x,y;unsigned bpp,expected,occlusionCount=0;uint64_t mask;
        while(occlusion>>w>>h>>x>>y>>bpp>>mask>>expected) {
            std::array<uint8_t,64> blocked{};for(unsigned i=0;i<64;++i)blocked[i]=uint8_t((mask>>i)&1);
            require(originalSunOcclusion(w,h,x,y,blocked)==expected,"Original8x8sun depth count differs");++occlusionCount;
        }require(occlusionCount==512,"Incomplete sun occlusion references");
        const auto art=loadSunFlareArtwork(argv[2]);std::ifstream pixels(root+"/sun-flare-pixels-oracle.txt");unsigned pixelCount=0;
        const unsigned assetIds[]{28,109,86};
        for(unsigned i=0;i<art.textures.size();++i) {
            unsigned id,w,h;uint64_t checksum;pixels>>id>>w>>h>>checksum;const auto &texture=art.textures[i];uint64_t actual=14695981039346656037ull;
            for(auto v:texture.rgba)actual=(actual^v)*1099511628211ull;
            require(bool(pixels)&&id==assetIds[i]&&unsigned(texture.width)==w&&unsigned(texture.height)==h&&actual==checksum,"Sun artwork pixels/pages differ");pixelCount+=w*h;
        }
        // Malformed imported sprite headers/page offsets must fail before use.
        const auto block=Bytes::read(argv[2]);const auto valid=block.asset(86,1,0);
        for(unsigned fault=0;fault<4;++fault){auto bad=valid;if(fault==0)bad.data.resize(19);if(fault==1)bad.data[4]=2;if(fault==2){bad.data[0]=bad.data[1]=0;}if(fault==3){for(unsigned j=0;j<4;++j)bad.data[24+j]=255;}
            bool rejected=false;try{decodeSunFlareSprite(bad);}catch(const std::exception &){rejected=true;}require(rejected,"Malformed sun artwork accepted");}
        bool rejected=false;try{originalSunFlareFrame(rules,CourseSun{},640,480,320,240,0,false,0,true);}catch(const std::invalid_argument &){rejected=true;}require(rejected,"Invalid sun definition accepted");
        std::cout<<"PASS "<<setupCount<<"owned course/player sun setups,"<<sunCount<<"suns,"<<flareCount<<"flare bindings,"<<frameCount<<"screen/occlusion-count/pause/option cases,"<<sprites<<"sprite states,"<<occlusionCount<<"depth-count cases,"<<pixelCount<<"owned artwork pixels,four malformed sprite checks,invalid sun guard;max_float_error="<<maximumFloatError<<"\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
