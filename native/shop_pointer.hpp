// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"

namespace rq {
// Intersect both faces of the displayed part. Keep the transformed direction
// unnormalized so the ray parameter remains in tracking-space metres.
inline bool shopPartHit(const Track &part,const Mat4 &placement,const Mat4 &aim,Vec3 &hit) {
    const auto ray=inverseAffine(placement)*aim;
    const auto start=ray.point({}),dir=ray.point({0,0,-1})-start;
    float nearest=5.f;
    for(const auto &mesh:part.meshes) {
        const auto &indices=mesh.indices;
        for(size_t i=0;i+2<indices.size();i+=3) {
            const auto a=mesh.vertices[indices[i]].p;
            const auto ab=mesh.vertices[indices[i+1]].p-a,ac=mesh.vertices[indices[i+2]].p-a;
            const auto p=cross(dir,ac);
            const float det=dot(ab,p);
            if(std::abs(det)<1e-8f)continue;
            const auto delta=start-a;
            const float u=dot(delta,p)/det;
            if(u<0||u>1)continue;
            const auto q=cross(delta,ab);
            const float v=dot(dir,q)/det;
            if(v<0||u+v>1)continue;
            const float t=dot(ac,q)/det;
            if(t>.02f&&t<nearest)nearest=t;
        }
    }
    if(nearest>=5.f)return false;
    hit=aim.point({0,0,-nearest});
    return true;
}
}
