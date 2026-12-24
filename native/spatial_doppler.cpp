// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_doppler.hpp"
namespace rq {
namespace {
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool interval(double dt){return std::isfinite(dt)&&dt>0&&dt<=.25;}
}
float nativeDopplerRatio(Vec3 source,Vec3 listener,Vec3 sv,Vec3 lv) {
    if(!finite(source)||!finite(listener)||!finite(sv)||!finite(lv))return 1;
    const auto delta=listener-source;const float distance=length(delta);if(!std::isfinite(distance)||distance<.001f)return 1;
    const Vec3 direction{delta.x/distance,delta.z/distance,-delta.y/distance};
    // Bounded radial speed and final ratio avoid sonic singularities/pitch bursts.
    const float sourceSpeed=std::clamp(dot(direction,sv),-.95f*audioSoundSpeed,.95f*audioSoundSpeed);
    const float listenerSpeed=std::clamp(dot(direction,lv),-.95f*audioSoundSpeed,.95f*audioSoundSpeed);
    return std::clamp((audioSoundSpeed-listenerSpeed)/(audioSoundSpeed-sourceSpeed),.5f,2.f);
}
void applyRivalDoppler(OriginalSoundRequest &request,float ratio) {
    if((request.sound!=166&&request.sound!=167)||!request.loop||!std::isfinite(ratio)||ratio<=0)return;
    request.pitch*=std::clamp(ratio,.5f,2.f);
}
bool RivalDopplerScene::History::advance(Vec3 current,double dt,uint64_t identity,bool discontinuity) {
    const bool reuse=valid&&generation==identity&&!discontinuity&&finite(current)&&interval(dt)&&
        length(current-position)<=float(dt*audioSoundSpeed*4);
    valid=finite(current)&&interval(dt);generation=identity;position=current;return reuse&&valid;
}
bool RivalDopplerScene::begin(Vec3 position,double dt,uint64_t generation,bool discontinuity) {
    if(!finite(position)||!interval(dt)){reset();return false;}
    const auto previous=listener.position;listenerReady=listener.advance(position,dt,generation,discontinuity);
    if(!listenerReady)sources={};
    listenerPosition=position;listenerVelocity=originalSpatialListenerMotion(position,listenerReady?previous:position,dt,true,true).value_or(Vec3{});
    return true;
}
float RivalDopplerScene::source(unsigned slot,Vec3 position,double dt,uint64_t generation,bool audible,bool discontinuity) {
    if(slot>=sources.size())return 1;
    auto &history=sources[slot];
    if(!audible||!finite(position)||!interval(dt)){history={};return 1;}
    const auto previous=history.position;const bool ready=history.advance(position,dt,generation,discontinuity);
    if(!ready||!listenerReady)return 1;
    const auto velocity=originalSpatialSourceMotion(position,previous,dt,true,true).value_or(Vec3{});
    return nativeDopplerRatio(position,listenerPosition,velocity,listenerVelocity);
}
}
