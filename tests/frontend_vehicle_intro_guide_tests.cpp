// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include <fstream>
#include <iostream>
#include <iomanip>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
int main(int argc,char **argv) {
    try {
        require(argc==5||argc==6,"frontend_vehicle_intro_guide_tests models executable entries dispatch");
        std::ifstream entries(argv[3]);int state,previous,clip,loop;float speed,outSpeed,time,start,end,blend,transition;unsigned profiles=0;
        while(entries>>state>>previous>>speed>>outSpeed>>clip>>time>>start>>end>>loop>>blend>>transition) {
            auto p=readFrontendDroidProfile(argv[2],3,state);if(state==6&&previous==6)p.loopTransition=0;
            const int expectedClip=state==2?15:state==6?11:state==10?8:9;
            require(clip==expectedClip&&outSpeed==std::abs(speed)&&p.start==time&&p.start==start&&p.end==end&&p.loop==bool(loop)&&p.loopTransition==blend&&p.transition==transition,"Original intro droid profile differs");++profiles;
        }
        require(profiles==32,"Incomplete droid profile coverage");std::ifstream dispatch(argv[4]);unsigned hz,cases=0;int expected;
        while(dispatch>>state>>hz>>time>>end>>expected){require(originalIntroDroidNextState(state,time,end)==expected,"Original intro droid F0 transition differs");++cases;}
        require(cases==45,"Incomplete droid F0 boundary coverage");
        const auto meta=readFrontendVehicleIntroMetadata(argv[2]);OriginalRandom random;unsigned frames=0;float moved=0;
        for(int pilot=0;pilot<24;++pilot) {
            const bool droid=pilot==23;const auto placement=frontendVehicleIntroPlacement(meta,droid,{2,1},random);
            auto guide=loadFrontendVehicleIntroGuide(argv[1],argv[2],droid?-1:pilot,placement.actors[0],placement.idleDelayOverride);
            require(!guide.model().meshes.empty()&&guide.transforms().size()==guide.model().meshes.size()&&guide.slot==placement.selectedSlot&&guide.kind==(droid?1u:2u),"Missing/mismatched owned intro guide");
            require(guide.height==(droid?90:meta.pilotHeights[pilot])&&guide.state()==(droid?2:17),"Intro guide entry/height differs");
            const auto clock=guide.model().transformAnimations.front().clock.time;const auto initial=guide.position();guide.advance(0);
            require(guide.model().transformAnimations.front().clock.time==clock&&length(guide.position()-initial)==0,"Paused intro guide advanced");
            const unsigned rate=pilot%3==0?72:pilot%3==1?90:120;
            for(unsigned i=0;i<rate*3;++i)guide.advance(1.f/rate);
            Vec3 target=meta.walkTarget;target.y=-320;guide.setTarget(target);guide.command(droid?6:20);unsigned states=0;
            for(unsigned i=0;i<rate*6;++i) {
                guide.advance(1.f/rate);++frames;
                if(droid&&guide.state()<32)states|=1u<<guide.state();
                if(i%20==0)for(const auto &matrix:guide.transforms())for(float value:matrix.m)require(std::isfinite(value),"Nonfinite intro guide joints");
            }
            const auto distance=length(guide.position()-initial);if(distance<=10)std::cerr<<"Guide "<<pilot<<" state="<<guide.state()<<" movement="<<distance<<'\n';
            require(distance>10,"Intro guide did not walk away");moved+=distance;
            if(droid)require((states&(1u<<6))&&(states&(1u<<10))&&(states&(1u<<11)),"Droid skipped original lead/unfold/walk sequence");
            guide.restore(meta.restorePosition);const auto restoredClock=guide.model().transformAnimations.front().clock.time;guide.advance(.1f);
            require(guide.state()==0&&length(guide.position()-meta.restorePosition)==0&&guide.model().transformAnimations.front().clock.time==restoredClock,"Skipped guide moved after restore/stop");
        }
        {
            std::ofstream trace;if(argc==6)trace.open(argv[5]);trace<<std::setprecision(9);
            for(unsigned rate:{72u,90u,120u}) {
                const auto placement=frontendVehicleIntroPlacement(meta,true,{2,1},random);
                auto guide=loadFrontendVehicleIntroGuide(argv[1],argv[2],-1,placement.actors[0]);
                Vec3 target=meta.walkTarget;target.y=-320;guide.setTarget(target);guide.command(6);
                for(unsigned tick=0;tick<rate*20;++tick) {
                    const int state=guide.state();const float heading=guide.droid.profile.heading;
                    const auto target=guide.target;
                    // Sample the animation first, matching the input to retail F0.
                    auto sampled=guide;sampled.droid.advance(sampled.droidModel,1.f/rate);
                    const auto position=sampled.position();const auto time=sampled.droidModel.transformAnimations.front().clock.time;
                    guide.advance(1.f/rate);
                    if(argc==6)trace<<rate<<' '<<state<<' '<<time<<' '<<position.x<<' '<<position.y<<' '<<position.z<<' '
                         <<target.x<<' '<<target.y<<' '<<target.z<<' '<<heading<<' '<<guide.droid.profile.heading<<' '<<guide.state()<<' '
                         <<guide.target.x<<' '<<guide.target.y<<' '<<guide.target.z<<'\n';
                }
            }
            if(argc==6)require(bool(trace),"Could not write original comparison trace");
        }
        const auto placement=frontendVehicleIntroPlacement(meta,false,{2,1},random);
        auto inactive=loadFrontendVehicleIntroGuide(argv[1],argv[2],-1,placement.actors[1]);const auto clock=inactive.model().transformAnimations.front().clock.time;inactive.advance(.1f);
        require(inactive.state()==0&&inactive.model().transformAnimations.front().clock.time==clock&&length(inactive.position()-meta.restorePosition)==0,"Inactive droid did not retain its frozen entry pose");
        std::cout<<"PASS32original droid entries,45F0boundaries,23owned pilot guides plus pit droid,"<<frames<<" walking frames at72/90/120Hz,movement="<<moved<<",finite joints,pause,lead/unfold/walk and frozen restore/inactive poses\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
