// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
namespace rq {
struct EngineAnimationState {
    std::array<float, 4> phase{};
    float amplitude = .4f, tilt = 0;
    float engineSpin = 0, cockpitSpin = 0, spinRate = 0;
};
struct EngineAnimationInput {
    uint32_t flags0 = 0, flags1 = 0;
    float speed = 0, pitch = 0, bank = 0;
    Vec3 wallVelocity, podVelocity, bodyPosition;
    float cockpitOffsetY = 0;
    bool detailed = true, sharedBody = false;
    // Right, left, cockpit, secondary-right, secondary-left, as in PodModel.
    std::array<bool, 5> present{{true, true, true, false, false}};
};
// Retail local-axis rotation (0x431390); keeps the affine translation.
Mat4 originalPodPartRotation(const Mat4 &part, float degrees, Vec3 axis);
// 0x46e2c0, including TiltEngines and AnimateSpinoutEngines. Scene-node writes
// are represented by the resulting matrices; no rendering or physics mutation.
void updateOriginalEngineWobble(EngineAnimationState &state, std::array<Mat4, 5> &parts,
                                const EngineAnimationInput &input, double dt,
                                float referenceRate = 0);
struct PodPoseState {
    std::array<Mat4, 18> history{};
    unsigned historyIndex = 0;
    // The cockpit trails the body by five drawn frames in the original. With a
    // reference rate it trails by that much time instead, at any display rate.
    float referenceRate = 0;
    struct TimedBody {
        Mat4 body;
        double time = 0;
    };
    std::array<TimedBody, 64> trail{};
    unsigned trailCount = 0, trailIndex = 0;
    Vec3 springPosition, springVelocity;
    float gravityProjection = 0, cockpitBob = 0;
    EngineAnimationState wobble;
};
struct PodPoseInput {
    EngineAnimationInput motion;
    Mat4 body;
    Vec3 gravity{0, 0, -1};
    Vec3 cockpitOffset, rightEngineOffset, secondaryOffset;
    Vec3 cockpitAdjustment, rightEngineAdjustment, leftEngineAdjustment;
    float groundHeight = 0;
    int lodDistance = 0;
};
// Detailed-pod mathematical path of 0x470ae0, followed by 0x46e2c0.
// Inputs/outputs are original game/world coordinates. Does not alter a VR view.
// Caller seeds history/spring on spawn. Missing detailed models preserve state;
// far-LOD scene selection and the caller's Neva engine copies are separate.
void updateOriginalPodPose(PodPoseState &state, std::array<Mat4, 5> &parts, const PodPoseInput &input,
                           double dt);
// Animation fields reset by 0x473f40. History, spring, phases and engine tilt
// deliberately survive recovery; controller/seat calibration is unrelated.
void resetOriginalPodPoseAfterRecovery(PodPoseState &state);
} // namespace rq
