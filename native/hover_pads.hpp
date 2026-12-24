// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Original four projected pad transforms (center, two engines, cockpit).
// A hidden pad retains its previous matrix except translation Z = -100000.
struct HoverPads {
    std::array<Mat4, 4> transforms;
};
// VA 0x476740. Uses the existing contact plane; it does not cast extra rays.
// Returns engine-relative clearance for subsequent tilt/speed calculations.
float updateOriginalHoverPads(HoverPads &pads, const PodVisualOffsets &offsets, Vec3 right, Vec3 forward,
                              Vec3 up, Vec3 position, Vec3 groundNormal, float groundDistance,
                              int lodDistance);
} // namespace rq
