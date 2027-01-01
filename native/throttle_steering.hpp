// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
namespace rq {
// HOTAS: two throttle levers, one for the engine on each side. Most of a race
// is flown flat out, so hands at rest mean full power. The player only moves to
// do something: slide one hand back to turn that way, or both back to ease off
// and then brake. Nothing has to be held up, held forward or squeezed.
// Positions are in the seat frame, in metres: +X right, +Y up, -Z forward.
// Hands are physical: 0 left, 1 right.
//
// The resting place is found once, on the grid, and then stays where it is: a
// crash, a pause or a hand the headset loses never moves it. Only a squeezed
// grip, a new start or a recentred headset does.
//
// This only reads the player's hands. The pod still receives the original's
// single throttle, turn and brake, so cornering costs exactly what it costs in
// every other steering mode.
class ThrottleLevers {
  public:
    struct Lever {
        float value = 1;  // -1 fully back, 0 idle, 1 fully forward.
        float back = 0;   // Slides behind the resting place; negative is ahead of it.
        float rest = 0;   // Resting place of the hand, along Z.
        float last = 0;   // Hand position in the previous update.
        float lost = 0;   // Seconds without a tracked hand.
        float still = 0;  // Seconds without much movement, while settling.
        float settled = 0; // Seconds spent settling or returning.
        bool followed = false; // `last` is from the previous update.
        bool rebased = false;  // Work out `rest` again from the present setting.
        bool settling = true;  // Still finding the resting place.
        bool returning = false; // Back from a pause, on the way to it.
        bool away = false;
    };
    static constexpr float lostSeconds = 1;
    static constexpr float slack = .15f;     // Part of the slide that does nothing.

  private:
    std::array<Lever, 2> levers;

  public:
    const Lever &lever(unsigned hand) const {
        return levers.at(hand);
    }
    // Both fully forward. Wherever the hands come to rest becomes full power.
    void forgetRest() {
        levers = {};
    }
    // After a pause: the same resting places, with time for the hands to get there.
    void resume() {
        for (auto &lever : levers) {
            const float rest = lever.rest;
            const bool settling = lever.settling, rebased = lever.rebased;
            lever = {};
            lever.rest = rest;
            lever.settling = settling;
            lever.rebased = rebased;
            lever.returning = !settling;
        }
    }
    // The seat has moved under the player: carry on from the same settings.
    void rebase() {
        for (auto &lever : levers)
            lever.rebased = true;
    }
    // This is where the hand rests now.
    void restHere(unsigned hand) {
        auto &lever = levers.at(hand);
        lever.back = 0;
        lever.rebased = true;
        lever.settling = lever.returning = false;
    }
    // Metres of slide back from rest for the tightest turn.
    static float travel(float rangeDegrees) {
        return .03f + .04f * (std::clamp(rangeDegrees, 15.f, 60.f) - 15) / 45;
    }
    // `waiting` is the countdown on the grid: the hands are free to settle.
    // Returns a bit for each lever that has just come back to full power.
    unsigned update(const std::array<Vec3, 2> &hands, const std::array<bool, 2> &tracked, float travel, float dt, bool waiting = false) {
        unsigned returned = 0;
        for (unsigned hand = 0; hand < 2; ++hand) {
            auto &lever = levers[hand];
            if (!tracked[hand]) {
                // A lever stays put when its hand cannot be seen.
                lever.followed = false;
                lever.lost += dt;
                continue;
            }
            const float z = hands[hand].z;
            lever.lost = 0;
            if (!lever.followed) {
                lever.last = z;
                lever.followed = true;
            }
            if (lever.rebased) {
                lever.rest = z - lever.back * travel;
                lever.rebased = false;
            }
            if (waiting) {
                lever.settling = true;
                lever.returning = false;
                lever.settled = .3f; // Hands that are still at GO are ready at once.
            }
            if (lever.settling) {
                // Coming from a menu, the hands are still on their way down to
                // the chair arms. Wait until they stop, but never for long. A
                // hand that was still a moment ago may already be turning.
                if (!waiting)
                    lever.settled += dt;
                if (!waiting && ((lever.still > .2f && lever.settled > .3f) || lever.settled > 1.5f)) {
                    lever.settling = false;
                } else {
                    lever.still = std::abs(z - lever.last) <= .08f * dt ? lever.still + dt : 0;
                    lever.rest = z;
                }
            }
            lever.last = z;
            lever.back = (z - lever.rest) / travel;
            if (lever.returning) {
                lever.settled += dt;
                if (std::abs(lever.back) <= slack || lever.settled > 1.5f)
                    lever.returning = false;
                else
                    lever.back = 0;
            }
        }
        for (unsigned hand = 0; hand < 2; ++hand) {
            auto &lever = levers[hand];
            lever.value = std::clamp(1 - std::max(lever.back - slack, 0.f) / (1 - slack), -1.f, 1.f);
            if (lever.value < .85f)
                lever.away = true;
            else if (lever.away && lever.value >= 1) {
                lever.away = false;
                returned |= 1u << hand;
            }
        }
        return returned;
    }
    bool lost() const {
        return levers[0].lost > lostSeconds || levers[1].lost > lostSeconds;
    }
    // Positive turns right: the left engine is pushing harder.
    float difference() const {
        return levers[0].value - levers[1].value;
    }
    // The leading lever sets the power. Averaging them would slow every corner,
    // and the first part of the pull keeps full power in case both hands drift.
    float throttle() const {
        return std::clamp(std::max(levers[0].value, levers[1].value) / .8f, 0.f, 1.f);
    }
    bool braking() const {
        return std::max(levers[0].value, levers[1].value) < -.1f;
    }
    // How the levers would stand for a pod driven any other way, so that they
    // can be shown in every steering mode. Positive steering turns right.
    static std::array<float, 2> shown(float throttle, bool brake, float steering) {
        const float lead = brake ? -1.f : std::clamp(throttle, 0.f, 1.f), turn = std::clamp(steering, -1.f, 1.f);
        return {std::max(lead - std::max(-turn, 0.f), -1.f), std::max(lead - std::max(turn, 0.f), -1.f)};
    }
    // Shown air brakes, 0 closed to 1 open: a lever opens its own engine's
    // flaps when it trails the other one or is pulled back.
    std::array<float, 2> airBrakes() const {
        const float lead = std::max(levers[0].value, levers[1].value);
        std::array<float, 2> open{};
        for (unsigned hand = 0; hand < 2; ++hand)
            open[hand] = std::clamp((std::max(lead - levers[hand].value, -levers[hand].value) - .05f) / .9f, 0.f, 1.f);
        return open;
    }
};
} // namespace rq
