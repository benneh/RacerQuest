// SPDX-License-Identifier: AGPL-3.0-or-later
#include "light_streak.hpp"
#include "racer_data.hpp"
#include "sun_flare.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
static float maximum=0;
static void near(float a,float b){maximum=std::max(maximum,std::abs(a-b));require(std::abs(a-b)<.000003f,"Light-streak float differs");}
static void vec(std::istream &in,Vec3 &p){in>>p.x>>p.y>>p.z;}
static unsigned checkPoints(std::istream &in,const LightStreakPoints &actual,unsigned count){
    std::array<bool,40> expected{};char marker;unsigned total=0;
    for(unsigned i=0;i<count;++i){unsigned slot;Vec3 p;in>>marker>>slot;vec(in,p);require(marker=='P'&&slot<40&&actual[slot].valid,"Light-streak point slot differs");expected[slot]=true;require(actual[slot].position.x==p.x&&actual[slot].position.y==p.y&&actual[slot].position.z==p.z,"Owned light-streak position differs");++total;}
    for(unsigned i=0;i<40;++i)require(actual[i].valid==expected[i],"Light-streak point validity differs");return total;
}
static void word(Bytes &b,uint32_t v){for(int shift:{24,16,8,0})b.data.push_back(uint8_t(v>>shift));}
int main(int argc,char **argv){try{
    require(argc==5,"light_streak_tests executable modelBlock spriteBlock fixtures");const std::string root=argv[4];const auto rules=readLightStreakRules(argv[1]);
    std::ifstream constants(root+"/light-streak-rules-oracle.txt");for(float actual:{rules.range,rules.nearDistance,rules.initialSize,rules.sizeNumerator,rules.maxSize,rules.pivot,rules.rotationScale}){float expected;constants>>expected;require(bool(constants)&&actual==expected,"Owned light-streak constants differ");}
    const auto models=Bytes::read(argv[2]);std::ifstream loader(root+"/light-streak-loader-oracle.txt");char marker;unsigned model,count,modelCount=0,pointCount=0;
    while(loader>>marker>>model>>count){require(marker=='C',"Missing light-streak model");pointCount+=checkPoints(loader,readLightStreakPoints(models.asset(model,2,1)),count);++modelCount;}
    require(modelCount==25&&pointCount==238,"Incomplete owned light-streak models");
    std::ifstream headers(root+"/light-streak-header-oracle.txt");unsigned headerCount=0;
    while(headers>>marker>>count){require(marker=='H',"Missing synthetic light-streak header");Bytes b;for(unsigned i=0;i<count;++i){uint32_t v;headers>>v;word(b,v);}headers>>count;checkPoints(headers,readLightStreakPoints(b),count);++headerCount;}
    require(headerCount==8,"Incomplete light-streak headers");
    std::ifstream configurations(root+"/light-streak-config-oracle.txt");unsigned planet,course,players,configCount=0;
    while(configurations>>planet>>course>>players){LightStreakState state;state.setup({},originalLightStreakSprites(planet,course,players));
        for(unsigned layer=0;layer<2;++layer)for(unsigned slot=0;slot<10;++slot){int id;configurations>>id;require(state.draws[slot*2+layer].sprite==id,"Original light-streak sprite bindings differ");}++configCount;}
    require(configCount==128,"Incomplete light-streak configurations");
    std::ifstream courses(root+"/light-streak-course-oracle.txt");float range;unsigned courseCount=0;
    while(courses>>planet>>course>>range){require(lightStreakCourseRules(rules,planet,course).range==range,"Owned course-specific light range differs");++courseCount;}
    require(courseCount==32,"Incomplete course-specific light ranges");
    std::ifstream frames(root+"/light-streak-frame-oracle.txt");unsigned scenarios=0,frameCount=0,drawCount=0;
    while(frames>>marker){unsigned scenario;auto r=rules;Vec3 camera;frames>>scenario>>r.range;vec(frames,camera);require(marker=='C',"Missing light-streak scenario");
        LightStreakState state;state.setup({},true);
        for(unsigned layer=0;layer<2;++layer)for(unsigned slot=0;slot<10;++slot)frames>>state.draws[slot*2+layer].sprite;
        for(auto &p:state.points){unsigned valid;frames>>marker>>valid;vec(frames,p.position);p.valid=valid!=0;require(marker=='P',"Missing light-streak frame point");}
        for(unsigned frame=0;frame<8;++frame){int width,height,paused;frames>>marker>>width>>height>>paused;require(marker=='F',"Missing light-streak frame");std::array<LightStreakProjection,40> q;
            for(unsigned i=0;i<40;++i){frames>>marker>>q[i].x>>q[i].y>>q[i].depth>>q[i].distance>>state.sampledDepth[i];require(marker=='Q',"Missing light-streak projection");}
            require(state.update(r,camera,width,height,paused!=0,[&](unsigned i,Vec3){return q[i];})<=10,"Light-streak allocation exceeds ten pairs");
            for(unsigned i=0;i<40;++i){int x,y;frames>>marker>>x>>y;require(marker=='S'&&state.sampleX[i]==x&&state.sampleY[i]==y,"Light-streak depth sample position differs");}
            for(const auto &draw:state.draws){int sprite,x,y,visible;float rotation,sx,sy;unsigned colour[4];frames>>marker>>sprite>>visible>>x>>y>>rotation>>sx>>sy>>colour[0]>>colour[1]>>colour[2]>>colour[3];
                if(marker!='D'||draw.sprite!=sprite||draw.visible!=bool(visible)||draw.x!=x||draw.y!=y){std::cerr<<"Scenario "<<scenario<<" frame "<<frame<<" sprite "<<sprite<<" actual "<<draw.visible<<','<<draw.x<<','<<draw.y<<" expected "<<visible<<','<<x<<','<<y<<'\n';throw std::runtime_error("Light-streak sprite command differs");}
                near(draw.rotation,rotation);near(draw.scaleX,sx);near(draw.scaleY,sy);for(unsigned c=0;c<4;++c)require(draw.colour[c]==colour[c],"Light-streak alpha/colour differs");++drawCount;
            }require(bool(frames),"Truncated light-streak frame");++frameCount;
        }++scenarios;
    }require(scenarios==32&&frameCount==256&&drawCount==5120,"Incomplete light-streak frame corpus");
    const auto sprites=Bytes::read(argv[3]);std::ifstream art(root+"/light-streak-art-oracle.txt");unsigned pixels=0;
    for(unsigned i=0;i<2;++i){unsigned id,w,h;uint64_t expected;art>>id>>w>>h>>expected;const auto decoded=decodeSunFlareSprite(sprites.asset(id,1,0));uint64_t sum=14695981039346656037ull;for(auto byte:decoded.rgba)sum=(sum^byte)*1099511628211ull;
        require(bool(art)&&decoded.width==int(w)&&decoded.height==int(h)&&sum==expected,"Light-streak artwork pixels differ");pixels+=w*h;}
    for(unsigned fault=0;fault<3;++fault){Bytes b;for(uint32_t v:{0x4d6f646cu,0xffffffffu,0x44617461u})word(b,v);word(b,fault==0?0xffffffffu:fault==1?1:4);word(b,0x4c537472);if(fault==2){word(b,0x7fc00000);word(b,0);word(b,0);}bool rejected=false;try{readLightStreakPoints(b);}catch(const std::exception &){rejected=true;}require(rejected,"Malformed light-streak Data accepted");}
    std::cout<<"PASS "<<modelCount<<"owned courses,"<<pointCount<<"positions,"<<headerCount<<"synthetic headers,"<<configCount<<"sprite setups,"<<frameCount<<"frames,"<<drawCount<<"sprite states,"<<pixels<<"artwork pixels;integer/visibility/colour/sample positions exact;max_float_error="<<maximum<<";three malformed guards pass\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
