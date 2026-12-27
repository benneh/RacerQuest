// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cmath>
namespace rq {
// Reads two hands as if they held the rim of a large bus steering wheel.
// Only the hands' positions matter; wrist angles are ignored completely.
// Positions are in the seat frame: +X right, +Y up, -Z forward.
class WheelGrip {
    float previous = 0;
    bool seen = false, swapped = false;

  public:
    // Lean of the imaginary wheel, up from lying flat. Between a bus wheel and
    // a car wheel, so moving a hand forward or up both turn the same way.
    static constexpr float leanDegrees = 40;
    // Hands closer than this have no dependable direction between them.
    static constexpr float minimumSpan = .06f;

    void reset() {
        previous = 0;
        seen = swapped = false;
    }
    bool ready() const {
        return seen;
    }
    // Degrees turned, positive clockwise (right). Level hands are always
    // straight ahead: nothing is calibrated, so resuming with a hand still
    // pointing at the menu cannot leave the steering pulling to one side.
    // Hand spacing cancels out, so small arms get the same response.
    float update(Vec3 left, Vec3 right) {
        constexpr float degrees = 180.f / 3.14159265358979323846f;
        const float lean = leanDegrees / degrees;
        const Vec3 span = right - left;
        const float across = span.x;
        const float toDriver = span.z * std::cos(lean) - span.y * std::sin(lean);
        if (std::hypot(across, toDriver) < minimumSpan)
            return previous;
        float angle = std::atan2(toDriver, across) * degrees;
        if (!seen) {
            // Controllers picked up in the wrong hands still steer correctly.
            swapped = std::abs(angle) > 120;
            seen = true;
        }
        if (swapped)
            angle = std::remainder(angle + 180.f, 360.f);
        // Turning past half a circle keeps the same lock rather than flipping
        // to the opposite one. No extra turns are stored to unwind later.
        if (std::abs(previous) > 90 && std::abs(angle) > 60 && angle * previous < 0)
            angle = std::copysign(180.f, previous);
        return previous = angle;
    }
};
} // namespace rq
