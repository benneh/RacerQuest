// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "hover_pads.hpp"
namespace rq {
struct GroundContactState {
    Vec3 normal{0, 0, 1};
    float groundZ = -10000;
    uint32_t terrain = 0, splineTerrain = 0; // Caller-owned mesh identifiers.
};
// All callbacks are required. They may update the shared motion/contact state,
// matching the original child routines' side effects before the next decision.
struct GroundContactHooks {
    std::function<float(Vec3, Vec3 &)> raycast;
    std::function<void(bool, Vec3, float, Vec3)> slope;
    std::function<void(Vec3 &, float)> gravity;
    std::function<float()> splineHeight;
    std::function<void(Vec3 &, Vec3)> blockMove, scrapeMove;
    std::function<void(Vec3, Vec3)> wallCollision;
    std::function<float(Vec3, float, Vec3)> hoverPads;
};
// VA 0x479e10. Preserves cached-plane, local/AI, special-state and distance gates.
// The returned normal is separate: the far path does not update stored normal.
Vec3 updateOriginalGroundContact(MotionState &motion, GroundContactState &contact, HoverPads &pads,
                                 Vec3 &position, Vec3 previous, const GroundContactHooks &hooks);
// VA 0x47a200. Wall mode uses scrape/block/spline callbacks only. Its returned
// distance does not overwrite the stored ordinary-ground clearance.
float updateOriginalWallContact(MotionState &motion, Vec3 &position, Vec3 previous, Vec3 &normal,
                                const GroundContactHooks &hooks);
} // namespace rq
