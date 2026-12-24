// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "hover_pads.hpp"
namespace rq {
// F3 binds Podd headers62..64 to hover-pad transforms1..3. Pad0 is the
// centre contact sample, not a fourth detailed-pod shadow.
inline std::array<Mat4,3> podShadowTransforms(const HoverPads &previous,const HoverPads &current,
                                            bool previousReady,bool ready,float blend) {
    std::array<Mat4,3> out;
    const float t=std::isfinite(blend)?std::clamp(blend,0.f,1.f):1.f;
    for(unsigned i=0;i<3;++i) {
        const auto &a=previous.transforms[i+1],&b=current.transforms[i+1];out[i]=b;
        if(!ready)out[i].m[14]=-100000;
        else if(previousReady&&a.m[14]!=-100000&&b.m[14]!=-100000)
            for(unsigned n=0;n<16;++n)out[i].m[n]=a.m[n]+(b.m[n]-a.m[n])*t;
    }
    return out;
}
// Preserve the original ground projection while following the independently
// animated right engine, left engine and cockpit anchors across that surface.
inline void animatePodShadowTransforms(std::array<Mat4,3> &shadows,const Mat4 &body,
                                       const std::array<Mat4,5> &parts,
                                       const std::array<Vec3,5> &restOffsets) {
    for(unsigned p=0;p<3;++p)if(shadows[p].m[14]!=-100000) {
        const auto rest=body.point(restOffsets[p]);const auto animated=parts[p].point({});
        shadows[p].m[12]+=animated.x-rest.x;shadows[p].m[13]+=animated.y-rest.y;
    }
}
// Route-only rivals stop maintaining original hover-pad matrices at distance
// 100. Rebuild the same three projections on the displayed route plane so the
// shadow range can follow an enhanced visual-detail distance instead.
inline std::array<Mat4,3> projectedPodShadowTransforms(const PodVisualOffsets &offsets,Vec3 position,
                                                       Vec3 forward,Vec3 up,float groundDistance,
                                                       int distance,int detailDistance) {
    HoverPads pads;
    if(distance>=detailDistance) {
        for(auto &transform:pads.transforms)transform.m[14]=-100000;
        return podShadowTransforms({},pads,false,true,1);
    }
    const Vec3 right=normalize(cross(forward,up));
    updateOriginalHoverPads(pads,offsets,right,normalize(forward),normalize(up),position,normalize(up),
                            groundDistance,-1);
    return podShadowTransforms({},pads,false,true,1);
}
}
