// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <optional>
namespace rq {
// Original 0x484e40: clamp in game axes, mutate the caller's velocity, then
// send {x,z,-y} to the 3D backend. The asymmetric Y limit is intentional.
Vec3 originalSpatialSourceVelocity(Vec3 &velocity);
// Original 0x484f10: listener velocity is not clamped; no backend call if absent.
std::optional<Vec3> originalSpatialListenerVelocity(Vec3 velocity,bool listenerAvailable);
// Original 0x449ef0 branches: positions reach these calculations in unchanged
// game units. New voices submit zero; motion-disabled voices submit nothing.
// Invalid frame intervals are rejected by the native boundary (VR adaptation).
std::optional<Vec3> originalSpatialSourceMotion(Vec3 current,Vec3 previous,double dt,
    bool motionRequested,bool dopplerEnabled,bool newVoice=false,bool followedPosition=false);
std::optional<Vec3> originalSpatialListenerMotion(Vec3 current,Vec3 previous,double dt,
    bool listenerAvailable,bool dopplerEnabled);
}
