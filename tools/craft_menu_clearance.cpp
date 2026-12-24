// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_scene.hpp"
#include "frontend_comfort.hpp"
#include <iostream>
#include <limits>
using namespace rq;
struct Clearance {
    float depth=std::numeric_limits<float>::max(),bearing=0;
    unsigned long long vertices=0;
    void add(const Clearance &b){depth=std::min(depth,b.depth);bearing=std::max(bearing,b.bearing);vertices+=b.vertices;}
};
// Same bind/reference selection as the shared renderer, before projection.
Clearance measure(const FrontendRacerAsset &r,const std::array<Mat4,9> &placements,const FrontendCamera &camera) {
    const auto view=inverseRigid(frontendCameraPose(camera));Clearance result;
    for(unsigned p=0;p<5;++p){const auto &part=r.parts[p];const auto root=gameTransformToVR(placements[p]);
        for(const auto &mesh:part.meshes){
            if(mesh.effect.part>=0)continue; // Material-gated exhaust isn't solid craft.
            const auto local=mesh.transformNode<0?Mat4{}:gameTransformToVR(part.animatedWorldTransforms.at(mesh.transformNode)*mesh.inverseBind);
            const auto reference=mesh.referenceTransformNode<0?Mat4{}:gameTransformToVR(part.animatedWorldTransforms.at(mesh.referenceTransformNode)*mesh.referenceInverseBind);
            for(const auto &vertex:mesh.vertices){const auto point=view.point(root.point((vertex.referencePart>.5f?reference:local).point(vertex.p)));
                if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))throw std::runtime_error("Nonfinite craft geometry");
                result.depth=std::min(result.depth,-point.z);result.bearing=std::max(result.bearing,std::abs(std::atan2(point.x,-point.z))*180.f/3.14159265f);++result.vertices;
            }
        }
    }return result;
}
int main(int argc,char **argv){try{
    if(argc!=3)throw std::runtime_error("craft_menu_clearance executable assets");
    const std::string exe=argv[1],assets=argv[2];const auto models=Bytes::read(assets+"/out_modelblock.bin");Clearance total;
    for(unsigned pilot=0;pilot<23;++pilot){auto racer=loadFrontendRacer(assets,exe,pilot,true);racer.advanceExhaust(0,0);Clearance unlock,garage;
        const auto camera=comfortPresentationView(6,{});
        for(double time:{0.,3.,6.,9.,12.})for(float y:{0.f,300.f,600.f,900.f,1200.f})unlock.add(measure(racer,racer.displayPose(time,{0,y,50}),camera));
        const auto bounds=comfortGarageSolidBounds(racer,0);const std::array<bool,3> present{true,false,false};
        for(unsigned stop=0;stop<4;++stop){const auto observer=comfortGarageView(bounds,present,stop);Clearance current;
            for(double time:{0.,3.,6.,9.,12.})current.add(measure(racer,racer.garagePose(time),observer));
            if(current.depth<.5f)std::cout<<"NEAR pilot "<<pilot<<" stop "<<stop<<" depth "<<current.depth<<" eye "<<observer.eye.x<<','<<observer.eye.y<<','<<observer.eye.z<<'\n';
            garage.add(current);}
        std::cout<<"pilot "<<pilot<<" unlockDepth "<<unlock.depth<<" garageDepth "<<garage.depth<<" unlockBearing "<<unlock.bearing<<" garageBearing "<<garage.bearing<<" vertices "<<(unlock.vertices+garage.vertices)<<'\n'<<std::flush;
        if(!unlock.vertices||!garage.vertices||unlock.depth<.5f||garage.depth<.5f)throw std::runtime_error("Stationary camera too close to craft");
        total.add(unlock);total.add(garage);
    }
    std::cout<<"PASS 23 craft;25 incoming poses and20 garage poses per craft;minimum plane clearance "<<total.depth<<"m;vertices "<<total.vertices<<". Bearings describe natural head-turn range,not full-model forward-FOV acceptance.\n";
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
