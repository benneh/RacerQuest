// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include "racer_data.hpp"
#include <array>
#include <cstdint>
namespace rq {
struct PodSteeringState {
    // Retail smoothing slots 46,47,32,18,35,21, followed by rotor angle.
    std::array<float, 6> angles{};
    float rotor = 0;
};
struct PodSteeringInput {
    unsigned pilot = 0;
    uint32_t flags0 = 0, flags1 = 0;
    float turnRate = 0, speed = 0;
    int lodDistance = 0;
    uint64_t present = (uint64_t(1) << 60) - 1;
    bool detailed = true;
    // Shown air brakes for the left and right engines, 0 closed to 1 open, when
    // the player moves each side separately. Negative follows the pod's turn.
    std::array<float, 2> airBrakes{-1, -1};
};
struct PodSteeringPose {
    std::array<Mat4, 60> transforms;
    uint64_t written = 0;
    bool showPilot = false;
};
// Original 0x472a50 including smoothing 0x470510/0x46d730 and all pilot layouts.
// Returned transforms replace local scene nodes; they are not added to them.
PodSteeringPose updateOriginalPodSteering(PodSteeringState &state, const PodSteeringInput &input, double dt);
// Accumulate scene-node replacements, retaining prior transforms on skipped updates.
void mergePodSteeringPose(PodSteeringPose &current, const PodSteeringPose &update);
void evaluatePodSteeringNodes(const std::vector<ModelTransformNode> &nodes, const PodSteeringPose &pose,
                              std::vector<Mat4> &transforms);
Mat4 podSteeringMeshTransform(int node, const Mat4 &inverseBind, const std::vector<Mat4> &transforms);
} // namespace rq
