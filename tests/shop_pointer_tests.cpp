// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_comfort.hpp"
#include "shop_pointer.hpp"
#include "career.hpp"
#include <iostream>
using namespace rq;

int main(int argc,char **argv) {
    if(argc!=3)return 2;
    const std::string dir=argv[2];
    const auto models=Bytes::read(dir+"/out_modelblock.bin"),textures=Bytes::read(dir+"/out_textureblock.bin");
    const auto profile=readFrontendShopProfile(argv[1]);
    const auto origin=Mat4::translation({.2f,1.4f,.3f})*Mat4::yaw(.7f);
    const auto placement=origin*inverseRigid(frontendCameraPose(comfortPartsShopView(profile.counter)))*
        gameTransformToVR(frontendShopPartPose(profile,0,0));
    unsigned count=0;
    for(const auto &item:readCareerUpgrades(argv[1])) {
        const auto part=parseFrontendScene(models.asset(item.model,2,1),textures,false);
        Vec3 hit;
        if(shopPartHit(part,placement,origin*Mat4::yaw(3.14159f),hit))return 1;
        Vec3 center{};
        float largest=0;
        for(const auto &mesh:part.meshes)for(size_t i=0;i+2<mesh.indices.size();i+=3) {
            const auto a=mesh.vertices[mesh.indices[i]].p,b=mesh.vertices[mesh.indices[i+1]].p,c=mesh.vertices[mesh.indices[i+2]].p;
            const float area=length(cross(b-a,c-a));
            if(area>largest){largest=area;center=(a+b+c)*(1.f/3);}
        }
        for(float hand:{-.22f,.22f}) {
            const auto start=origin.point({hand,-.35f,-.25f});
            const auto target=placement.point(center),back=normalize(start-target);
            auto aim=Mat4::translation(start);
            aim.m[8]=back.x;aim.m[9]=back.y;aim.m[10]=back.z;
            if(!largest||!shopPartHit(part,placement,aim,hit)||length(hit-start)>length(target-start)+.001f) {
                std::cerr<<"Failed model "<<item.model<<" hand "<<hand<<"\n";return 1;
            }
        }
        ++count;
    }
    std::cout<<"Both hands hit "<<count<<" shop models, backward rays missed\n";
}
