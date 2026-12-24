// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "pod_animation.hpp"
#include "racer_data.hpp"
namespace rq {
// Player presentation owns animation state, never controller or head poses.
struct PlayerPodMotion {
    PodPoseInput layout;
    PodPoseState state;
    std::array<Mat4, 5> originalParts, parts;
    std::array<Vec3, 5> restOffsets;
    std::array<float, 4> initialPhases{};
    bool initialized = false;
    void reset(const PodPoseInput &sample);
    void update(const PodPoseInput &sample, double dt);
    void present(const Mat4 &body, bool stableCockpit);
    void recover() {
        resetOriginalPodPoseAfterRecovery(state);
    }
};
PlayerPodMotion preparePlayerPodMotion(const std::string &executable, unsigned pilot, const PodModel &pod);
struct PlayerPodView {
    Vec3 position;
    float yaw = 0;
};
// Base seated pose only. Live head rotation/translation and stereo separation
// are applied by OpenXR afterwards; the horizon has no artificial pitch/roll.
PlayerPodView playerPodView(const PlayerPodMotion &motion, const Mat4 &renderBody, Vec3 eye, float lift,
                            bool stableCockpit);
// Full six-axis cockpit base for the optional immersive camera. OpenXR head
// tracking is composed after this pose, so looking and leaning remain live.
Mat4 immersivePodView(const PlayerPodMotion &motion, Vec3 eye, float lift);
} // namespace rq
