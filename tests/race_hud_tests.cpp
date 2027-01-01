// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_hud.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const std::string &message){if(!ok)throw std::runtime_error(message);}
static std::string row(std::istream &in){std::string s;require(bool(std::getline(in,s)),"Truncated HUD fixture");if(!s.empty()&&s.back()=='\r')s.pop_back();return s;}
static std::string show(const RaceHudSprite &s){std::ostringstream o;o<<s.slot<<" @"<<s.x<<','<<s.y<<" x"<<s.sx<<','<<s.sy;for(int c:s.colour)o<<' '<<c;return o.str();}
static std::string show(const RaceHudText &t){std::ostringstream o;o<<(t.timed?'S':'T')<<' '<<t.x<<' '<<t.y<<' '<<t.seconds;for(int c:t.colour)o<<' '<<c;return o.str()+'|'+t.text;}
int main(int argc,char **argv){try{
    require(argc==4,"race_hud_tests executable build/race-hud-oracle.txt build/race-countdown-oracle.txt");
    const auto labels=readRaceHudLabels(argv[1]);std::ifstream input(argv[2]);require(bool(input),"Missing HUD fixture");
    unsigned cases=0,frames=0,drawn=0;RaceHudState state;RaceHudInput in;std::string line;
    while((line=row(input))!="END") {
        std::istringstream s(line);std::string tag;s>>tag;
        if(tag=="CASE") {
            // The capture keeps the unused heat gauge value from the previous race.
            unsigned seed;int planet,track;const float heat=state.heatDial;state={};state.heatDial=heat;in={};
            s>>seed>>in.racers>>in.laps>>planet>>track>>in.completed>>in.maxSpeed>>in.bestLap;require(bool(s),"Invalid HUD case");
            state.random.state=seed;in.boostHint=planet==0&&track==0;++cases;continue;
        }
        require(tag=="FRAME","Unexpected HUD fixture row "+tag);
        std::array<float,5> laps;double dt;int paused;
        s>>dt>>paused>>in.flags0>>in.flags1>>in.boostStage>>in.speed>>in.position>>in.boostCharge>>in.temperature>>state.hitFlash>>in.totalTime;
        for(auto &v:laps)s>>v;for(auto &v:in.damage)s>>v;for(auto &v:state.status)s>>v;s>>in.bestLap;require(bool(s),"Invalid HUD frame");
        in.dt=dt;in.paused=paused;in.currentLap=laps[in.completed];in.lastLap=in.completed?laps[in.completed-1]:0;
        auto actual=advanceRaceHud(state,in,labels);
        const auto prefix="case"+std::to_string(cases)+" frame"+std::to_string(frames)+": ";
        std::sort(actual.sprites.begin(),actual.sprites.end(),[](const auto &a,const auto &b){return a.slot<b.slot;});
        size_t count;std::istringstream(row(input).substr(8))>>count;
        for(size_t i=0;i<count;++i) {
            std::istringstream q(row(input));RaceHudSprite e;q>>e.slot>>e.x>>e.y>>e.sx>>e.sy;for(auto &c:e.colour){int v;q>>v;c=uint8_t(v);}
            require(i<actual.sprites.size()&&show(e)==show(actual.sprites[i]),prefix+"expected sprite "+show(e)+", got "+(i<actual.sprites.size()?show(actual.sprites[i]):"nothing"));
        }
        require(count==actual.sprites.size(),prefix+"extra sprite");
        std::istringstream(row(input).substr(6))>>count;
        for(size_t i=0;i<count;++i) {
            const auto text=row(input);const auto bar=text.find('|');std::istringstream q(text.substr(0,bar));RaceHudText e;char kind;
            q>>kind>>e.x>>e.y>>e.seconds;e.timed=kind=='S';for(auto &c:e.colour){int v;q>>v;c=uint8_t(v);}e.text=text.substr(bar+1);
            require(i<actual.texts.size()&&show(e)==show(actual.texts[i]),prefix+"expected text "+show(e)+", got "+(i<actual.texts.size()?show(actual.texts[i]):"nothing"));
        }
        require(count==actual.texts.size(),prefix+"extra text");
        std::istringstream q(row(input));float dial,heat,flash;unsigned random;q>>tag>>dial>>heat>>random>>flash;
        require(tag=="STATE"&&bool(q),"Invalid HUD state");
        require(dial==state.dial&&heat==state.heatDial&&flash==state.hitFlash&&random==state.random.state,prefix+"dial, hit flash or random state differs: "+std::to_string(dial)+"/"+std::to_string(state.dial)+" "+std::to_string(heat)+"/"+std::to_string(state.heatDial)+" "+std::to_string(flash)+"/"+std::to_string(state.hitFlash)+" "+std::to_string(random)+"/"+std::to_string(state.random.state));
        ++frames;drawn+=unsigned(actual.sprites.size()+actual.texts.size());
    }
    require(cases==400&&frames>9000,"Incomplete HUD corpus");
    // Held blink: colours and phase stay still between blink steps.
    state={};in={};in.flags0=0x400|0x200000;in.dt=1/120.;in.temperature=100;state.status.fill(4);in.damage.fill(.9f);
    for(int i=0;i<200;++i)advanceRaceHud(state,in,labels);
    in.blink=false;const auto phase=state.status;const auto first=advanceRaceHud(state,in,labels),second=advanceRaceHud(state,in,labels);
    require(state.status==phase&&first.sprites.size()==second.sprites.size(),"Held HUD blink changed phase");
    for(size_t i=0;i<first.sprites.size();++i)require(show(first.sprites[i])==show(second.sprites[i]),"Held HUD blink changed colour");
    std::ifstream countdown(argv[3]);unsigned symbols=0,rows=0,flags;require(bool(countdown),"Missing countdown fixture");
    std::array<unsigned,4> numbers{};float time;int paused;OriginalRandom random;
    while(countdown>>flags>>time>>paused>>random.state) {
        int number,x,y;float size,height;unsigned after;std::array<int,4> colour;
        countdown>>number>>x>>y>>size>>height;for(auto &c:colour)countdown>>c;countdown>>after;require(bool(countdown),"Truncated countdown row");
        const auto a=originalCountdownSymbol(flags,time,paused!=0,random);
        const auto at="countdown row "+std::to_string(rows)+" time "+std::to_string(time);
        require(a.number==number&&random.state==after,at+": wrong symbol or random state");
        if(number){require(x==160&&y==100&&a.size==size&&size==height,at+": wrong place or size");for(unsigned i=0;i<4;++i)require(a.colour[i]==colour[i],at+": wrong colour");++symbols;}
        ++numbers[size_t(number)];++rows;
    }
    require(rows==3000&&numbers[0]&&numbers[1]&&numbers[2]&&numbers[3],"Incomplete countdown corpus");
    for(const int rate:{72,90,120}) { // Sixty colours a second at every headset refresh rate.
        float left=3.2f;int last=originalCountdownFrame(left),held=0,changes=0;
        for(int i=0;i<rate*3;++i) {
            left=float(double(left)-1./rate);const int now=originalCountdownFrame(left);++held;
            if(now!=last){require(rate!=120||!changes||held==2,"Uneven countdown colours at 120 Hz");++changes;held=0;last=now;}
        }
        require(std::abs(changes-180)<=1,"Countdown colours do not follow the original frame rate");
    }
    std::cout<<"PASS "<<symbols<<" exact countdown symbols in "<<rows<<" cases\n";
    std::cout<<"PASS "<<frames<<" original HUD frames in "<<cases<<" races; "<<drawn<<" exact sprites and texts\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
