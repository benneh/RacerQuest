// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_pod_motion.hpp"
#include "physics.hpp"
#include "pod_view.hpp"
namespace rq {
namespace {
PodPoseInput withLayout(PodPoseInput input, const PodPoseInput &layout) {
    input.cockpitOffset = layout.cockpitOffset;
    input.rightEngineOffset = layout.rightEngineOffset;
    input.secondaryOffset = layout.secondaryOffset;
    input.motion.present = layout.motion.present;
    input.motion.sharedBody = layout.motion.sharedBody;
    input.motion.detailed = true;
    return input;
}
} // namespace
void PlayerPodMotion::reset(const PodPoseInput &sample) {
    state = {};
    state.referenceRate = originalFrameRate;
    state.history.fill(sample.body);
    state.wobble.phase = initialPhases;
    state.wobble.amplitude = state.cockpitBob = 1;
    for (unsigned i = 0; i < 5; ++i)
        originalParts[i] = sample.body * Mat4::translation(restOffsets[i]);
    // A deliberate VR warm start: prototype driving can begin without a grid
    // countdown. Seed the spring target before showing the cockpit/engines.
    auto input = withLayout(sample, layout);
    state.gravityProjection =
        float(double(input.body.m[4]) * input.gravity.x + double(input.body.m[6]) * input.gravity.z +
              double(input.body.m[5]) * input.gravity.y);
    input.motion.flags0 &= ~2u;
    updateOriginalPodPose(state, originalParts, input, 0);
    if (layout.motion.sharedBody)
        originalParts[0] = originalParts[1] = originalParts[2];
    initialized = true;
    present(sample.body, true);
}
void PlayerPodMotion::update(const PodPoseInput &sample, double dt) {
    if (!initialized)
        reset(sample);
    updateOriginalPodPose(state, originalParts, withLayout(sample, layout), dt);
    // Original F3 copies Neva's shared cockpit pose after engine animation.
    if (layout.motion.sharedBody)
        originalParts[0] = originalParts[1] = originalParts[2];
}
void PlayerPodMotion::present(const Mat4 &body, bool stableCockpit) {
    parts = originalParts;
    if (stableCockpit) {
        const auto cockpit = body * Mat4::translation(restOffsets[2]);
        const auto correction = cockpit * inverseRigid(originalParts[2]);
        for (auto &part : parts)
            part = correction * part;
        // Exact anchor prevents cumulative float error in the seated reference.
        parts[2] = cockpit;
        if (layout.motion.sharedBody)
            parts[0] = parts[1] = cockpit;
    }
}
PlayerPodMotion preparePlayerPodMotion(const std::string &executable, unsigned pilot, const PodModel &pod) {
    PlayerPodMotion result;
    const auto offsets = readPodVisualOffsets(executable, pilot);
    result.restOffsets = readPodAssemblyOffsets(executable, pilot);
    result.layout.cockpitOffset = offsets.cockpit;
    result.layout.rightEngineOffset = offsets.rightEngine;
    result.layout.secondaryOffset = result.restOffsets[3] - result.restOffsets[0];
    result.layout.motion.sharedBody = pilot == 14;
    result.layout.motion.present = pod.partNodes;
    // Same phase distribution as retail Init, with a separate deterministic
    // presentation seed so loading a cockpit does not consume gameplay RNG.
    OriginalRandom random{0x2750250u + pilot};
    for (auto &phase : result.initialPhases)
        phase = float(double(random.next()) * 4.656612873077393e-10f * 60.f);
    return result;
}
PlayerPodView playerPodView(const PlayerPodMotion &motion, const Mat4 &renderBody, Vec3 eye, float lift,
                            bool stableCockpit) {
    if (stableCockpit)
        return {seatedViewPosition(renderBody, {motion.layout.cockpitOffset, {}}, eye, lift),
                std::atan2(renderBody.m[8], renderBody.m[10])};
    const auto &cockpit = motion.parts[2];
    const auto localEye = eye + (motion.layout.cockpitOffset - motion.restOffsets[2]) + Vec3{0, 0, lift};
    return {gameToVR(cockpit.point(localEye)), std::atan2(-cockpit.m[4], cockpit.m[5])};
}
Mat4 immersivePodView(const PlayerPodMotion &motion, Vec3 eye, float lift) {
    const auto localEye = eye + (motion.layout.cockpitOffset - motion.restOffsets[2]) + Vec3{0, 0, lift};
    return gameTransformToVR(motion.parts[2] * Mat4::translation(localEye));
}
} // namespace rq
