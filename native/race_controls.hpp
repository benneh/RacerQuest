// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "vehicle.hpp"
#include <array>
#include <cmath>

namespace rq {
// Slide is held for most of a race, so a relaxing finger must not drop it.
class HeldSlide {
    bool held = false;
  public:
    bool update(float value) { return held = value > (held ? .3f : .5f); }
};

// Hand 0 steers and hand 1 works the throttle; left-handed mode swaps them earlier.
struct RaceHandInput {
    std::array<float, 2> trigger{}, grip{};
    float stickX = 0, stickY = 0; // Hand 1's thumbstick.
    bool rollLeft = false, rollRight = false;
};

// Everything except throttle, brake and steering, which belong to the steering mode.
// Slide only loosens the pod's grip, as in the original, so steering carries on.
inline void applyRaceHands(DrivingInput &controls, const RaceHandInput &hands, bool hotas, HeldSlide &slide) {
    // HOTAS sets its resting place with the grips, which frees the triggers.
    const auto &hold = hotas ? hands.trigger : hands.grip;
    controls.slide = slide.update(hold[0]);
    // The thumbstick is a shortcut that slides and steers together.
    if (std::abs(hands.stickX) >= .15f) {
        controls.slide = true;
        controls.steering = hands.stickX;
        controls.stickSteering = true;
    }
    controls.manualTilt = float(hands.rollRight) - float(hands.rollLeft);
    controls.pitch = hold[1] > .5f ? 1 : std::abs(hands.stickY) < .15f ? 0 : hands.stickY;
}
} // namespace rq