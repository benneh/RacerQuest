// SPDX-License-Identifier: AGPL-3.0-or-later
#include "weather.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
static float positionError=0,sizeError=0;
static void near(float a,float b,float &maximum,float tolerance){maximum=std::max(maximum,std::abs(a-b));require(std::abs(a-b)<=tolerance,"Weather float differs from owned routine");}
static void vector(std::istream &in,Vec3 &v){in>>v.x>>v.y>>v.z;}
int main(int argc,char **argv){try{
    require(argc==3,"weather_tests executable fixture-directory");const auto rules=readWeatherRules(argv[1]);const std::string root=argv[2];
    std::ifstream configurations(root+"/weather-config-oracle.txt");unsigned planet,course,players,enabled,allocated,configCount=0;int cap;float vx,vy,stretch;unsigned colour[4];
    while(configurations>>planet>>course>>players>>enabled>>cap>>vx>>vy>>stretch>>colour[0]>>colour[1]>>colour[2]>>colour[3]>>allocated){
        const auto c=originalCourseWeather(rules,planet,course,players);
        require(c.enabled==bool(enabled)&&c.cap==cap&&c.velocityX==vx&&c.velocityY==vy&&c.stretch==stretch&&c.allocated==allocated,"Weather configuration differs");
        for(unsigned i=0;i<4;++i)require(c.colour[i]==colour[i],"Weather colour differs");++configCount;
    }require(configCount==128,"Incomplete weather configurations");
    std::ifstream frames(root+"/weather-frame-oracle.txt");char marker;unsigned scenarioCount=0,frameCount=0,particleCount=0;
    while(frames>>marker){
        unsigned scenario,seed,width,height;WeatherConfig c;c.allocated=80;c.enabled=true;frames>>scenario>>c.cap>>seed>>c.velocityX>>c.velocityY>>c.stretch>>colour[0]>>colour[1]>>colour[2]>>colour[3]>>width>>height;
        require(marker=='C',"Missing weather scenario");for(unsigned i=0;i<4;++i)c.colour[i]=uint8_t(colour[i]);
        WeatherView view;view.width=width;view.height=height;vector(frames,view.position);vector(frames,view.right);vector(frames,view.forward);vector(frames,view.up);
        WeatherPool pool;pool.setup(c);OriginalRandom random;random.state=seed;
        for(auto &p:pool.particles){unsigned state;frames>>marker>>p.sprite>>state;vector(frames,p.position);frames>>p.screen[0]>>p.screen[1];p.state=uint8_t(state);require(marker=='I',"Missing initial weather particle");}
        for(unsigned step=0;step<12;++step){
            char action;int newcap,paused;double dt;frames>>marker>>action>>newcap>>dt>>paused;require(marker=='F',"Missing weather frame");
            if(action=='D')pool.disable();else if(action=='E')pool.enable();else if(action=='C')pool.setCap(newcap);
            std::array<WeatherProjection,80> projected;
            for(auto &q:projected){int blocked;frames>>marker>>q.x>>q.y>>q.depth>>q.distance>>blocked;q.blocked=bool(blocked);require(marker=='Q',"Missing weather projection");}
            pool.advance(rules,dt,view,random,bool(paused),[&](unsigned i,Vec3){return projected[i];});
            unsigned expectedSeed,expectedEnabled;int expectedCap;frames>>marker>>expectedSeed>>expectedEnabled>>expectedCap;
            if(marker!='R'||random.state!=expectedSeed||pool.config.enabled!=bool(expectedEnabled)||pool.config.cap!=expectedCap){std::cerr<<"Scenario "<<scenario<<" step "<<step<<" RNG "<<random.state<<" expected "<<expectedSeed<<'\n';throw std::runtime_error("Weather lifecycle/RNG differs");}
            for(unsigned i=0;i<80;++i){
                unsigned state;WeatherParticle e;frames>>marker>>state;vector(frames,e.position);frames>>e.screen[0]>>e.screen[1]>>e.visible>>e.x>>e.y>>e.endX>>e.endY>>e.streak>>e.size>>colour[0]>>colour[1]>>colour[2]>>colour[3];
                const auto &p=pool.particles[i];
                if(marker!='P'||p.state!=state||p.visible!=e.visible||p.streak!=e.streak||p.x!=e.x||p.y!=e.y||p.endX!=e.endX||p.endY!=e.endY){std::cerr<<"Scenario "<<scenario<<" step "<<step<<" slot "<<i<<" state "<<unsigned(p.state)<<'/'<<state<<" visible "<<p.visible<<'/'<<e.visible<<" streak "<<p.streak<<'/'<<e.streak<<" xy "<<p.x<<','<<p.y<<'/'<<e.x<<','<<e.y<<" end "<<p.endX<<','<<p.endY<<'/'<<e.endX<<','<<e.endY<<'\n';throw std::runtime_error("Weather particle state/draw commands differ");}
                for(unsigned j=0;j<4;++j)require(p.colour[j]==colour[j],"Weather signed-alpha colour differs");
                near(p.position.x,e.position.x,positionError,.0003f);near(p.position.y,e.position.y,positionError,.0003f);near(p.position.z,e.position.z,positionError,.0003f);
                for(unsigned axis=0;axis<2;++axis)near(p.screen[axis],e.screen[axis],positionError,.000001f);
                near(p.size,e.size,sizeError,.000001f);require(bool(frames),"Truncated weather particle");++particleCount;
            }++frameCount;
        }++scenarioCount;
    }
    require(scenarioCount==32&&frameCount==384&&particleCount==30720,"Incomplete weather frame corpus");
    WeatherPool lifecycle;auto c=originalCourseWeather(rules,1,2);lifecycle.setup(c);lifecycle.particles[79].state=2;lifecycle.particles[79].visible=true;lifecycle.setCap(100);require(lifecycle.config.cap==80&&!lifecycle.particles[79].state&&!lifecycle.particles[79].visible,"Weather cap/reset failed");
    lifecycle.setCap(-5);require(lifecycle.config.cap==-5,"Original negative cap changed");lifecycle.region(0x800);require(!lifecycle.config.enabled,"Weather sheltered region enabled");lifecycle.region(0);require(lifecycle.config.enabled,"Weather outside region disabled");
    std::ifstream regions(root+"/weather-region-oracle.txt");unsigned present,flags,blocked,regionCount=0;
    while(regions>>present>>flags>>blocked){lifecycle.region(present?flags:0);require(lifecycle.config.enabled==!bool(blocked),"Original camera weather-region flag differs");++regionCount;}require(regionCount==128,"Incomplete weather-region corpus");
    bool rejected=false;try{originalCourseWeather(rules,8,0);}catch(const std::invalid_argument &){rejected=true;}require(rejected,"Invalid weather course accepted");
    std::cout<<"PASS "<<configCount<<"owned weather setups,"<<scenarioCount<<"scenarios,"<<frameCount<<"pool frames,"<<particleCount<<"particle snapshots,"<<regionCount<<"owned camera weather-region flags;RNG/state/visibility/streak/colours exact;max_position_error="<<positionError<<" max_size_error="<<sizeError<<";cap/reset/region guards pass\n";
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
