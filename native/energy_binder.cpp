// SPDX-License-Identifier: AGPL-3.0-or-later
#include "energy_binder.hpp"
namespace rq {
OriginalSoundRequest updateOriginalBinderIgnition(BinderIgnitionClock &clock, float command, double dt,
                                                  uint32_t localFlags, int pilot, bool hasLocalPod) {
    const float previous = clock.eventTime;
    if (command == -1)
        clock.eventTime = -1;
    if (command == -2) {
        if (clock.eventTime != -1)
            clock.eventTime = float(double(clock.eventTime) + dt);
    } else if (clock.eventTime < command)
        clock.eventTime = command;
    OriginalSoundRequest cue{-1};
    if (clock.eventTime != -1) {
        if (clock.eventTime >= 6 && previous < 6 && command < 100 && hasLocalPod && pilot != 14)
            cue = {116, 6, .25f, .5f, false};
        if (clock.eventTime < 6)
            clock.ignitionTime = 0;
        else if (hasLocalPod && (localFlags & 0x20))
            clock.ignitionTime = float(double(clock.ignitionTime) + dt);
    }
    return cue;
}
void updateOriginalEnergyBinder(EnergyBinderPose &pose, float &ignitionClock, int16_t ordinal, uint32_t flags,
                                Vec3 pointA, Vec3 pointB, bool hasParts) {
    if (!hasParts)
        return;
    if ((flags & 15) == 2)
        ignitionClock = 1000;
    double progress = double(ignitionClock) - double(ordinal) * double(.1f);
    if (progress > 0)
        progress *= progress;
    auto hide = [&] {
        pose.visible = false;
        pose.beam = Mat4::translation({0, 0, -100000});
        pose.scale = Mat4{};
    };
    if (progress < .01) {
        hide();
        return;
    }
    const float span = std::min(float(progress * 8), 1.f);
    const float thickness = std::min(float(progress * double(.1f)), 1.f);
    const Vec3 delta = pointA - pointB;
    const float distance = length(delta);
    // Retail divides by zero for coincident endpoints. Hide this degenerate
    // presentation instead of feeding NaNs to the VR renderer.
    if (!std::isfinite(distance) || distance <= 0) {
        hide();
        return;
    }
    const Vec3 axis = delta * (1.f / distance);
    Vec3 across{axis.y, -axis.x, 0};
    const float acrossLength = length(across);
    if (acrossLength >= .0001f)
        across = {across.x / acrossLength, across.y / acrossLength, 0};
    const Vec3 columns[] = {cross(axis, across), across, axis};
    pose.beam = Mat4::translation(pointA * .5f + pointB * .5f);
    for (unsigned c = 0; c < 3; ++c) {
        pose.beam.m[c * 4] = columns[c].x;
        pose.beam.m[c * 4 + 1] = columns[c].y;
        pose.beam.m[c * 4 + 2] = columns[c].z;
    }
    pose.scale = Mat4{};
    pose.scale.m[0] = thickness * .2f;
    pose.scale.m[5] = thickness;
    pose.scale.m[10] = float(double(span) * distance * double(.05f));
    pose.visible = true;
}
std::array<std::array<Vec3, 2>, 2> energyBinderEndpoints(Vec3 anchor, const std::array<Mat4, 5> &parts,
                                                         bool secondaryEngines) {
    const Vec3 mirrored{-anchor.x, anchor.y, anchor.z};
    std::array<std::array<Vec3, 2>, 2> result{};
    result[0] = {parts[secondaryEngines ? 3 : 0].point(mirrored), parts[1].point(anchor)};
    if (secondaryEngines)
        result[1] = {parts[0].point(mirrored), parts[4].point(anchor)};
    return result;
}
std::array<Mat4, 3> energyBinderMeshTransforms(const EnergyBinderAsset &asset, const EnergyBinderPose &pose,
                                               Vec3 cameraPosition) {
    if (asset.geometry.meshes.size() != 3)
        throw std::runtime_error("Expected three binder quads");
    // SpawnRacer attaches the shared computed root under Podd header 7/9,
    // after the beam and scale placeholders, not before the scale.
    const auto billboard =
        originalComputedNodeTransform(pose.beam * pose.scale, cameraPosition, {0, 0, 1}, asset.localUp,
                                      asset.orientation, asset.followCamera);
    std::array<Mat4, 3> transforms{billboard, billboard, billboard};
    for (const auto &animation : asset.animations)
        if (!animation.scales.empty()) {
            Mat4 scale;
            scale.m[0] = animation.sampledScale.x;
            scale.m[5] = animation.sampledScale.y;
            scale.m[10] = animation.sampledScale.z;
            for (auto target : animation.meshes)
                transforms.at(target) = billboard * scale;
        }
    return transforms;
}
} // namespace rq
