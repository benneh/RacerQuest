// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>

namespace rq {
// The original's FORCE FEEDBACK SETTINGS, with its own defaults (0x4b4ae8),
// except that engine rumble starts off: it never stops, and wears down controller batteries.
struct ForceFeedbackSettings {
    bool enabled = true;
    int strength = 3;                                                  // LOW, MED, HIGH: 1 to 3
    int autoCenter = 3, collisions = 2, damage = 2, terrain = 2, podActions = 2; // 0 is OFF
    bool gForces = true, engineRumble = false;
};

// Effect numbers of the original, which are also their priority inside a slot.
enum class ForceEffect : int {
    GForce = 0, EnginePull = 1, SlideSlip = 2, TurboStart = 6, StartBoost = 7, EndBoost = 8, SwampMuck = 9,
    RollLeft = 10, Repair = 11, IceSlide = 12, AirSlide = 13, AutoCenter = 17, HardLanding = 19,
    Collision = 20, EngineBlowOut = 21, Crashing = 22, EngineRumble = 23, EngineFire = 26, Exploding = 27
};

// What happened to the player's pod since the last step.
struct ForceFeedbackEvents {
    std::array<uint32_t, 8> hits{}; // Hit codes, such as RtSd.
    unsigned hitCount = 0;
    bool exploded = false;  // The pod began to blow up.
    bool destroyed = false; // It was put back on the course for the death camera.
    bool blowOut = false;   // An engine part caught fire.
};

struct ForceFeedbackPod {
    uint32_t flags0 = 0, flags1 = 0, surfaceReaction = 0;
    float speed = 0, maximumSpeed = 1, surfaceSpeedFactor = 1;
    float manualTilt = 0;    // Negative rolls left.
    float enginePull = 0;    // Damaged engines pulling on the stick; positive pulls right.
    bool slide = false;      // The player holds slide.
    bool repairing = false;
    std::array<float, 6> damage{}; // Parts 0 to 2 are the left engine.
    std::array<uint32_t, 6> status{};
};

// 0 is the left hand. A frequency of 0 leaves the choice to the controller.
struct ForceFeel {
    float amplitude = 0, frequency = 0;
};

class ForceFeedback {
  public:
    struct Slot {
        int effect = -1;
        bool playing = false;
        int gain = 100;      // Percent.
        int direction = -1;  // Degrees the force comes from, clockwise from ahead; -1 is the effect's own.
        int parameter = 0;   // Spring stiffness, or rumble period in microseconds.
        int64_t started = 0; // Microseconds.
    };
    ForceFeedbackSettings settings;

    bool play(ForceEffect effect, int magnitude = -1, int direction = -1);
    bool stop(ForceEffect effect);
    void stopAll(bool autoCenter = false);
    void begin(); // A race or a life starts.
    void advance(double dt);
    // One simulation step, in the original's order.
    void step(const ForceFeedbackPod &pod, const ForceFeedbackEvents &events, double dt);
    void update(const ForceFeedbackPod &pod); // 0x40b150

    // Vibration for both hands. steering is -1 to 1, steeringRate its change per second.
    std::array<ForceFeel, 2> feel(float steering, float steeringRate) const;
    const std::array<Slot, 6> &state() const { return slots; }

  private:
    std::array<Slot, 6> slots{};
    int64_t now = 0;
    bool gForcePlaying = false, pullPreempted = false, atLimit = false, rough = false, boosting = false;
    bool fresh = true;
    float lastRatio = 0, lastTilt = 0;
    int lastPeriod = 8000, lastRumble = 0, lastSpring = 0;
    void adjust(ForceEffect effect, int parameter);
};
} // namespace rq
