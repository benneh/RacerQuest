// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
namespace rq {
const Track &FrontendVehicleIntroScene::part(unsigned index) const {
    if(index<11)return cantina.part(index);
    if(index<13)return cantina.backgroundGeometry.at(index-11);
    return guides.at(index-13).model();
}
Mat4 FrontendVehicleIntroScene::meshTransform(unsigned part,unsigned mesh,const Mat4 &world) const {
    if(part==1)return world*cantina.projector.meshTransforms.at(mesh);
    if(part>=13)return guides.at(part-13).transforms().at(mesh);
    if(part>=11)return cantina.backgroundActors.at(part-11).meshTransforms.at(mesh);
    return world;
}
bool FrontendVehicleIntroScene::meshVisible(unsigned part,unsigned mesh) const {
    return part!=1||cantina.projector.meshVisible.at(mesh);
}
FrontendVehicleIntroScene loadFrontendVehicleIntro(const std::string &directory,const std::string &executable,
        bool tournament,uint32_t mask,unsigned slot) {
    FrontendVehicleIntroScene scene;scene.metadata=readFrontendVehicleIntroMetadata(executable);
    scene.cantina=loadFrontendCourseScene(directory,executable,mask,slot);
    const auto &visitors=scene.cantina.visitorSelection;
    const std::array<int,2> pilots{int(visitors.standingPilot),visitors.seatedPilot};
    scene.placement=frontendVehicleIntroPlacement(scene.metadata,tournament,{2,pilots[1]<0?1u:2u},scene.cantina.random);
    scene.selectedGuide=scene.placement.selectedSlot-56;
    for(unsigned i=0;i<2;++i) {
        const auto &entry=scene.placement.actors[i];scene.guides[entry.slot-56]=loadFrontendVehicleIntroGuide(directory,executable,pilots[entry.slot-56],entry,i==0?scene.placement.idleDelayOverride:-1);
        // The guide layer owns these models during the intro, so the dormant
        // course-browser visitor copies need not retain their geometry.
        scene.cantina.visitingPilots[entry.slot-56].reset();
    }
    auto &guide=scene.guides[scene.selectedGuide];
    if(guide.kind==1) {
        guide.droidRouteStart=guide.droid.profile.position;
        guide.droidTowerClearance=true;guide.placeDroid();
        auto exitTarget=scene.metadata.walkTarget;exitTarget.y=-320;guide.prepareDroidDisplayRoute(exitTarget);
    }
    scene.random=scene.cantina.random;scene.camera.current=scene.cantina.cameras[39];scene.camera.start=scene.camera.target=scene.camera.current;
    scene.camera.camera=39;scene.previousCamera=scene.viewCamera=scene.camera.current;
    FrontendVehicleIntroInput input;input.camera=scene.camera.current;input.actorKind=scene.guides[scene.selectedGuide].kind;
    input.actorHeight=scene.guides[scene.selectedGuide].height;input.actorPosition=input.trackingPoint=scene.guides[scene.selectedGuide].position();
    scene.frame=scene.timeline.advance(scene.metadata,input,scene.random);
    scene.camera.target=*scene.frame.camera;scene.camera.moving=true;
    scene.cantina.projector.input.primary=true;scene.cantina.projector.input.secondary=false;
    scene.cantina.projector.input.transition=1;scene.cantina.projector.input.eye=scene.camera.current.eye;scene.cantina.projector.input.target=scene.camera.current.target;
    scene.cantina.projectorFrame=scene.cantina.projector.update(0,[&]{return scene.cantina.random.next();});scene.place();return scene;
}
void FrontendVehicleIntroScene::advance(float dt,bool accept,bool cancel,bool visible) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid vehicle-intro scene frame");
    frame={};sounds={};if(!visible||timeline.done||(dt==0&&!accept&&!cancel))return;
    auto &guide=guides[selectedGuide];FrontendVehicleIntroInput input;
    input.camera=camera.current;input.cameraMoving=camera.moving;input.actorKind=guide.kind;input.actorHeight=guide.height;
    input.actorPosition=input.trackingPoint=guide.position();input.dt=dt;input.accept=accept;input.cancel=cancel;
    frame=timeline.advance(metadata,input,random);rewindPending|=frame.rewindAudio;time+=dt;
    camera.current.target=frame.cameraTarget;
    if(frame.actorTargetChanged)guide.setTarget(frame.actorTarget);
    if(frame.restoreActor)guide.restore(frame.restorePosition);else if(frame.actorAnimation>=0)guide.command(frame.actorAnimation);
    if(frame.camera){camera.start=camera.current;camera.target=*frame.camera;camera.moving=true;}
    for(auto &actor:guides)actor.advance(dt);
    for(unsigned i=0;i<2;++i)cantina.backgroundActors[i].advance(cantina.backgroundGeometry[i],dt);
    constexpr float step=1.f/30;cameraTime+=dt;
    while(cameraTime>=double(step)) {
        previousCamera=camera.current;camera.advance({18,-1,0,0},step);cameraTime-=step;
    }
    const float blend=std::clamp(float(cameraTime/step),0.f,1.f);
    viewCamera={previousCamera.eye*(1-blend)+camera.current.eye*blend,previousCamera.target*(1-blend)+camera.current.target*blend};
    // DrawHoloPlanet advances every planet and moon, not only the selected one.
    if(frame.drawPlanet) {
        for(auto &planet:cantina.system.planets)updateFrontendPlanet(planet,dt);
        for(auto &moon:cantina.system.moons)updateFrontendMoon(moon,dt);
        sounds.emit({79,6,.125f,1,true});
    }
    cantina.projector.input.transition=timeline.transition;cantina.projector.input.eye=viewCamera.eye;cantina.projector.input.target=viewCamera.target;
    cantina.projectorFrame=cantina.projector.update(dt,[&]{return cantina.random.next();});place();
}
void FrontendVehicleIntroScene::place() {
    draws.clear();for(unsigned part:{0u,1u,11u,12u,13u,14u})draws.push_back({part,{}});
    if(!frame.drawPlanet)return;
    const auto planet=timeline.planet;const auto &spin=cantina.system.planets.at(planet);
    const auto originalCamera=vrTransformToGame(frontendCameraPose(viewCamera));
    const auto holo=Mat4::translation(viewCamera.target);const auto center=metadata.platformTarget;
    draws.push_back({3+planet,gameTransformToVR(frontendPlanetTransform(planet,spin,originalCamera,holo,center,frame.planetAmount,18.47f))});
    const auto range=cantina.system.moonRanges.at(planet);
    for(int moon=range[0];moon<=range[1];++moon)draws.push_back({2,gameTransformToVR(frontendMoonTransform(spin,cantina.system.moons.at(moon),originalCamera,holo,center,frame.planetAmount))});
}
}
