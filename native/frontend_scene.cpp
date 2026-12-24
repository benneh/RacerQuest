// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include "tracks.hpp"
#include "pod_cables.hpp"
#include "pod_animation.hpp"
#include "career.hpp"
namespace rq {
void FrontendShopPilot::prepareArea(bool yard,const FrontendCamera &camera) {
    const auto target=yard?frontendJunkyardPilotTarget(camera):Vec3{0,0,-60};
    const bool changed=junkyard!=yard;
    if(!changed&&length(state.target-target)<.001f)return;
    junkyard=yard;
    if(changed) {
        state.position=yard?Vec3{-214,-569,-145}:Vec3{-20,-100,-60};
        actor.pivotReady=false;idleTime=0;
        state.state=0;state.clip=-1;
        state.heading=yard?frontendDroidHeading(camera.target.x-camera.eye.x,camera.eye.y-camera.target.y):clips[0].heading;
    }
    state.target=target;
    state.targetHeading=yard?(changed?frontendDroidHeading(camera.target.x-camera.eye.x,camera.eye.y-camera.target.y)+180:
        frontendDroidHeading(target.x-camera.target.x,camera.target.y-target.y)):clips[0].heading;
    enter(yard?0x14:0x13);
}
void FrontendShopScene::prepareArea(bool yard,const std::array<int8_t,16> &slots,unsigned selected,float dt,bool opening) {
    const bool changed=junkyard!=yard;
    const bool reset=changed||opening||(yard&&junkyardSlots!=slots);
    if(reset){inspectionPhase=0;dealSlide={};}
    junkyard=yard;
    if(yard) {
        const auto it=std::find(slots.begin(),slots.end(),int8_t(selected));
        if(it==slots.end())throw std::runtime_error("Selected junkyard part has no location");
        const unsigned index=4+unsigned(it-slots.begin());
        if(reset) {
            junkyardSlots=slots;layout.resetJunkyard(cameras,slots,selected);
            junkyardCamera={};junkyardCamera.current=cameras[index];junkyardCamera.camera=index;
        }else if(junkyardCamera.camera!=index)junkyardCamera.focus(cameras,index);
        if(!inspectionPhase){junkyardCamera.advance({4,-1,0,0},dt);camera=junkyardCamera.current;}
    }else {
        if(reset){layout.reset(profile,unsigned(offers.size()),selected);camera=partsCamera;normalCameraReady=false;}
        if(!normalCameraReady) {
            const unsigned index=droidView?2:1;
            inspectionCamera={};inspectionCamera.camera=index;inspectionCamera.start=inspectionCamera.current=camera;
            inspectionCamera.target=originalShopInspectionCamera(profile,cameras[index],cameras[index],index,!droidView,false,cameraRandom);
            inspectionCamera.moving=true;inspectionPhase=6;normalCameraReady=true;
        }
    }
    if(changed) {
        actors[0].pivotReady=false;
        watto.position=yard?Vec3{cameras[3].target.x,cameras[3].target.y,-125}:wattoProfiles[0].position;
        watto.target=wattoRoute[yard?2:1];
        watto.heading=yard?frontendDroidHeading(watto.position.x-watto.target.x,watto.target.y-watto.position.y):wattoProfiles[0].heading;
        watto.targetHeading=yard?watto.heading+90:watto.heading;
        setWattoState(yard?0x1e:0x1d);
    }
}
void FrontendShopScene::advanceInspection(bool requested,unsigned selected,float dt,const FrontendCamera *observer) {
    const unsigned index=junkyard?junkyardCamera.camera:1;
    auto move=[&](bool inspect) {
        inspectionCamera={};inspectionCamera.camera=index;inspectionCamera.current=inspectionCamera.start=camera;
        inspectionCamera.target=originalShopInspectionCamera(profile,cameras[index],cameras[index],index,inspect,false,cameraRandom);
        inspectionCamera.moving=true;
    };
    if(inspectionPhase==0&&requested) {
        if(junkyard){move(true);inspectionPhase=1;}else inspectionPhase=2;
    }
    else if(inspectionPhase==3&&!requested) {layout.inspect(observer?*observer:camera,false);inspectionPhase=4;}
    if(inspectionPhase==1||inspectionPhase==5||inspectionPhase==6) {
        const bool arrived=inspectionCamera.advance({junkyard?4u:7u,-1,0,0},dt);camera=inspectionCamera.current;
        if(arrived) {
            if(inspectionPhase==6&&droidView&&inspectedDroid>=0)setDroidState(unsigned(inspectedDroid),3);
            inspectionPhase=inspectionPhase==1?2:0;
        }
    }else if(inspectionPhase==2)layout.inspect(observer?*observer:camera,true);
    layout.advance(profile,selected,dt,inspectionPhase==1||inspectionPhase==5||inspectionPhase==6||(junkyard&&junkyardCamera.moving));
    if(inspectionPhase==2&&layout.details&&!layout.moving)inspectionPhase=3;
    if(inspectionPhase==4&&!layout.moving&&!layout.returning) {
        if(junkyard){move(false);inspectionPhase=5;}else inspectionPhase=0;
    }
    dealSlide.target(droidView?inspectionPhase==0:requested&&(inspectionPhase==2||inspectionPhase==3));
    dealSlide.advance(dt);
}
void FrontendShopPilot::enter(int next) {
    const bool restart=frontendShopPilotEntry(state,next,random,restrictedIdleTarget);
    if(next==0x11&&idleSpeech)idleSpeech(random);
    if(!restart)return;
    auto profile=clips.at(state.clip);profile.position=state.position;profile.heading=state.heading;profile.speed=state.speed;
    profile.loop=state.loop;profile.loopTransition=state.loopTransition;actor.setProfile(model,profile);
}
void FrontendShopPilot::advance(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid shop pilot frame time");
    actor.advance(model,dt);state.position=actor.profile.position;
    const float time=model.transformAnimations.front().clock.time;
    switch(state.state) {
    case 0x11:case 0x12: {
        const auto idle=originalPilotIdleFrame(state,slot,idleTime,idleDelay,time,actor.profile.end,dt,random);
        idleTime=idle.elapsed;idleDelay=idle.delay;state.position=idle.position;
        // Current shop/garage targets are outside transition waypoints0..2.
        // Cantina NPCs retain their own slot so they cannot receive player drift.
        if(idle.nextState>=0)enter(idle.nextState);
        break;
    }
    case 0x13: {
        const auto delta=state.target-state.position;state.heading=frontendDroidHeading(-delta.x,delta.y);
        if(length(delta)<=10)enter(0x14);
        else if(junkyard)state.position=originalJunkyardWalkingCorrection(state.position,state.target,viewCamera,dt);
        break;
    }
    case 0x14: {
        const auto delta=state.target-state.position;const bool reached=length(delta)<=10;
        const float aim=reached?state.targetHeading:frontendDroidHeading(-delta.x,delta.y);
        float difference=aim-state.heading;if(difference<-180)difference+=360;if(difference>180)difference-=360;
        if(difference>5||difference<-5) {
            const float duration=std::abs((state.position.z==-60?2.f:1.f)*difference*.011111111380159855f);
            if(duration>0)state.heading=float(double(std::min(dt,duration))/duration*difference+state.heading);
            if(state.heading<-180)state.heading+=360;if(state.heading>180)state.heading-=360;
        }else {state.heading=aim;enter(reached?0x11:0x13);}break;
    }
    case 0x19:case 0x1a:if(time>=actor.profile.end)enter(0x11);break;
    }
    actor.profile.position=state.position;actor.profile.heading=state.heading;actor.place(model);
}
FrontendShopPilot loadFrontendShopPilot(const std::string &directory,const std::string &executable,unsigned pilot) {
    FrontendShopPilot p;p.pilot=pilot;p.clips=readShopPilotClips(executable,pilot);
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    const auto model=models.asset(p.clips[0].model,2,1);p.model=parseFrontendScene(model,textures);
    p.actor.profile=p.clips[1];p.actor.profile.loopTransition=0;p.actor.cancelAnimatedYaw=true;
    p.actor.initialize(p.model,model);p.actor.rootMotion=true;
    p.state.heading=p.state.targetHeading=p.actor.profile.heading;p.restrictedIdleTarget=readFrontendCameras(executable)[1].target;
    // Init_Maybe consumes the unused general timer before the standing-idle delay.
    p.random.next();p.idleDelay=float(double(p.random.next())*4.656612873077393e-10*2+3);p.enter(0x13);return p;
}
void FrontendActor::initialize(Track &g,const Bytes &model) {
    root=model.u32(4);pivot=model.u32(8);yawNode=model.u32(12);
    setProfile(g,profile);
}
void FrontendActor::setProfile(Track &g,const FrontendActorProfile &next) {
    profile=next;
    if(g.transformAnimations.empty())throw std::runtime_error("Shop character has no animation");
    for(auto &channel:g.transformAnimations) {
        auto &s=channel.clock;s.start=profile.start;s.end=profile.end;s.duration=s.end-s.start;s.speed=profile.speed;
        s.flags=(s.flags|0x10000000)&~(0x20000000u|0x01000000u|0x02000000u|0x04000000u|0x40u);
        s.flags|=profile.transition>0?0x20000000u:0x01000000u;
        s.flags|=profile.loop?0x02000010u:0x04000000u;
        if(profile.loop&&profile.loopTransition>0)s.flags|=0x40;
        s.loopTransition=profile.loopTransition;s.transitionDuration=profile.transition;s.transitionFactor=0;
        s.transitionKey=s.key;s.transitionTime=int(s.time);s.time=profile.speed<0?s.end-.1f:s.start;s.key=originalAnimationKey(channel.times,s.time);
    }
    advance(g,0);
}
void FrontendActor::advance(Track &g,float dt) {
    updateTrackTransformAnimations(g,dt);float pivotY=0;
    for(const auto &node:g.transformNodes)if(node.source==pivot)
        pivotY=(node.animationTarget<0?node.local:g.animationTargets.at(node.animationTarget).local).m[13];
    if(rootMotion&&pivotReady)profile.position=frontendActorRootMotion(profile,previousPivotY,pivotY,g.transformAnimations.front().clock.flags);
    previousPivotY=pivotY;pivotReady=true;
    place(g);
}
void FrontendActor::place(Track &g) {
    const float pivotY=previousPivotY;
    auto adjusted=profile;
    if(cancelAnimatedYaw)for(const auto &node:g.transformNodes)if(node.source==yawNode) {
        const auto &m=node.animationTarget<0?node.local:g.animationTargets.at(node.animationTarget).local;
        adjusted.heading-=frontendDroidHeading(-m.m[4],m.m[5]);break;
    }
    const auto placement=frontendActorPose(adjusted,pivotY);bool found=false;
    for(unsigned i=0;i<g.transformNodes.size();++i) {
        const auto &node=g.transformNodes[i];
        auto local=node.animationTarget<0?node.local:g.animationTargets.at(node.animationTarget).local;
        if(node.source==root){local=placement;found=true;}
        if(node.pivotEnabled)local=pivotedNodeTransform(local,node.pivot);
        g.animatedWorldTransforms[i]=node.parent<0?local:g.animatedWorldTransforms.at(node.parent)*local;
    }
    if(!found)throw std::runtime_error("Missing shop character root");
    meshTransforms.resize(g.meshes.size());
    for(unsigned i=0;i<g.meshes.size();++i) {
        const auto &mesh=g.meshes[i];if(mesh.transformNode<0)throw std::runtime_error("Unbound shop character mesh");
        meshTransforms[i]=gameTransformToVR(g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
    }
}
void FrontendShopScene::advance(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid shop animation time");
    for(unsigned i=0;i<actors.size();++i)if(i==0||droidStates[i-1]!=0)actors[i].advance(parts[43+i],dt);
    for(unsigned i=0;i<4;++i)if(droidStates[i]==3&&parts[44+i].transformAnimations.front().clock.time>=actors[i+1].profile.end) {
        setDroidState(i,2);
    }
    for(unsigned i=0;i<4;++i)if(droidDeparting(i)) {
        auto &actor=actors[i+1];auto &g=parts[44+i];
        if(droidStates[i]==10) {
            if(g.transformAnimations.front().clock.time>=actor.profile.end)setDroidState(i,11);
        }else if(droidStates[i]==11) {
            const auto turn=frontendDroidTurn(actor.profile.position,droidRoute[droidWaypoints[i]],actor.profile.heading,dt);
            actor.profile.heading=turn.heading;
            if(turn.reached&&double(g.transformAnimations.front().clock.time)>=double(actor.profile.end)-.1) {
                droidWaypoints[i]=frontendDroidNextWaypoint(droidWaypoints[i]);
                if(droidWaypoints[i]<0) {
                    droidStates[i]=0;actor.rootMotion=false;
                    for(auto &channel:g.transformAnimations)channel.clock.flags&=~0x10000000u;
                }
            }
            actor.place(g);
        }
    }
    auto &actor=actors[0];watto.position=actor.profile.position;
    const int previous=watto.state;
    advanceWattoBehavior(watto,wattoRoute,parts[43].transformAnimations.front().clock.time,actor.profile.end,dt,wattoRandom,wattoPlayer);
    if(watto.state!=previous)setWattoState(watto.state);
    actor.profile.position=watto.position;actor.profile.heading=watto.heading;actor.place(parts[43]);
}
void FrontendShopScene::setWattoState(int state) {
    auto profile=wattoProfiles.at(state-0x1d);profile.position=watto.position;profile.heading=watto.heading;
    watto.state=state;watto.elapsed=0;watto.reached=length(watto.target-watto.position)<=10;
    watto.delay=originalWattoEntry(state,wattoPilot,wattoRandom,wattoSpeech);
    actors[0].setProfile(parts[43],profile);
}
void FrontendShopScene::react(bool accepted) {
    if(watto.state!=0x1d&&watto.state!=0x20)return;
    setWattoState((accepted?0x23:0x24)+(watto.state==0x20?2:0));
}
void FrontendShopScene::inspectDroid(bool enabled,unsigned forSale) {
    if(forSale>4)throw std::runtime_error("Invalid sale-droid count");
    const int next=enabled&&forSale?int(forSale)-1:-1;
    const bool changed=droidView!=enabled;
    if(changed){droidView=enabled;normalCameraReady=false;dealSlide={};}
    if(next==inspectedDroid)return;
    if(inspectedDroid>=0&&!droidDeparting(unsigned(inspectedDroid)))setDroidState(unsigned(inspectedDroid),4);
    inspectedDroid=next;
    if(next>=0&&!changed&&inspectionPhase!=6)setDroidState(unsigned(next),3);
}
void FrontendShopScene::setDroidState(unsigned i,int state) {
    auto p=state>=10?droidWalkProfiles.at(i).at(state-10):droidProfiles.at(i).at(state-2);
    const auto &current=actors[i+1].profile;p.position=current.position;p.heading=current.heading;p.speed=current.speed;
    actors[i+1].setProfile(parts[44+i],p);droidStates[i]=state;
}
void FrontendShopScene::departDroid(unsigned i) {
    if(i>=4||droidDeparting(i))return;
    auto &actor=actors[i+1];actor.rootMotion=true;
    actor.profile.speed=frontendDroidSpeed(i,i<3?droidRandom.next():0);
    actor.profile.heading=frontendDroidHeading(actor.profile.position.x-12,-116-actor.profile.position.y);
    droidWaypoints[i]=0;if(inspectedDroid==int(i))inspectedDroid=-1;
    setDroidState(i,10);
}
void FrontendShopScene::resetDroids() {
    for(unsigned i=0;i<4;++i) {
        auto p=droidProfiles[i][3];p.speed=frontendDroidSpeed(i,i<3?droidRandom.next():0);
        actors[i+1].rootMotion=false;actors[i+1].setProfile(parts[44+i],p);droidStates[i]=5;droidWaypoints[i]=-1;
    }
    inspectedDroid=-1;droidView=false;camera=partsCamera;normalCameraReady=false;
}
FrontendShopScene loadFrontendShopScene(const std::string &directory,const std::string &executable) {
    FrontendShopScene result;result.fonts=readFrontendFonts(executable);
    result.statSprites=readFrontendStatSprites(directory+"/out_spriteblock.bin");
    result.dealSprites=readFrontendDealSprites(directory+"/out_spriteblock.bin");
    for(unsigned i=0;i<result.baseStats.size();++i)result.baseStats[i]=readPodStats(executable,i);
    const auto cameras=result.cameras=readFrontendCameras(executable);
    result.camera=result.partsCamera=cameras[1];result.droidCamera=cameras[2];result.profile=readFrontendShopProfile(executable);
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    result.parts[0]=parseFrontendScene(models.asset(84,2,1),textures,false);
    result.parts[48]=parseFrontendScene(models.asset(85,2,1),textures,false);
    const auto catalog=readCareerUpgrades(executable);
    for(unsigned i=0;i<catalog.size();++i)result.parts[i+1]=parseFrontendScene(models.asset(catalog[i].model,2,1),textures,false);
    const auto profiles=readFrontendShopActors(executable);
    result.droidRoute=readFrontendDroidRoute(executable);
    // Shared clip windows need reading once; placement and speed belong to each droid.
    for(int state:{2,3,4,5,10,11}) {
        const auto clip=readFrontendDroidProfile(executable,0,state);
        for(unsigned i=0;i<4;++i) {
            auto p=clip;p.position=profiles[i+1].position;p.heading=profiles[i+1].heading;p.speed=profiles[i+1].speed;
            if(state>=10)result.droidWalkProfiles[i][state-10]=p;else result.droidProfiles[i][state-2]=p;
        }
    }
    result.wattoProfiles=readWattoProfiles(executable);result.wattoRoute=readWattoRoute(executable);
    for(unsigned i=0;i<result.actors.size();++i) {
        auto &actor=result.actors[i];actor.profile=profiles[i];const auto model=models.asset(profiles[i].model,2,1);
        if(i)actor.profile.speed=frontendDroidSpeed(i-1,i<4?result.droidRandom.next():0);
        result.parts[43+i]=parseFrontendScene(model,textures);actor.initialize(result.parts[43+i],model);
    }
    result.watto.position=profiles[0].position;result.watto.target=result.wattoRoute[1];result.watto.heading=result.watto.targetHeading=profiles[0].heading;
    result.actors[0].rootMotion=true;result.setWattoState(0x1d);
    return result;
}
FrontendRacerAsset loadFrontendRacer(const std::string &directory,const std::string &executable,unsigned pilot,bool garage) {
    FrontendRacerAsset result;result.pilot=pilot;result.garage=garage;result.profile=readFrontendRacerProfile(executable,pilot);
    result.baseStats=readPodStats(executable,pilot);result.statBars=frontendStatBars(result.baseStats);
    auto model=loadPodModel(directory,readPodModelIds(executable,pilot).detailed);
    result.parts={std::move(model.rightEngine),std::move(model.leftEngine),std::move(model.cockpit),
                  std::move(model.rightSecondaryEngine),std::move(model.leftSecondaryEngine),
                  std::move(model.cables[0]),std::move(model.cables[1]),std::move(model.cables[2]),std::move(model.cables[3])};
    result.cables=readPodCableAttachments(executable,pilot);
    // DisplayPod uses bend .5 for the miniature preview and 1.3 for garage idle,
    // distance 0/max 50. Its shape is fixed; only the attachment frame moves.
    PodCableGeometry cable;deformOriginalPodCable(cable,readPodCableTemplate(executable),garage?1.3f:.5f,0,50);
    for(unsigned i=5;i<9;++i)if(!result.parts[i].meshes.empty()) {
        if(result.parts[i].meshes.size()!=1||result.parts[i].meshes[0].texture!=-1)
            throw std::runtime_error("Unsupported display cable geometry");
        result.parts[i]=Track{};result.parts[i].meshes.push_back(podCableRenderMesh(cable));
    }
    // DisplayPod hides the seated driver; the separate standing puppet occupies part9.
    for(auto &part:result.parts)part.meshes.erase(std::remove_if(part.meshes.begin(),part.meshes.end(),
        [](const Mesh &mesh){return mesh.pilotPart;}),part.meshes.end());
    if(garage){result.shadows=std::move(model.shadows);return result;} // Garage pilot is a separate floor-level actor, not the preview puppet.
    result.pilotProfile=readFrontendPilotProfile(executable,pilot);
    const auto block=Bytes::read(directory+"/out_modelblock.bin").asset(result.pilotProfile.model,2,1);
    result.pilotRoot=block.u32(4);result.pilotPivot=block.u32(8);
    result.parts[9]=parseFrontendScene(block,Bytes::read(directory+"/out_textureblock.bin"));
    if(result.parts[9].transformAnimations.empty())throw std::runtime_error("Standing pilot has no animation");
    for(auto &channel:result.parts[9].transformAnimations) {
        auto &s=channel.clock;s.start=result.pilotProfile.start;s.end=result.pilotProfile.end;s.duration=s.end-s.start;
        s.flags=(s.flags|0x22000050)&~0x4000000u;s.loopTransition=.2f;s.transitionDuration=.2f;
        s.transitionFactor=0;s.transitionKey=s.key;s.transitionTime=int(s.time);
        s.time=s.start;s.key=originalAnimationKey(channel.times,s.time);
    }
    return result;
}
void FrontendRacerAsset::advanceExhaust(float dt,float power) {
    if(!std::isfinite(power)||(power!=-1&&(power<0||power>1)))throw std::runtime_error("Invalid preview power");
    // DisplayPod has no live pod; preview power is 1, garage idle is .1.
    const float value=power>=0?power:garage?.1f:1.f;
    advanceExhaust(dt,std::array<float,2>{value,value});
}
void FrontendRacerAsset::advanceExhaust(float dt,const std::array<float,2> &power) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid preview effect time");
    for(float value:power)if(!std::isfinite(value)||value<0||value>1.5f)throw std::runtime_error("Invalid display engine power");
    PodExhaustInput input;input.pilot=pilot;input.livePod=false;input.displayPower=power;
    input.time=exhaustTime+=dt;input.present=input.materials=0;
    const int headers[]={28,42,29,43};
    for(unsigned part=0;part<9;++part) {
        for(const auto &node:parts[part].transformNodes)
            for(unsigned i=0;i<4;++i)if(node.header==headers[i])input.present|=1u<<i;
        for(const auto &mesh:parts[part].meshes)
            if(mesh.effect.part>=0)input.materials|=1u<<mesh.effect.part;
    }
    const auto frame=updateOriginalPodExhaust(exhaust,input,exhaustRandom);
    PodSteeringPose local;mergePodExhaustTransforms(local,frame);
    for(unsigned part=0;part<9;++part) {
        auto &g=parts[part];evaluatePodSteeringNodes(g.transformNodes,local,g.animatedWorldTransforms);
        for(auto &mesh:g.meshes)updatePodExhaustMaterial(mesh.effect,frame);
    }
}
void FrontendRacerAsset::advancePilot(const FrontendProjector &projector,float dt) {
    pilotVisible=projector.input.secondary&&projector.input.transition>0;
    auto &g=parts[9];updateTrackTransformAnimations(g,dt);
    const auto platform=frontendProjectorPosition(projector,8);
    float pivot=0;
    for(const auto &node:g.transformNodes)if(node.source==pilotPivot)
        pivot=(node.animationTarget<0?node.local:g.animationTargets.at(node.animationTarget).local).m[13];
    // The retail fixed camera lets the pilot leave the small projector and
    // walk toward a distant presentation point. In room-scale VR that exposes
    // the trick, so retain the original animation/scale but keep the puppet's
    // pivot centered in the secondary hologram beam.
    const auto root=frontendPilotProjectionPose(platform,projector.presentationHeight,
        projector.input.secondary?projector.input.transition:0,projector.angle,pivot);
    bool rootFound=false;
    for(unsigned i=0;i<g.transformNodes.size();++i) {
        const auto &node=g.transformNodes[i];
        auto local=node.animationTarget<0?node.local:g.animationTargets.at(node.animationTarget).local;
        if(node.source==pilotRoot){local=root;rootFound=true;}
        if(node.pivotEnabled)local=pivotedNodeTransform(local,node.pivot);
        g.animatedWorldTransforms[i]=node.parent<0?local:g.animatedWorldTransforms.at(node.parent)*local;
    }
    if(!rootFound)throw std::runtime_error("Missing standing pilot root");
    pilotMeshTransforms.resize(g.meshes.size());
    for(unsigned i=0;i<g.meshes.size();++i) {
        const auto &mesh=g.meshes[i];
        if(mesh.transformNode<0)throw std::runtime_error("Unbound standing pilot mesh");
        pilotMeshTransforms[i]=gameTransformToVR(g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
    }
}
std::array<Mat4,9> FrontendRacerAsset::pose(const FrontendCamera &camera,float &angle,float transition,float dt) const {
    std::array<Mat4,9> result;
    const auto main=frontendRacerPose(profile,camera,angle,transition,dt);
    std::copy(main.begin(),main.end(),result.begin());
    const float scale=std::max(.001f,transition*4)*.5f*profile.scale;
    for(unsigned cable=0;cable<4;++cable) {
        const unsigned engine=cable<2?cable:cable+1;
        result[5+cable]=originalPodCableTransform(cables,main[2],main[engine],cable%2?-1.f:1.f,1);
        for(unsigned row=0;row<3;++row) {result[5+cable].m[row]*=scale;result[5+cable].m[8+row]*=scale;}
    }
    return result;
}
std::array<Mat4,9> FrontendRacerAsset::garagePose(double time) const {
    const auto root=frontendGarageRoot(profile);
    return displayPose(time,{root.m[12],root.m[13],root.m[14]});
}
std::array<Mat4,9> FrontendRacerAsset::displayPose(double time,Vec3 position) const {
    std::array<Mat4,9> result;
    const auto main=frontendDisplayPodPose(profile,time,position);
    std::copy(main.begin(),main.end(),result.begin());
    for(unsigned cable=0;cable<4;++cable) {
        result[5+cable]=originalPodCableTransform(cables,main[2],main[cable<2?cable:cable+1],cable%2?-1.f:1.f,1);
        for(unsigned row=0;row<3;++row) {result[5+cable].m[row]*=70;result[5+cable].m[8+row]*=70;}
    }
    return result;
}
const Track &FrontendUnlockScene::part(unsigned index) const {
    if(index==0)return room;
    if(index==10)return droidGeometry;
    if(index>10)throw std::out_of_range("Invalid unlock part");
    return racer.parts.at(index-1);
}
FrontendUnlockScene loadFrontendUnlock(const std::string &directory,const std::string &executable,unsigned pilot,uint32_t droidRandom,uint32_t idleRandom) {
    if(pilot>=23||droidRandom>0x7fffffffu||idleRandom>0x7fffffffu)throw std::runtime_error("Invalid unlock selection/random");
    FrontendUnlockScene scene;scene.racer=loadFrontendRacer(directory,executable,pilot,true);
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    scene.room=parseFrontendScene(models.asset(83,2,1),textures);
    const auto model=models.asset(109,2,1);scene.droidGeometry=parseFrontendScene(model,textures);
    auto profile=readFrontendDroidProfile(executable,0,16);profile.position={0,-1000,-157};profile.heading=0;profile.scale=.3f;
    profile.speed=frontendDroidSpeed(0,droidRandom);scene.droid.profile=profile;scene.droid.initialize(scene.droidGeometry,model);
    // Scene slot0x34 is the pit droid. The original engine-offset lookup
    // reconstructs its actor position after cancelling the animation pivot.
    scene.timeline.reset(profile.position);scene.cameraTimeline.reset(profile.position);scene.idleRandom=idleRandom;
    scene.camera.camera=26;scene.camera.current=scene.camera.start=scene.camera.target=scene.timeline.initial;
    scene.previousCamera=scene.viewCamera=scene.camera.current;scene.racer.advanceExhaust(0,0);scene.place();return scene;
}
void FrontendUnlockScene::advance(float dt,bool accept,bool cancel,bool visible) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid unlock scene frame");
    if(!visible||timeline.done)return;
    timeline.advance(dt,camera.current,accept,cancel);time+=dt;
    constexpr float step=1.f/30;cameraTime+=dt;
    while(cameraTime>=double(step)) {
        previousCamera=camera.current;cameraTimeline.advance(step,camera.current);
        if(cameraTimeline.cameraChanged){camera.start=cameraTimeline.start;camera.target=cameraTimeline.destination;camera.moving=true;}
        if(camera.moving)camera.advance({17,-1,0,0},step);
        else if(cameraTimeline.retargeted) {
            // Original state5 continues a small lateral sway after arrival.
            idleAngle-=step*-40.f;if(idleAngle>360)idleAngle-=360;
            if(!idleSeeded) {
                idleSeeded=true;idleBase=camera.target;
                const auto direction=normalize(camera.current.target-camera.current.eye);
                const auto basis=originalPodPartRotation({},frontendDroidHeading(-direction.x,direction.y),{0,0,1});
                idleRight={basis.m[0],basis.m[1],basis.m[2]};
                idleAngle=float(int(double(idleRandom)*0x1p-31*2))*180;
            }
            const float sine=float(std::sin(double(idleAngle)*3.14159265358979323846/180.));
            camera.current.eye=idleBase.eye+idleRight*(sine*8);
        }
        cameraTime-=step;
    }
    const float blend=std::clamp(float(cameraTime/step),0.f,1.f);
    viewCamera={previousCamera.eye*(1-blend)+camera.current.eye*blend,previousCamera.target*(1-blend)+camera.current.target*blend};
    droid.advance(droidGeometry,dt);racer.advanceExhaust(dt,0);place();
}
void FrontendUnlockScene::place() {
    const auto placement=racer.displayPose(time,timeline.position);
    for(unsigned i=0;i<10;++i) {
        const auto &g=part(i);auto &transforms=meshTransforms[i];transforms.resize(g.meshes.size());
        for(unsigned m=0;m<g.meshes.size();++m) {
            const auto &mesh=g.meshes[m];const auto local=mesh.transformNode<0?Mat4{}:g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind;
            transforms[m]=(i?gameTransformToVR(placement[i-1]):Mat4{})*local;
        }
    }
    meshTransforms[10]=droid.meshTransforms;
}
FrontendGarageScene loadFrontendGarage(const std::string &directory,const std::string &executable,unsigned pilot,unsigned ownedDroids,double time) {
    if(ownedDroids>4||!std::isfinite(time)||time<0)throw std::runtime_error("Invalid garage crew/time");
    FrontendGarageScene scene;scene.racer=loadFrontendRacer(directory,executable,pilot,true);scene.ownedDroids=ownedDroids;scene.time=time;
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    scene.room=parseFrontendScene(models.asset(83,2,1),textures);
    const unsigned equipmentModels[]={60,68,69,68};
    for(unsigned i=0;i<4;++i)scene.equipment[i]=parseFrontendScene(models.asset(equipmentModels[i],2,1),textures);
    scene.pilotActor=loadFrontendShopPilot(directory,executable,pilot);scene.pilotEntry=readFrontendGaragePilotProfile(executable,pilot);
    auto &actor=scene.pilotActor;actor.state={};actor.actor.pivotReady=false;
    actor.state.position=scene.pilotEntry.position;actor.state.target=actor.restrictedIdleTarget=scene.pilotEntry.target;
    actor.state.heading=scene.pilotEntry.heading;actor.state.targetHeading=scene.pilotEntry.targetHeading;actor.enter(0x14);
    scene.cameras=readFrontendCameras(executable);scene.camera.camera=20;scene.camera.current=scene.cameras[20];
    scene.views={20,21};
    const auto model=readPodModelIds(executable,pilot).detailed;
    const auto pod=models.asset(model,2,1);const Mat4 identity;
    for(unsigned i=0;i<3;++i)scene.shadowPresent[i]=readOriginalFirstMeshBounds(pod,pod.u32(4+(62+i)*4),scene.shadowLocalBounds[i],&identity);
    const auto upgradeCameras=frontendGarageUpgradeCameras(frontendGaragePodPose(scene.racer.profile,0),
        frontendGarageViewBounds(scene.shadowLocalBounds,scene.shadowPresent,frontendGarageShadowPose(scene.racer.profile,0)));
    for(unsigned i=0;i<4;++i)scene.cameras[31+i]=upgradeCameras[i];
    if(model!=30) {scene.views.push_back(22);scene.views.push_back(23);}
    if(model==40) {scene.views.push_back(24);scene.views.push_back(25);}
    scene.views.push_back(30);
    scene.focusView(20,false);
    const auto alternate=readPodModelIds(executable,pilot).alternate;
    scene.surface=std::make_unique<GarageCraftSurface>(mergeAlternateModel(pod,models.asset(alternate,2,1),models.asset(alternate,2,0)));
    scene.surface->configureDisplay(readGarageDisplayLod(executable));
    const auto order=originalGarageWorkOrder(scene.workerRandom);const auto poses=scene.workerNodePoses();
    const auto assembly=frontendGaragePodPose(scene.racer.profile,time);
    const std::array<Mat4,3> primary{assembly[0],assembly[1],assembly[2]};
    const auto bounds=frontendGarageViewBounds(scene.shadowLocalBounds,scene.shadowPresent,frontendGarageShadowPose(scene.racer.profile,time));
    const auto droidModel=models.asset(109,2,1);constexpr int states[]={7,8,9,13,14,15};
    scene.welding=parseScrapeAsset(models.asset(49,2,1),textures);
    for(auto &mesh:scene.welding.geometry.meshes){mesh.courseMaterial.primitive={200.f/255,200.f/255,1};mesh.courseMaterial.primitiveAlpha=1;}
    scene.workerAuxiliary=parseFrontendScene(models.asset(70,2,1),textures,false);
    scene.workerGround=parseFrontendScene(models.asset(321,2,1),textures,false);
    // Static models have no registered channels, but rendering still needs
    // the authored node transforms for each mesh's bind mapping.
    scene.workerAuxiliary.animatedWorldTransforms.resize(scene.workerAuxiliary.transformNodes.size());
    scene.workerGround.animatedWorldTransforms.resize(scene.workerGround.transformNodes.size());
    updateTrackTransformAnimations(scene.workerAuxiliary,0);updateTrackTransformAnimations(scene.workerGround,0);
    scene.effectMetadata=readGarageEffectMetadata(executable);
    for(unsigned i=0;i<ownedDroids;++i) {
        auto &worker=scene.workers[i];scene.workerSites[i]=order[i];
        const auto site=originalGarageWorkSite(order[i],bounds,primary,scene.surface->header(1)!=0,scene.surface->header(2)!=0,scene.workerRandom,
            [&](unsigned header,Vec3 query){scene.workerAttachments[i]=scene.surface->closest(header,query,poses);return scene.surface->pose(scene.workerAttachments[i],poses).point;});
        for(unsigned clip=0;clip<6;++clip)scene.workerProfiles[i][clip]=readFrontendDroidProfile(executable,i,states[clip]);
        worker.profile=scene.workerProfiles[i][site.state==14?4:1];worker.profile.position=originalGarageWorkerPosition(order[i],site.point);worker.profile.heading=site.heading;
        worker.profile.speed=frontendDroidSpeed(i,i<3?scene.workerRandom.next():0);
        scene.workerBehavior[i].state=site.state;
        if(site.kind==0){scene.engineResponse.worker=int(i);scene.engineResponse.targetHeader=site.partHeader;}
        scene.workerSounds.record(originalGarageWorkerEntry(site.state,scene.workerBehavior[i].delay,scene.workerRandom));
        scene.workerGeometry[i]=parseFrontendScene(droidModel,textures);worker.initialize(scene.workerGeometry[i],droidModel);
    }
    const auto background=originalGarageBackground(bounds,scene.workerRandom);
    for(unsigned i=0;i<background.size();++i) {
        const auto model=models.asset(background[i].model,2,1);
        scene.backgroundGeometry[i]=parseFrontendScene(model,textures);
        auto &actor=scene.backgroundActors[i];actor.profile=background[i];actor.rootMotion=true;
        actor.initialize(scene.backgroundGeometry[i],model);
    }
    return scene;
}
GarageNodePoses FrontendGarageScene::workerNodePoses() const {
    GarageNodePoses result;if(!surface)return result;const auto assembly=frontendGaragePodPose(racer.profile,time);
    constexpr unsigned headers[]={1,2,5,3,4};for(unsigned i=0;i<5;++i)if(const auto node=surface->header(headers[i]))result[node]=assembly[i];
    return result;
}
void FrontendGarageScene::enterWorker(unsigned index,int state) {
    auto &behavior=workerBehavior.at(index);auto &actor=workers.at(index);behavior.state=state;behavior.elapsed=0;
    workerSounds.record(originalGarageWorkerEntry(state,behavior.delay,workerRandom));
    auto profile=workerProfiles[index].at(state<10?state-7:state-10);
    profile.position=actor.profile.position;profile.heading=actor.profile.heading;profile.speed=actor.profile.speed;
    actor.setProfile(workerGeometry[index],profile);
}
void FrontendGarageScene::advance(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid garage time");
    // Hang updates display exhaust before dispatching the workers' next states.
    if(dt>0)engineResponse.advance(engineResponse.worker<0?-1:workerBehavior.at(engineResponse.worker).state,dt,workerRandom);
    time+=dt;racer.advanceExhaust(dt,engineResponse.displayed);updateTrackTransformAnimations(room,dt);
    for(auto &prop:equipment)updateTrackTransformAnimations(prop,dt);
    pilotActor.advance(dt);
    for(unsigned i=0;i<backgroundActors.size();++i)backgroundActors[i].advance(backgroundGeometry[i],dt);
    if(dt>0)workerSounds.beginFrame();
    const auto poses=workerNodePoses();
    for(unsigned i=0;i<ownedDroids;++i) {
        auto &actor=workers[i];auto &geometry=workerGeometry[i];
        actor.profile.position=originalGarageWorkerPosition(workerSites[i],surface->pose(workerAttachments[i],poses).point);
        actor.advance(geometry,dt);
        if(dt>0) {
            const auto prior=workerBehavior[i].state;
            workerSounds.record(advanceGarageWorkerBehavior(workerBehavior[i],geometry.transformAnimations.front().clock.time,actor.profile.end,dt,workerRandom));
            if(workerBehavior[i].state!=prior)enterWorker(i,workerBehavior[i].state);
        }
    }
    if(dt>0) {
        std::array<Vec3,4> positions{};std::array<float,4> clocks{};
        for(unsigned i=0;i<ownedDroids;++i){positions[i]=workers[i].profile.position;clocks[i]=workerGeometry[i].transformAnimations.front().clock.time;}
        workerEffects.advance(effectMetadata,ownedDroids,positions,clocks,camera.current,workerRandom);
        updateEnergyBinderAnimation(welding,dt);
    }
    if(camera.camera==30) {
        const auto target=pilotFocus(),offset=camera.current.eye-camera.current.target;
        if(camera.moving){camera.target={target+offset,target};cameras[30]=camera.target;}
        else camera.current=cameras[30]={target+offset,target};
    }
    FrontendCameraContext context;context.screen=8;camera.advance(context,dt);
}
void FrontendGarageScene::selectView(int direction) {
    const auto it=std::find(views.begin(),views.end(),camera.camera);
    const int index=it==views.end()?0:int(it-views.begin());
    focusView(views.at((index+direction+int(views.size()))%int(views.size())),true);
}
void FrontendGarageScene::focusView(unsigned view,bool preserveOffset) {
    orbitActive=false;
    if(view==30) {const auto target=pilotFocus();cameras[30]={target+(camera.current.eye-camera.current.target),target};}
    else cameras.at(view)=frontendGarageCamera(frontendGaragePodPose(racer.profile,time),view,camera.current,preserveOffset,cameraRandom);
    camera.focus(cameras,view);
}
void FrontendGarageScene::manipulate(float x,float y,float zoom,float dt) {
    if(x==0&&y==0&&zoom==0)return;
    if(!orbitActive){orbit.reset(camera.current);orbitActive=true;}
    camera.current=orbit.step(camera.current.target,x,y,zoom,dt);camera.moving=false;
    camera.target=camera.start=camera.current;camera.eyeSpeed=camera.targetSpeed=0;
}
void FrontendGarageScene::prepareUpgrades(unsigned selected) {
    if(selected>=8)throw std::runtime_error("Invalid garage upgrade selection");
    orbitActive=false;
    const auto views=frontendGarageUpgradeCameras(frontendGaragePodPose(racer.profile,time),
        frontendGarageViewBounds(shadowLocalBounds,shadowPresent,frontendGarageShadowPose(racer.profile,time)));
    for(unsigned i=0;i<4;++i)cameras[31+i]=views[i];
    camera.focus(cameras,selected==7?26:31+selected%4);
}
const Track &FrontendGarageScene::part(unsigned index) const {
    if(index<9)return racer.parts[index];
    if(index==9)return room;
    if(index<14)return equipment.at(index-10);
    if(index==14)return pilotActor.model;
    if(index<19)return workerGeometry.at(index-15);
    if(index==19)return welding.geometry;
    if(index==20)return workerAuxiliary;
    if(index==21)return workerGround;
    if(index<24)return backgroundGeometry.at(index-22);
    if(index<27)return racer.shadows.at(index-24);
    throw std::runtime_error("Invalid garage part");
}
FrontendGarageUpgrades loadFrontendGarageUpgrades(const std::string &directory,const std::string &executable,const CareerProfile &profile) {
    FrontendGarageUpgrades result;result.levels=profile.levels;result.health=profile.health;
    const auto catalog=readCareerUpgrades(executable);
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    for(unsigned i=0;i<8;++i) {
        if(i<7&&profile.levels[i]>5)throw std::runtime_error("Invalid fitted upgrade level");
        const auto id=i<7?catalog.at(i*6+profile.levels[i]).model:109;
        result.modelIds[i]=id;const auto asset=models.asset(id,2,1);result.roots[i]=asset.u32(4);
        result.models[i]=parseFrontendScene(asset,textures,false);
        // Retail hides the static droid's header3 attachment when present.
        if(i==7&&asset.u32(16)) {
            const auto hidden=asset.u32(16);auto &meshes=result.models[i].meshes;
            meshes.erase(std::remove_if(meshes.begin(),meshes.end(),[&](const Mesh &m){
                for(auto p=m.visualPath;p;p=p->parent)if(p->source==hidden)return true;return false;
            }),meshes.end());
        }
    }
    result.sprites=readFrontendUpgradeSprites(directory+"/out_spriteblock.bin");return result;
}
void FrontendGarageUpgrades::advance(float dt,bool visible) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid upgrade display time");
    phase=std::clamp(float(double(phase)+(visible?1:-1)*double(dt)),0.f,.4f);
    angle=float(double(angle)+double(dt)*40);if(angle>360)angle=std::fmod(angle,360.f);
}
void FrontendGarageUpgrades::place(const FrontendCamera &camera) {
    for(unsigned i=0;i<8;++i) {
        auto &g=models[i];auto &transforms=meshTransforms[i];const auto placement=frontendUpgradeGridPose(camera,i,selected,phase,angle);
        g.animatedWorldTransforms.resize(g.transformNodes.size());bool found=false;
        for(unsigned n=0;n<g.transformNodes.size();++n) {
            const auto &node=g.transformNodes[n];auto local=node.local;
            if(node.source==roots[i]){local=placement;found=true;}
            if(node.pivotEnabled)local=pivotedNodeTransform(local,node.pivot);
            g.animatedWorldTransforms[n]=node.parent<0?local:g.animatedWorldTransforms.at(node.parent)*local;
        }
        if(!found)throw std::runtime_error("Missing upgrade display model root");
        transforms.resize(g.meshes.size());
        for(unsigned m=0;m<g.meshes.size();++m) {
            const auto &mesh=g.meshes[m];if(mesh.transformNode<0)throw std::runtime_error("Unbound upgrade display mesh");
            transforms[m]=gameTransformToVR(g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
        }
    }
}
FrontendCeremonyScene loadFrontendCeremony(const std::string &directory,const std::string &executable,
        const std::array<unsigned,3> &winners,const std::array<unsigned,3> &roster,const std::array<uint32_t,3> &random) {
    FrontendCeremonyScene scene;scene.winners=winners;scene.roster=roster;
    scene.metadata=readFrontendCeremonyMetadata(executable);scene.timeline.reset(scene.metadata,roster,random);scene.cameraTimeline=scene.timeline;
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    const unsigned ids[]{127,124,124,124,123,125,126};
    for(unsigned i=0;i<7;++i) {
        const auto model=models.asset(ids[i],2,1);scene.roots[i]=model.u32(4);scene.parts[i]=parseFrontendScene(model,textures,false);
    }
    for(unsigned i=0;i<3;++i) {
        if(winners[i]>=23)throw std::runtime_error("Invalid podium winner");
        auto profile=readShopPilotClips(executable,winners[i])[13];profile.scale=.1f;profile.heading=-90;
        profile.position={0,i==2?150.f:-150.f*i,0};
        const auto model=models.asset(profile.model,2,1);scene.parts[7+i]=parseFrontendScene(model,textures);
        auto &actor=scene.actors[i];actor.profile=profile;actor.initialize(scene.parts[7+i],model);
    }
    scene.camera.current=scene.camera.start=scene.camera.target=scene.timeline.destination;
    scene.previousCamera=scene.viewCamera=scene.camera.current;scene.place();return scene;
}
void FrontendCeremonyScene::advance(float dt,bool visible) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid podium frame time");
    if(!visible||timeline.done)return;
    timeline.advance(dt);
    // Retail camera stepping applies delta twice. Preserve its authored 30-Hz
    // pace independently of Quest refresh rate; interpolate the display view.
    constexpr float cameraStep=1.f/30;cameraTime+=dt;
    while(cameraTime>=double(cameraStep)) {
        previousCamera=camera.current;cameraTimeline.advance(cameraStep);
        if(cameraTimeline.cameraChanged) {
            // SetHoloCameraTarget(..., preserveStart=1) retains the start
            // snapshots and carried speeds through these retargets.
            camera.target=cameraTimeline.destination;camera.moving=true;
        }
        camera.advance({16,-1,0,0},cameraStep);cameraTime-=cameraStep;
    }
    const float blend=std::clamp(float(cameraTime/cameraStep),0.f,1.f);
    viewCamera={previousCamera.eye*(1-blend)+camera.current.eye*blend,
        previousCamera.target*(1-blend)+camera.current.target*blend};
    for(unsigned i=0;i<3;++i) {
        actors[i].profile.position.z=timeline.height[i];actors[i].advance(parts[7+i],dt);
    }
    place();
}
void FrontendCeremonyScene::place() {
    for(unsigned i=0;i<7;++i) {
        auto &g=parts[i];auto &transforms=meshTransforms[i];Mat4 placement;
        const float scale=i?.1f:.4f;placement.m[0]=placement.m[5]=placement.m[10]=scale;
        if(i) {
            const unsigned actor=(i-1)%3;const auto &p=actors[actor].profile.position;
            placement.m[12]=p.x;placement.m[13]=p.y;placement.m[14]=p.z;
        }
        g.animatedWorldTransforms.resize(g.transformNodes.size());bool found=false;
        for(unsigned n=0;n<g.transformNodes.size();++n) {
            const auto &node=g.transformNodes[n];auto local=node.local;
            if(node.source==roots[i]){local=placement;found=true;}
            if(node.pivotEnabled)local=pivotedNodeTransform(local,node.pivot);
            g.animatedWorldTransforms[n]=node.parent<0?local:g.animatedWorldTransforms.at(node.parent)*local;
        }
        if(!found)throw std::runtime_error("Missing podium scenery root");
        transforms.resize(g.meshes.size());
        for(unsigned m=0;m<g.meshes.size();++m) {
            const auto &mesh=g.meshes[m];if(mesh.transformNode<0)throw std::runtime_error("Unbound podium scenery mesh");
            transforms[m]=gameTransformToVR(g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
        }
    }
    for(unsigned i=0;i<3;++i)meshTransforms[7+i]=actors[i].meshTransforms;
}
static FrontendCantinaActors loadCantinaActors(const Bytes &models,const Bytes &textures,const std::string &executable,
    uint32_t mask,unsigned profileSlot,OriginalRandom &random) {
    FrontendCantinaActors scene;scene.pilotMask=mask;scene.profileSlot=profileSlot;
    scene.visitorSelection=originalCantinaVisitors(mask,random);
    std::array<OriginalRandom,2> initial;
    // Original puppet initialization consumes a general timer and idle delay,
    // including the hidden type-one placeholder, before room placement.
    for(auto &seed:initial){seed=random;random.next();random.next();}
    for(unsigned i=0;i<4;++i)random.next(); // The two fixed puppets' unused timers.
    scene.backgroundLayout=originalCantinaBackground(readCantinaBackgroundMetadata(executable),scene.visitorSelection.seatedPilot<0,random);
    for(unsigned i=0;i<2;++i) {
        const auto &profile=scene.backgroundLayout.actors[i];const auto model=models.asset(profile.model,2,1);
        scene.backgroundGeometry[i]=parseFrontendScene(model,textures);
        auto &actor=scene.backgroundActors[i];actor.profile=profile;actor.rootMotion=true;
        actor.initialize(scene.backgroundGeometry[i],model);
        const int pilot=i?scene.visitorSelection.seatedPilot:int(scene.visitorSelection.standingPilot);
        if(pilot<0)continue;
        auto &p=scene.visitingPilots[i].emplace();p.pilot=unsigned(pilot);p.slot=56+i;p.clips=readShopPilotClips(executable,p.pilot);
        p.random=initial[i];p.random.next();p.idleDelay=float(double(p.random.next())*0x1p-31*2+3);
        p.state={};p.state.lastIdle=0;
        p.state.position=p.state.target=i?scene.backgroundLayout.visitorPosition:scene.backgroundLayout.standingPosition;
        p.state.heading=p.state.targetHeading=scene.backgroundLayout.standingHeading;
        p.restrictedIdleTarget=readFrontendCameras(executable)[1].target;
        const auto puppet=models.asset(p.clips[0].model,2,1);p.model=parseFrontendScene(puppet,textures);
        p.actor.profile=p.clips[5];p.actor.profile.position=p.state.position;p.actor.profile.heading=p.state.heading;
        p.actor.cancelAnimatedYaw=true;p.actor.rootMotion=true;p.actor.initialize(p.model,puppet);p.enter(17);
    }
    return scene;
}
FrontendCantinaActors loadFrontendCantinaActors(const std::string &directory,const std::string &executable,
    uint32_t mask,unsigned profileSlot,uint32_t seed) {
    OriginalRandom random{seed};return loadCantinaActors(Bytes::read(directory+"/out_modelblock.bin"),Bytes::read(directory+"/out_textureblock.bin"),executable,mask,profileSlot,random);
}
const Track &FrontendCantinaActors::actorPart(unsigned index) const {
    if(index<2)return backgroundGeometry.at(index);
    const auto &pilot=visitingPilots.at(index-2);return pilot?pilot->model:emptyVisitor;
}
void FrontendCantinaActors::advanceCantinaActors(float dt) {
    if(!actorsPresented)return;
    for(unsigned i=0;i<2;++i)backgroundActors[i].advance(backgroundGeometry[i],dt);
    if(dt>0)for(auto &pilot:visitingPilots)if(pilot)pilot->advance(dt);
}
const Track &FrontendCourseScene::part(unsigned index) const {
    if(index==0)return room;
    if(index==1)return projector.geometry;
    if(index==2)return moon;
    if(index<11)return planets.at(index-3);
    if(index>=36)return actorPart(index-36);
    return maps.at(index-11);
}
FrontendCourseScene loadFrontendCourseScene(const std::string &directory,const std::string &executable,uint32_t pilotMask,unsigned profileSlot) {
    FrontendCourseScene scene;
    scene.assetDirectory=directory;scene.assetExecutable=executable;
    scene.fonts=readFrontendFonts(executable);
    scene.hubLabels=readFrontendHubLabels(executable);
    scene.courseOptionLabels=readFrontendCourseWinningsLabels(executable);
    scene.courseInfoArtwork=loadFrontendCourseInfoArtwork(directory,executable);
    scene.statSprites=readFrontendStatSprites(directory+"/out_spriteblock.bin");
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    scene.cameras=readFrontendCameras(executable);
    scene.room=parseFrontendScene(models.asset(154,2,1),textures);
    scene.projector=loadFrontendProjector(models.asset(175,2,1),textures,scene.cameras[36]);
    scene.moon=parseFrontendScene(models.asset(81,2,1),textures);
    for(unsigned i=0;i<8;++i) {
        scene.planets[i]=parseFrontendScene(models.asset(frontendPlanetModel(i),2,1),textures);
        if(scene.planets[i].textures.empty())throw std::runtime_error("Planet has no surface texture");
        const auto at=std::max_element(scene.planets[i].textures.begin(),scene.planets[i].textures.end(),
            [](const Texture &a,const Texture &b){return size_t(a.width)*a.height<size_t(b.width)*b.height;});
        scene.planetSurfaceTextures[i]=unsigned(at-scene.planets[i].textures.begin());
    }
    for(unsigned i=0;i<25;++i) {
        scene.maps[i]=parseFrontendScene(models.asset(frontendTrackPreview(i).model,2,1),textures);
        scene.courses[i]=readCourseRaceInfo(executable,trackCatalog[i].model,trackCatalog[i].spline);
    }
    scene.system=initializeFrontendPlanets([&](){return scene.random.next();});
    static_cast<FrontendCantinaActors&>(scene)=loadCantinaActors(models,textures,executable,pilotMask,profileSlot,scene.random);
    scene.camera.current=scene.cameras[36];scene.camera.focus(scene.cameras,37);
    scene.projector.input.primary=true;
    scene.projector.input.eye=scene.camera.current.eye;scene.projector.input.target=scene.camera.current.target;
    scene.projectorFrame=scene.projector.update(0,[&](){return scene.random.next();});
    return scene;
}
void FrontendCourseScene::select(unsigned catalogIndex) {
    if(catalogIndex>=courses.size())throw std::runtime_error("Invalid front-end course");
    if(course!=catalogIndex) {course=catalogIndex;transition=0;}
}
void FrontendCourseScene::advance(float dt) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid front-end time");
    advanceCantinaActors(dt);
    transition=hub?0:std::min(1.f,transition+dt*3.3f);
    camera.advance({hub?3u:details?13u:12u,-1,0,0},dt);
    const unsigned planet=courses.at(course).planet;
    updateFrontendPlanet(system.planets.at(planet),dt);
    const auto range=system.moonRanges.at(planet);
    for(int i=range[0];i<=range[1];++i)updateFrontendMoon(system.moons.at(i),dt);
    projector.input.transition=transition;
    projector.input.eye=camera.current.eye;projector.input.target=camera.current.target;
    projectorFrame=projector.update(dt,[&](){return random.next();});
}
}
