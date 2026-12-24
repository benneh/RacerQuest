// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "pod_steering.hpp"
namespace rq {
struct PodExhaustState {
    std::array<float, 2> power{};
};
struct PodExhaustInput {
    unsigned pilot = 0;
    uint32_t flags0 = 0, flags1 = 0;
    std::array<uint32_t, 6> engineStatus{};
    float throttle = 0;
    std::array<float, 2> displayPower{{-1, -1}};
    uint8_t present = 15, materials = 15;
    bool detailed = true, livePod = true, debugFullPower = false;
    double time = 0;
};
struct PodExhaustPose {
    // Original headers 28,42 (glow) and 29,43 (jet).
    std::array<Mat4, 4> transforms;
    std::array<int, 4> alpha{{255, 255, 255, 255}};
    uint8_t written = 0, materialWritten = 0;
};
// 0x46f2c0, including exact random-call order. The app supplies a separate
// visual RNG so render-rate effects cannot perturb accepted racing physics.
PodExhaustPose updateOriginalPodExhaust(PodExhaustState &state, const PodExhaustInput &input,
                                        OriginalRandom &random);
// 0x44fc00: integer texture offset, single wrap, truncation toward zero.
int16_t advanceOriginalTextureOffset(int16_t offset, int16_t resolution, float amount);
void mergePodExhaustTransforms(PodSteeringPose &scene, const PodExhaustPose &pose);
void updatePodExhaustMaterial(PodEffectMaterial &material, const PodExhaustPose &pose);
void resetPodExhaustMaterial(PodEffectMaterial &material);
} // namespace rq
