// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
namespace rq {
const Track &FrontendTauntScene::part(unsigned index) const {
    if(!index)return room;
    if(index>20)throw std::out_of_range("Invalid taunt scene part");
    const unsigned actor=(index-1)/10,part=(index-1)%10;
    return part==9?pilots[actor].model:racers[actor].parts[part];
}
FrontendTauntScene loadFrontendTaunt(const std::string &directory,const std::string &executable,unsigned local,unsigned rival) {
    if(local>=23||rival>=23)throw std::runtime_error("Invalid taunt pilots");
    FrontendTauntScene scene;scene.metadata=readFrontendTauntMetadata(executable);
    const auto fonts=readFrontendFonts(executable);const auto labels=readFrontendTauntLines(executable);
    scene.captions[0]=renderFrontendTauntCaption(fonts,frontendTauntGlyphs(fonts,labels[rival],true));
    scene.captions[1]=renderFrontendTauntCaption(fonts,frontendTauntGlyphs(fonts,labels[local],false));
    const auto models=Bytes::read(directory+"/out_modelblock.bin"),textures=Bytes::read(directory+"/out_textureblock.bin");
    scene.room=parseFrontendScene(models.asset(83,2,1),textures);
    const auto entries=frontendTauntPilotEntries();
    for(unsigned i=0;i<2;++i) {
        const unsigned pilot=i?rival:local;scene.racers[i]=loadFrontendRacer(directory,executable,pilot,true);
        auto &actor=scene.pilots[i];actor=loadFrontendShopPilot(directory,executable,pilot);actor.slot=entries[i].slot;
        actor.state={};actor.actor.pivotReady=false;actor.state.position=entries[i].position;
        actor.state.target=actor.restrictedIdleTarget=entries[i].target;
        actor.state.heading=entries[i].heading;actor.state.targetHeading=entries[i].targetHeading;
        actor.enter(entries[i].state);actor.actor.place(actor.model);
        // UpdateTauntScene requests full display engine power, unlike garage idle.
        scene.racers[i].advanceExhaust(0,1);
    }
    scene.timeline.advance(scene.metadata,local,rival,0);scene.place();return scene;
}
void FrontendTauntScene::advance(float dt,bool accept,bool cancel,bool visible) {
    if(!std::isfinite(dt)||dt<0||dt>.25f)throw std::runtime_error("Invalid taunt scene frame");
    frame={};if(!visible||timeline.done)return;
    frame=timeline.advance(metadata,racers[0].pilot,racers[1].pilot,dt,accept,cancel);
    time+=dt;
    for(unsigned i=0;i<2;++i) {
        if(frame.animationState[i]>=0)pilots[i].enter(frame.animationState[i]);
        pilots[i].advance(dt);racers[i].advanceExhaust(dt,1);
    }
    place();
}
void FrontendTauntScene::place() {
    viewCamera=timeline.camera;
    meshTransforms[0].assign(room.meshes.size(),Mat4{});
    for(unsigned i=0;i<2;++i) {
        const auto pose=racers[i].displayPose(time,timeline.podPositions[i]);
        for(unsigned p=0;p<9;++p) {
            const auto &g=racers[i].parts[p];auto &transforms=meshTransforms[1+i*10+p];transforms.resize(g.meshes.size());
            for(unsigned m=0;m<g.meshes.size();++m) {
                const auto &mesh=g.meshes[m];const auto local=mesh.transformNode<0?Mat4{}:g.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind;
                transforms[m]=gameTransformToVR(pose[p])*local;
            }
        }
        meshTransforms[10+i*10]=pilots[i].actor.meshTransforms;
    }
}
}
