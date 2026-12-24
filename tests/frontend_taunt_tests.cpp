// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_taunt.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static Vec3 point(std::istream &in){Vec3 p;in>>p.x>>p.y>>p.z;return p;}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_taunt_tests executable timeline trigger");const auto meta=readFrontendTauntMetadata(argv[1]);
        std::ifstream triggers(argv[3]);int tournament,blocked,expected;unsigned localTrigger,favourite,triggerCases=0;float modifier;
        while(triggers>>tournament>>localTrigger>>favourite>>modifier>>blocked>>expected) {
            require(originalFrontendTauntRequested(tournament,localTrigger,favourite,modifier,blocked)==bool(expected),"Original Start Race taunt condition differs");++triggerCases;
        }
        require(triggerCases==9200,"Incomplete original taunt trigger fixture");
        std::cout<<"PASS9200original tournament/local/favourite/held-input/blocked Start Race taunt conditions\n";
        std::ifstream input(argv[2]);int previousCase=-1,lastFrame=-1;FrontendTauntState state;FrontendTauntFrame drawn;
        unsigned samples=0,cases=0,cues=0;int id,hz,frame,skip;unsigned local,rival;
        while(input>>id>>hz>>frame>>skip>>local>>rival) {
            if(id!=previousCase){state={};lastFrame=-1;previousCase=id;++cases;}
            for(int i=lastFrame+1;i<=frame;++i)drawn=state.advance(meta,local,rival,1.f/hz,i==skip&&local%2==0,i==skip&&local%2==1);
            lastFrame=frame;float remaining;int rivalSaid,localSaid,fade;input>>remaining>>rivalSaid>>localSaid>>fade;
            require(state.remaining==remaining&&state.rivalSpoken==bool(rivalSaid)&&state.playerSpoken==bool(localSaid)&&state.done==(fade==-1),"Original taunt clock/flags differ");
            const auto eye=point(input),target=point(input);require(length(state.camera.eye-eye)==0&&length(state.camera.target-target)==0,"Original taunt camera differs");
            for(unsigned i=0;i<2;++i)require(length(state.podPositions[i]-point(input))==0,"Original taunt pod placement differs");
            for(unsigned i=0;i<2;++i){int active;input>>active;require(drawn.captions[i]==bool(active),"Original taunt caption window differs");}
            unsigned sounds;input>>sounds;require(drawn.sounds.count==sounds,"Original taunt sound count differs");
            for(unsigned i=0;i<sounds;++i) {
                int sound,priority,loop;float pitch,volume;input>>sound>>priority>>pitch>>volume>>loop;const auto &s=drawn.sounds.sounds[i];
                require(s.sound==sound&&s.priority==priority&&s.pitch==pitch&&s.volume==volume&&s.loop==bool(loop),"Original taunt sound request differs");cues+=sound>=183;
            }
            unsigned commands;input>>commands;require(commands==unsigned(drawn.animationState[0]>=0)+unsigned(drawn.animationState[1]>=0),"Original taunt animation request count differs");
            for(unsigned i=0;i<commands;++i){unsigned slot;int animation;input>>slot>>animation;require(slot>=28&&slot<=29&&drawn.animationState[slot-28]==animation,"Original taunt actor command differs");}
            require(bool(input),"Truncated taunt fixture");++samples;
        }
        require(cases==207&&samples>8000&&cues>100,"Incomplete taunt timeline coverage");
        state={};auto paused=state.advance(meta,0,1,1,true,false,false);require(!state.started&&!state.done&&state.remaining==5&&!paused.sounds.count,"Hidden taunt started or skipped");
        state.advance(meta,0,1,1);const auto before=state;paused=state.advance(meta,0,1,2,false,true,false);
        require(state.remaining==before.remaining&&state.camera.eye.x==before.camera.eye.x&&!state.done&&!paused.sounds.count,"Hidden taunt advanced or sounded");
        std::cout<<"PASS "<<samples<<" original taunt samples in207complete/accept/cancel cases at72/90/120Hz; exact timers/camera/pods/caption windows/sounds/actor requests; hidden pause policy\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
