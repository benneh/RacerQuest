// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static void finiteScene(const FrontendTauntScene &s) {
    for(unsigned p=0;p<21;++p) {
        require(s.meshTransforms[p].size()==s.part(p).meshes.size(),"Taunt mesh transform count differs");
        for(const auto &m:s.meshTransforms[p])for(float v:m.m)require(std::isfinite(v),"Nonfinite taunt transform");
    }
}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_taunt_scene_tests models executable entryFixture");
        std::ifstream input(argv[3]);unsigned slot,count=0;int state;Vec3 position,target;float heading,targetHeading;
        const auto entries=frontendTauntPilotEntries();
        while(input>>slot>>state>>position.x>>position.y>>position.z>>target.x>>target.y>>target.z>>heading>>targetHeading) {
            const auto &e=entries.at(count++);
            require(e.slot==slot&&e.state==state&&length(e.position-position)==0&&length(e.target-target)==0&&e.heading==heading&&e.targetHeading==targetHeading,"Original taunt actor entry differs");
        }
        require(count==2,"Incomplete original taunt entry fixture");unsigned frames=0,voices=0;
        for(unsigned local=0;local<23;++local) {
            const unsigned rival=(local+7)%23,hz=local%3==0?72:local%3==1?90:120;
            auto s=loadFrontendTaunt(argv[1],argv[2],local,rival);
            require(!s.room.meshes.empty()&&s.racers[0].pilot==local&&s.racers[1].pilot==rival,"Missing taunt scene assets");
            for(unsigned i=0;i<2;++i) {
                require(s.pilots[i].slot==entries[i].slot&&s.pilots[i].state.state==20&&length(s.pilots[i].state.position-entries[i].position)==0&&s.pilots[i].state.heading==entries[i].heading,"Loaded taunt pilot entry differs");
                require(!s.pilots[i].model.meshes.empty()&&!s.racers[i].parts[2].meshes.empty()&&!s.captions[i].texture.rgba.empty(),"Missing taunt pod/pilot/caption");
            }
            finiteScene(s);const auto initial=s.timeline.remaining;const auto clock=s.pilots[0].model.transformAnimations.front().clock.time;
            s.advance(.1f,true,true,false);require(!s.timeline.done&&s.timeline.remaining==initial&&s.time==0&&s.pilots[0].model.transformAnimations.front().clock.time==clock&&!s.frame.sounds.count,"Hidden taunt scene advanced/skipped/sounded");
            unsigned captions=0;bool spoke[2]{};
            for(unsigned f=0;f<hz*11&&!s.timeline.done;++f) {
                s.advance(1.f/hz);++frames;
                for(unsigned i=0;i<2;++i) {
                    if(s.frame.animationState[i]>=0) {
                        require(!spoke[i]&&s.pilots[i].state.state==24&&s.pilots[i].state.clip==9,"Taunt speech did not enter original clip once");spoke[i]=true;++voices;
                    }
                    captions+=s.frame.captions[i];
                }
                if(f%hz==0)finiteScene(s);
            }
            require(s.timeline.done&&spoke[0]&&spoke[1]&&captions>hz*3,"Taunt scene did not complete both speeches");
            const auto ended=s.time;s.advance(.1f);require(s.time==ended&&!s.frame.sounds.count,"Completed taunt kept advancing/sounding");
            // Restart/skip acts on fresh scene state; it must not retain speech flags.
            s.timeline={};s.advance(0);s.advance(.01f,local%2==0,local%2==1);require(s.timeline.done,"Taunt accept/cancel did not skip");
        }
        std::cout<<"PASS two original actor entries,23owned two-pod/two-pilot scenes,"<<frames<<" frames at72/90/120Hz,"<<voices<<" speaking entries,finite transforms,captions,pause,completion and skip\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
