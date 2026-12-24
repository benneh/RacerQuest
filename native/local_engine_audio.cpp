// SPDX-License-Identifier: AGPL-3.0-or-later
#include "local_engine_audio.hpp"
namespace rq {
LocalEngineEmitter prepareLocalEngineEmitter(const PodModel &pod) {
    LocalEngineEmitter out;
    const Track *engines[]={&pod.rightEngine,&pod.leftEngine,&pod.rightSecondaryEngine,&pod.leftSecondaryEngine};
    const unsigned slots[]={0,1,3,4};
    for(unsigned side=0;side<4;++side) {
        if(!pod.partNodes[slots[side]])continue;
        Vec3 lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
        unsigned vertices=0;
        for(const auto &mesh:engines[side]->meshes) {
            if(mesh.translucent||!mesh.visibleFaces||mesh.indices.empty()||
               mesh.effect.plume||mesh.effect.smoke||mesh.effect.debris)continue;
            for(const auto index:mesh.indices) {
                if(index>=mesh.vertices.size())return {};
                const auto p=vrToGame(mesh.vertices[index].p);
                if(!std::isfinite(length(p)))return {};
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                ++vertices;
            }
        }
        if(!vertices)return {}; // Missing geometry keeps the original stereo path.
        out.centres[side]=(lo+hi)*.5f;out.present[side]=true;++out.count;
    }
    return out;
}
bool LocalEngineEmitter::position(const std::array<Mat4,5> &parts,Vec3 &out) const {
    if(!count)return false;
    const unsigned slots[]={0,1,3,4};Vec3 sum{};unsigned found=0;
    for(unsigned side=0;side<4;++side)if(present[side]) {
        const auto p=parts[slots[side]].point(centres[side]);
        if(!std::isfinite(length(p)))return false;
        sum=sum+p;++found;
    }
    if(found!=count)return false;
    out=sum*(1.f/count);return std::isfinite(length(out));
}
void applyLocalEngineHeadphones(SoundEvents &events,Vec3 source,const AudioListener &listener,bool enabled) {
    if(!enabled)return; // Preserve the original stereo layers and their pan/gain.
    for(unsigned i=0;i<std::min<unsigned>(events.count,events.sounds.size());++i) {
        auto &request=events.sounds[i];
        if(!request.loop||request.sound<170||request.sound>181)continue;
        applyPositionedHeadphones(request,source,listener,true);
        // Driver-local layers keep retail gain/pitch and do not acquire
        // distance attenuation or Doppler from presentation wobble.
        request.sourceVolume=-1;
    }
}
} // namespace rq
