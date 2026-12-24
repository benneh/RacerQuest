// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
#include <vector>
namespace rq {
struct Vec2 {
    float x = 0, y = 0;
};
// Original 0x47aee0. Returns -1 for negligible relative movement and leaves
// the two output positions untouched; the movement outputs are always written.
float originalClosestApproach2D(Vec2 a0, Vec2 a1, Vec2 b0, Vec2 b1, Vec2 &a, Vec2 &b, Vec2 &deltaA,
                                Vec2 &deltaB);
struct PodCollisionState {
    Vec3 previous, proposed, position, collisionVelocity, bumpDirection;
    float mass = 45, speed = 0, bumpSpeed = 0;
    uint32_t flags0 = 0, flags1 = 0;
    bool disabled = false;
};
struct PodCollisionEvent {
    unsigned slot;
    float maximumSpeed, force;
};
// Original 0x47b0c0 contact geometry and impulse. Events retain original order
// for the caller's VhLt damage and death-speed dispatch. No visual/audio effects.
std::vector<PodCollisionEvent> resolveOriginalPodCollision(std::vector<PodCollisionState> &pods,
                                                           unsigned self, double dt);
} // namespace rq
