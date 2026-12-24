// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include "racer_data.hpp"
#include "sound_events.hpp"
#include <array>
#include <cstdint>
#include <string>
namespace rq {
// Original shared event clock (0x451020). Commands: -1 disables, -2 advances,
// other values advance the event cursor without rewinding it. Ending/skipping
// the original camera sweep sends 1000 (0x4525d0), suppressing the ignition cue.
struct BinderIgnitionClock {
    float eventTime = -1, ignitionTime = 0;
};
OriginalSoundRequest updateOriginalBinderIgnition(BinderIgnitionClock &clock, float command, double dt,
                                                  uint32_t localFlags, int pilot, bool hasLocalPod = true);
Vec3 readEnergyBinderAttachment(const std::string &executable, unsigned pilot);
struct EnergyBinderPose {
    Mat4 beam, scale;
    bool visible = false;
};
// Original 0x472750, excluding writes to scene-node flags/transforms. The shared
// ignition clock is set to 1000 by race state 2. Missing parts preserve all state.
void updateOriginalEnergyBinder(EnergyBinderPose &pose, float &ignitionClock, int16_t ordinal, uint32_t flags,
                                Vec3 pointA, Vec3 pointB, bool hasParts = true);
// Part order matches readPodAssemblyOffsets. Ben's two beams cross-connect the
// primary and secondary pairs; other pods use right -> left for beam 0.
std::array<std::array<Vec3, 2>, 2> energyBinderEndpoints(Vec3 anchor, const std::array<Mat4, 5> &parts,
                                                         bool secondaryEngines);
// Game-space transforms for the three shared quads. Use the same cyclopean
// camera position for both eyes; projection retains each eye's proper pose.
std::array<Mat4, 3> energyBinderMeshTransforms(const EnergyBinderAsset &asset, const EnergyBinderPose &pose,
                                               Vec3 cameraPosition);
} // namespace rq
