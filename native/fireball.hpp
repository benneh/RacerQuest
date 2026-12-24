// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "pod_steering.hpp"
namespace rq {
struct FireballState {
    Mat4 transform;
    int engine = -1;
    bool visible = false;
};
// Original 0x46e950 transform/RNG and 0x46ebf0 ownership/lifetime dispatch.
// Animation availability is determined by the shared effect's clocks.
bool spawnOriginalFireball(FireballState &state, OriginalRandom &random, bool available, bool done,
                           int engine, const std::array<Vec3, 3> &anchors, Vec3 position, float scale);
void updateOriginalFireball(FireballState &state, bool available, bool done,
                            const std::array<Vec3, 3> &anchors);
using AxisAngle = std::array<float, 4>;
// Original 0x425ba0; degrees, shortest quaternion path and retail near-zero guard.
AxisAngle originalAnimationAxisAngle(const std::vector<float> &times, const std::vector<AxisAngle> &values,
                                     float time, int key);
AxisAngle originalBlendAxisAngle(AxisAngle from,AxisAngle to,float factor);
bool originalFireballAnimationDone(const FireballAsset &asset);
void restartOriginalFireballAnimation(FireballAsset &asset);
PodSteeringPose updateOriginalFireballAnimation(FireballAsset &asset, double dt);
// One shared original effect, owned by a stable race slot rather than a vehicle
// address. A new burst replaces the previous owner only when its clocks allow it.
class SharedFireball {
    bool loaded = false;
    int ownerSlot = -1;
    unsigned materialCursor = 0;
    std::array<ModelAnimationClock, 8> initialClocks;

  public:
    FireballAsset asset;
    FireballState state;
    PodSteeringPose pose;
    std::array<int, 5> materialSelection{{-1, -1, -1, -1, -1}};
    void load(FireballAsset source);
    bool spawn(int owner, int engine, const std::array<Vec3, 3> &anchors, Vec3 position, float scale,
               OriginalRandom &random, const std::vector<unsigned> &palette = {});
    FireballAsset::Material materialForMesh(size_t mesh) const;
    void reset();
    void advance(double dt);
    void follow(int owner, const std::array<Vec3, 3> &anchors);
    int owner() const {
        return ownerSlot;
    }
};
} // namespace rq
