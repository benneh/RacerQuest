// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include "frontend_comfort.hpp"
namespace rq {
void FrontendVehicleIntroGuide::prepareDroidDisplayRoute(Vec3 exitTarget) {
    // Do the model sampling on the scene loader, never during a VR frame.
    auto preview=*this;preview.droidTowerClearance=false;preview.setTarget(exitTarget);preview.command(6);
    Vec3 before=position();
    for(unsigned i=0;i<1200&&preview.state()!=11;++i) {
        before=comfortVehicleIntroDroidProfile(preview.droid.profile,droidRouteStart).position;
        preview.advance(1.f/120);
    }
    if(preview.state()!=11)throw std::runtime_error("Intro droid did not enter walk clip");
    preview.droidDisplayPosition=before;preview.droidDisplayReady=true;
    preview.buildDroidDisplayRoute();
    droidDisplayRoute=std::move(preview.droidDisplayRoute);droidWalkSpeed=preview.droidWalkSpeed;
}
Vec3 FrontendVehicleIntroGuide::droidRoutePosition(float distance) const {
    const auto next=std::lower_bound(droidDisplayRoute.begin(),droidDisplayRoute.end(),distance,
        [](const RoutePoint &p,float d){return p.distance<d;});
    if(next==droidDisplayRoute.begin())return next->position;
    if(next==droidDisplayRoute.end())return droidDisplayRoute.back().position;
    const auto &previous=*(next-1);
    const float t=(distance-previous.distance)/(next->distance-previous.distance);
    return previous.position*(1-t)+next->position*t;
}
void FrontendVehicleIntroGuide::buildDroidDisplayRoute() {
    // Sample the unchanged retail simulation once, then measure distance along
    // the detour. This decouples path shape from walking/animation speed.
    auto original=*this;original.droidTowerClearance=false;original.droidDisplayRoute.clear();
    droidDisplayRoute.clear();droidRouteDistance=0;
    droidDisplayRoute.push_back({droidDisplayReady?droidDisplayPosition:position(),0});
    constexpr float step=1.f/120;constexpr unsigned samples=2400;
    float originalDistance=0;
    for(unsigned i=0;i<samples;++i) {
        const auto before=original.position();original.advance(step);
        originalDistance+=length(original.position()-before);
        const auto p=comfortVehicleIntroDroidProfile(original.droid.profile,droidRouteStart).position;
        const auto &last=droidDisplayRoute.back();const float distance=length(p-last.position);
        if(distance>.00001f)droidDisplayRoute.push_back({p,last.distance+distance});
    }
    droidWalkSpeed=originalDistance/(samples*step);
}
Vec3 FrontendVehicleIntroGuide::position() const {
    if(pilot)return pilot->state.position;
    return droidTowerClearance&&droidDisplayReady?droidDisplayPosition:droid.profile.position;
}
void FrontendVehicleIntroGuide::placeDroid(float dt) {
    const auto authored=droid.profile;
    if(droidTowerClearance) {
        if(!droidDisplayRoute.empty()&&droidState==11) {
            droidRouteDistance+=droidWalkSpeed*dt;
            droid.profile.position=droidRoutePosition(droidRouteDistance);
            const auto tangent=droidRoutePosition(droidRouteDistance+1)-droidRoutePosition(std::max(0.f,droidRouteDistance-1));
            droid.profile.heading=frontendDroidHeading(-tangent.x,tangent.y);
        }else droid.profile=comfortVehicleIntroDroidProfile(authored,droidRouteStart);
        droidDisplayPosition=droid.profile.position;droidDisplayReady=true;
    }
    droid.place(droidModel);
    // The original simulation supplies the route; the displayed walk follows
    // that same exit geometry at its normal speed, without catching up.
    droid.profile=authored;
}
void FrontendVehicleIntroGuide::command(int animation) {
    if(pilot) {
        if(animation==0) {
            pilot->state.state=0;pilot->state.speed=0;pilot->idleTime=0;pilot->actor.rootMotion=false;pilot->actor.profile.speed=0;
            for(auto &channel:pilot->model.transformAnimations){channel.clock.flags&=~0x10000000u;channel.clock.speed=0;}
        }else pilot->enter(animation);
        return;
    }
    const int previous=droidState;droidState=animation;
    if(animation==0){droid.rootMotion=false;droid.profile.speed=0;for(auto &c:droidModel.transformAnimations){c.clock.flags&=~0x10000000u;c.clock.speed=0;}return;}
    const unsigned clip=animation==2?0:animation==6?1:animation==10?2:animation==11?3:99;
    if(clip>=droidClips.size())throw std::runtime_error("Unsupported intro droid state");
    auto profile=droidClips[clip];profile.position=droid.profile.position;profile.heading=droid.profile.heading;profile.speed=std::abs(droid.profile.speed);
    if(animation==6&&previous==6)profile.loopTransition=0;
    droid.rootMotion=true;droid.setProfile(droidModel,profile);
    if(droidTowerClearance&&animation==11&&previous!=11) {
        if(droidDisplayRoute.empty())throw std::runtime_error("Intro droid route was not prepared");
        droidRouteDistance=0;droidDisplayRoute.front().position=droidDisplayPosition;
        for(unsigned i=1;i<droidDisplayRoute.size();++i)
            droidDisplayRoute[i].distance=droidDisplayRoute[i-1].distance+length(droidDisplayRoute[i].position-droidDisplayRoute[i-1].position);
    }
}
void FrontendVehicleIntroGuide::setTarget(Vec3 next) {
    target=next;if(pilot)pilot->state.target=next;
}
void FrontendVehicleIntroGuide::restore(Vec3 position) {
    command(0);
    if(pilot){pilot->state.position=position;pilot->actor.profile.position=position;pilot->actor.place(pilot->model);}
    else{droidTowerClearance=false;droid.profile.position=position;placeDroid();}
}
void FrontendVehicleIntroGuide::advance(float dt) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid intro guide frame");
    if(dt==0||state()==0)return;
    if(pilot){pilot->advance(dt);return;}
    const int previous=droidState;
    droid.advance(droidModel,dt);
    const auto &clock=droidModel.transformAnimations.front().clock;
    const int next=originalIntroDroidNextState(previous,clock.time,droid.profile.end);
    if(next>=0)command(next);
    // Retail intro F0 (0x467cd0): animation root motion first, then steering
    // in state 11. The intro's Y=-320 override does not match a shop waypoint.
    if(previous==11)droid.profile.heading=frontendDroidTurn(droid.profile.position,target,droid.profile.heading,dt).heading;
    placeDroid(dt);
}
FrontendVehicleIntroGuide loadFrontendVehicleIntroGuide(const std::string &directory,const std::string &executable,int pilot,
        const FrontendVehicleIntroActorEntry &entry,float delay) {
    if(entry.slot<56||entry.slot>57||pilot<-1||pilot>=23)throw std::runtime_error("Invalid intro guide selection");
    FrontendVehicleIntroGuide g;g.slot=entry.slot;g.kind=pilot<0?1:2;g.target=entry.target;
    if(pilot>=0) {
        g.height=readFrontendVehicleIntroMetadata(executable).pilotHeights[pilot];g.pilot=loadFrontendShopPilot(directory,executable,unsigned(pilot));
        auto &p=*g.pilot;p.slot=entry.slot;p.state={};p.actor.pivotReady=false;p.idleTime=0;
        p.state.position=entry.position;p.state.target=p.restrictedIdleTarget=entry.target;
        p.state.heading=entry.heading;p.state.targetHeading=entry.targetHeading;p.enter(entry.animation);
        if(delay>=0)p.idleDelay=delay;p.actor.place(p.model);
    }else {
        g.height=90;const int states[]{2,6,10,11};for(unsigned i=0;i<4;++i)g.droidClips[i]=readFrontendDroidProfile(executable,3,states[i]);
        const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin"),model=models.asset(109,2,1);
        g.droidModel=parseFrontendScene(model,textures);auto profile=entry.animation==0?readFrontendDroidProfile(executable,3,16):g.droidClips[0];
        profile.position=entry.position;profile.heading=entry.heading;profile.speed=1;g.droid.profile=profile;g.droid.initialize(g.droidModel,model);
        g.command(entry.animation);g.droid.place(g.droidModel);
    }
    return g;
}
}
