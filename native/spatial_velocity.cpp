// SPDX-License-Identifier: AGPL-3.0-or-later
#include "spatial_velocity.hpp"
namespace rq {
Vec3 originalSpatialSourceVelocity(Vec3 &velocity) {
    velocity.x=std::clamp(velocity.x,-340.f,340.f);
    velocity.y=std::clamp(velocity.y,-10.f,10.f);
    velocity.z=std::clamp(velocity.z,-340.f,340.f);
    return {velocity.x,velocity.z,-velocity.y};
}
std::optional<Vec3> originalSpatialListenerVelocity(Vec3 velocity,bool listenerAvailable) {
    if(!listenerAvailable)return std::nullopt;
    return Vec3{velocity.x,velocity.z,-velocity.y};
}
namespace {
Vec3 positionVelocity(Vec3 current,Vec3 previous,double dt,bool followed) {
    // The followed-pointer branch stores X/Y deltas to float before scaling;
    // Z and the inline/listener branches retain the extended subtraction.
    auto delta=[&](float a,float b,bool round){const double d=double(a)-double(b);return round?double(float(d)):d;};
    const double scale=1.0/dt;
    return {float(delta(current.x,previous.x,followed)*scale),
            float(delta(current.y,previous.y,followed)*scale),
            float(delta(current.z,previous.z,false)*scale)};
}
bool validInterval(double dt){return std::isfinite(dt)&&dt>0;}
}
std::optional<Vec3> originalSpatialSourceMotion(Vec3 current,Vec3 previous,double dt,
        bool motionRequested,bool dopplerEnabled,bool newVoice,bool followedPosition) {
    if(!motionRequested)return std::nullopt;
    Vec3 velocity{};
    if(dopplerEnabled&&!newVoice){if(!validInterval(dt))return std::nullopt;velocity=positionVelocity(current,previous,dt,followedPosition);}
    return originalSpatialSourceVelocity(velocity);
}
std::optional<Vec3> originalSpatialListenerMotion(Vec3 current,Vec3 previous,double dt,
        bool listenerAvailable,bool dopplerEnabled) {
    if(!listenerAvailable)return std::nullopt;
    Vec3 velocity{};
    if(dopplerEnabled){if(!validInterval(dt))return std::nullopt;velocity=positionVelocity(current,previous,dt,false);}
    return originalSpatialListenerVelocity(velocity,true);
}
}
