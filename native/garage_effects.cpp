// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_effects.hpp"
#include "pod_animation.hpp"
namespace rq {
#pragma clang fp contract(off)
void GarageWorkEffects::advance(const GarageEffectMetadata &meta,unsigned count,const std::array<Vec3,4> &positions,
    const std::array<float,4> &clocks,const FrontendCamera &camera,OriginalRandom &random) {
    if(count>4)throw std::runtime_error("Invalid garage effect count");
    light.ambient={80,75,50};light.colour={255,255,200};light.direction={0,0,-40000};
    const float heading=frontendDroidHeading(camera.eye.x-camera.target.x,camera.target.y-camera.eye.y);
    for(unsigned i=0;i<count;++i) {
        const float scale=float(double(random.next())*0x1p-31*2.5+2);
        const auto p=positions[i];auto &effect=workers[i];
        // Retail preserves prior node state when the position fails this gate.
        if(p.z<=-157)continue;
        effect.sparkVisible=false;
        if(meta.begin<=double(clocks[i])&&double(clocks[i])<=meta.end) {
            light.ambient.z=float(double(random.next())*0x1p-31*120+20);
            effect.spark=originalPodPartRotation(originalPodPartRotation({},heading,{0,0,1}),-90,{0,1,0});
            for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)effect.spark.m[c*4+r]*=scale;
            effect.spark.m[12]=p.x-(p.x<0?-30.f:30.f);effect.spark.m[13]=p.y;effect.spark.m[14]=p.z+13;
            effect.sparkVisible=true;
        }
        effect.auxiliary=effect.ground=Mat4{};
        effect.auxiliary.m[0]=effect.auxiliary.m[5]=effect.auxiliary.m[10]=.3f;
        effect.ground.m[0]=effect.ground.m[5]=effect.ground.m[10]=.3f;
        effect.auxiliary.m[12]=effect.ground.m[12]=p.x;effect.auxiliary.m[13]=effect.ground.m[13]=p.y;
        effect.auxiliary.m[14]=p.z-30.000001907348633f;effect.ground.m[14]=-157;
        effect.auxiliaryVisible=effect.groundVisible=true;
    }
}
}
