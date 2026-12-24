// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_vehicle_intro.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
static void require(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
static Vec3 point(std::istream &in){Vec3 p;in>>p.x>>p.y>>p.z;return p;}
int main(int argc,char **argv) {
    try {
        require(argc==4,"frontend_vehicle_intro_tests executable timeline entry");const auto meta=readFrontendVehicleIntroMetadata(argv[1]);
        std::ifstream entry(argv[3]);unsigned tournament,k0,k1,beforeSeed,afterSeed,selectedSlot,placements=0;float worstHeading=0;
        while(entry>>tournament>>k0>>k1>>beforeSeed>>afterSeed>>selectedSlot) {
            OriginalRandom random;random.state=beforeSeed;const auto placement=frontendVehicleIntroPlacement(meta,tournament,{k0,k1},random);
            require(placement.selectedSlot==selectedSlot&&random.state==afterSeed,"Original intro selected actor/RNG differs");
            for(const auto &actual:placement.actors) {
                unsigned slot;int animation;float heading,targetHeading;entry>>slot>>animation;const auto position=point(entry),target=point(entry);entry>>heading>>targetHeading;
                require(actual.slot==slot&&actual.animation==animation&&length(actual.position-position)==0&&length(actual.target-target)==0,"Original intro actor entry position/state differs");
                worstHeading=std::max({worstHeading,std::abs(actual.heading-heading),std::abs(actual.targetHeading-targetHeading)});
            }
            const auto restore=point(entry);float delay;entry>>delay;
            require(bool(entry)&&length(placement.restorePosition-restore)==0&&placement.idleDelayOverride==delay,"Original intro restore/idle override differs");++placements;
        }
        require(placements==512&&worstHeading<.001f,"Incomplete/inaccurate intro entry coverage");
        std::ifstream file(argv[2]);unsigned id,frame,hz,kind,seed;float height;int moving,accept,cancel,last=-1,lastFrame=-1,hold=0;
        FrontendVehicleIntroState state;OriginalRandom random;FrontendVehicleIntroFrame result;unsigned samples=0,cases=0,cameras=0,walks=0,restores=0,planetMask=0;
        while(file>>id>>frame>>hz>>kind>>height>>seed>>moving>>accept>>cancel) {
            if(int(id)!=last){if(last>=0)require(state.done,"Prior vehicle intro did not finish");state={};random.state=seed;lastFrame=-1;hold=0;last=int(id);++cases;}
            FrontendVehicleIntroInput input;input.camera={point(file),point(file)};const auto actor=point(file),tracking=point(file);
            input.actorKind=kind;input.actorHeight=height;input.dt=1.f/hz;
            if(kind==2)require(meta.pilotHeights[(id%72)/3]==height,"Original intro pilot height differs");
            for(int step=lastFrame+1;step<=int(frame);++step) {
                if(hold)--hold;input.cameraMoving=hold>0;input.accept=step==int(frame)&&accept;input.cancel=step==int(frame)&&cancel;
                input.actorPosition={100.f+step%7,-200.f-step%13,-60};input.trackingPoint={50.f+step%11,-180.f-step%17,-60};
                result=state.advance(meta,input,random);if(result.camera)hold=std::max(1,int(hz/4));
            }
            require(input.cameraMoving==bool(moving)&&length(input.actorPosition-actor)==0&&length(input.trackingPoint-tracking)==0,"Vehicle intro fixture input schedule differs");lastFrame=int(frame);
            unsigned phase,planet,rng;float timer,transition;file>>phase>>timer>>transition>>planet>>rng;
            if(state.phase!=phase||state.remaining!=timer||state.transition!=transition||state.planet!=planet||random.state!=rng)
                std::cerr<<"case="<<id<<" frame="<<frame<<" phase="<<state.phase<<'/'<<phase<<" timer="<<state.remaining<<'/'<<timer<<" transition="<<state.transition<<'/'<<transition<<" planet="<<state.planet<<'/'<<planet<<" rng="<<random.state<<'/'<<rng<<'\n';
            require(state.phase==phase&&state.remaining==timer&&state.transition==transition&&state.planet==planet&&random.state==rng,"Original vehicle intro clock/phase/planet/RNG differs");planetMask|=1u<<planet;
            require(length(result.cameraTarget-point(file))==0,"Original vehicle intro tracking target differs");
            unsigned rewind,cameraCount;file>>rewind>>cameraCount;require(result.rewindAudio==bool(rewind)&&bool(result.camera)==bool(cameraCount),"Original intro audio-reset/camera dispatch differs");
            if(cameraCount){const auto eye=point(file),target=point(file);require(cameraCount==1&&length(result.camera->eye-eye)==0&&length(result.camera->target-target)==0,"Original intro camera request differs");++cameras;}
            unsigned count;file>>count;require((result.actorAnimation>=0)==bool(count),"Original intro actor command count differs");
            if(count){int animation;file>>animation;require(count==1&&animation==result.actorAnimation,"Original intro actor state differs");walks+=animation==6||animation==20;}
            const auto target=point(file);require(length(target-result.actorTarget)==0&&result.actorTargetChanged==(result.actorAnimation==6||result.actorAnimation==20),"Original intro actor target differs");
            file>>count;require(result.restoreActor==bool(count),"Original intro actor restore differs");if(count){require(count==1&&length(result.restorePosition-point(file))==0,"Original intro restore position differs");++restores;}
            file>>count;require(result.drawPlanet==bool(count),"Original intro planet draw differs");if(count){unsigned which;float scale;file>>which>>scale;require(count==1&&which==state.planet&&scale==result.planetAmount,"Original intro planet request differs");}
            file>>count;require(state.done==bool(count),"Original intro browser transition differs");if(count){unsigned page;file>>page;require(count==1&&page==9,"Original intro destination differs");}
            require(bool(file),"Truncated vehicle intro fixture");++samples;
        }
        require(samples==9552&&cases==216&&state.done&&planetMask==255&&walks>60&&restores==144,"Incomplete vehicle intro coverage");
        state={};random.state=123;FrontendVehicleIntroInput hidden;hidden.visible=false;hidden.accept=true;hidden.dt=.1f;
        const auto quiet=state.advance(meta,hidden,random);require(!state.started&&!state.done&&state.remaining==3&&random.state==123&&!quiet.camera&&!quiet.rewindAudio,"Hidden intro initialized or skipped");
        hidden.visible=true;hidden.accept=false;state.advance(meta,hidden,random);const auto before=state;const auto seedBefore=random.state;hidden.visible=false;
        state.advance(meta,hidden,random);require(state.phase==before.phase&&state.remaining==before.remaining&&state.transition==before.transition&&random.state==seedBefore,"Hidden intro advanced clocks/RNG");
        std::cout<<"PASS "<<placements<<" original two-guide entry layouts/RNG,heading error="<<worstHeading<<"; "<<samples<<" original vehicle-intro samples in"<<cases<<" pilot/droid complete/accept/cancel sequences at72/90/120Hz; exact phase/timers/transition/RNG, "<<cameras<<" cameras,"<<walks<<" walk commands,"<<restores<<" restores,all8planets and native hidden pause\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
