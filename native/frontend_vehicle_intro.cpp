// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_vehicle_intro.hpp"
namespace rq {
#pragma clang fp contract(off)
int originalIntroDroidNextState(int state,float time,float end) {
    return time>=end?(state==6?10:state==10?11:-1):-1;
}
FrontendVehicleIntroPlacement frontendVehicleIntroPlacement(const FrontendVehicleIntroMetadata &m,bool tournament,const std::array<unsigned,2> &kinds,OriginalRandom &random) {
    for(auto kind:kinds)if(kind!=1&&kind!=2)throw std::runtime_error("Invalid intro guide kind");
    FrontendVehicleIntroPlacement p;const unsigned selected=tournament?1:0,other=1-selected;p.selectedSlot=56+selected;p.restorePosition=m.restorePosition;
    const Vec3 position{float(double(m.finalEye.x)*.6f+double(m.platformTarget.x)*.4f),float(double(m.finalEye.y)*.6f+double(m.platformTarget.y)*.4f),-60};
    const float heading=frontendDroidHeading(position.x-m.platformTarget.x,m.platformTarget.y-position.y);
    p.actors[0]={56+selected,kinds[selected]==1?2:17,position,position,heading,heading};
    p.idleDelayOverride=kinds[selected]==2?100.f:-1.f;
    const float otherHeading=float(double(random.next())*m.randomScale*m.headingRange);
    p.actors[1]={56+other,kinds[other]==1?0:17,m.restorePosition,m.restorePosition,otherHeading,otherHeading};return p;
}
FrontendVehicleIntroFrame FrontendVehicleIntroState::advance(const FrontendVehicleIntroMetadata &m,const FrontendVehicleIntroInput &in,OriginalRandom &random) {
    if(!std::isfinite(in.dt)||in.dt<0||in.dt>.25f||!std::isfinite(in.actorHeight)||(in.actorKind!=1&&in.actorKind!=2))throw std::runtime_error("Invalid vehicle-intro input");
    FrontendVehicleIntroFrame frame;frame.cameraTarget=in.camera.target;if(!in.visible||done)return frame;
    bool moving=in.cameraMoving;
    auto camera=[&](Vec3 eye,Vec3 target){frame.camera=FrontendCamera{eye,target};moving=true;};
    if(!started) {
        started=true;phase=0;remaining=3;frame.rewindAudio=true;camera(m.initialEye,m.initialTarget);
        planet=unsigned(double(random.next())*m.randomScale*m.randomRange);
        if(planet>=8)throw std::runtime_error("Invalid original intro planet");
    }
    const float focusHeight=float(in.actorHeight*m.heightScale)-m.lookSubtract;
    if(phase>1)transition=std::clamp(float(double(transition)+double(-3.3f)*in.dt),0.f,1.f);
    if(phase==3&&remaining>0) {
        frame.cameraTarget={in.trackingPoint.x,in.trackingPoint.y,focusHeight};
        remaining=float(double(remaining)-in.dt);
    }
    if(in.accept||in.cancel) {
        frame.restoreActor=true;frame.restorePosition=m.restorePosition;frame.actorAnimation=0;transition=0;done=true;
    }
    if(transition>0){frame.drawPlanet=true;frame.planetAmount=transition*m.planetScale;}
    if(done)return frame;
    if(phase==0&&remaining>0) {
        const double next=double(remaining)-in.dt;remaining=float(next);
        if(next<=0){camera(m.initialEye,m.platformTarget);phase=1;}
    }
    if(!moving) {
        if(phase==1) {
            camera(in.camera.eye,{in.actorPosition.x,in.actorPosition.y,focusHeight});
            frame.actorTargetChanged=true;frame.actorTarget=m.walkTarget;frame.actorTarget.y=-320;
            frame.actorAnimation=in.actorKind==1?6:20;phase=2;
        }
        if(!moving&&phase==2){remaining=5;phase=3;}
    }
    if(remaining<=0&&phase==3){camera(in.camera.eye,m.platformTarget);phase=4;}
    if(moving)return frame;
    if(phase==4){camera(m.finalEye,frame.cameraTarget);phase=5;}
    if(!moving&&phase==5)done=true;
    return frame;
}
}
