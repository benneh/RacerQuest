// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "smoke.hpp"
namespace rq {
// Retail 0x47e450/0x47e580. The eight shared timers are separate from the eight
// Smok object slots; a full smoke pool may reject a burst without rearming it.
struct TrackFirePool {
    std::array<float, 8> timers{};
    std::array<Vec3, 8> locations{};
    TrackFirePool() {
        reset();
    }
    void reset() {
        timers.fill(-1);
    }
    template <class RoutePosition>
    void schedule(float speed, OriginalRandom &random, const RoutePosition &atOffset) {
        random.next();
        random.next();
        for (unsigned i = 0; i < timers.size(); ++i) {
            if (timers[i] > 0)
                continue;
            timers[i] = float(double(random.next()) * 0x1p-31 * 6 + 2);
            const float offset =
                float((double(speed) * double(.0033333334140479565f)) *
                      (double(timers[i]) * double(.2857142984867096f)) * double(1.2000000476837158f));
            auto position = atOffset(offset);
            position.z -= 8;
            position.x = float(double(random.next()) * 0x1p-31 * 200 - 100 + position.x);
            position.y = float(double(random.next()) * 0x1p-31 * 200 - 100 + position.y);
            locations[i] = position;
        }
    }
    template <class Warning, class Burst>
    void tick(unsigned planet, double dt, OriginalRandom &random, const Warning &warning,
              const Burst &burst) {
        for (unsigned i = 0; i < timers.size(); ++i) {
            const float previous = timers[i];
            if (previous <= 0)
                continue;
            const double remaining = double(previous) - dt;
            timers[i] = float(remaining);
            if (previous > .800000011920929f && remaining <= double(.800000011920929f)) {
                const float pitch = float(double(random.next()) * 0x1p-31 * double(.10000000894069672f) +
                                          double(.20000000298023224f));
                float volume = float(double(random.next()) * 0x1p-31 * double(.19999998807907104f) + .5);
                int sound = 67;
                if (planet == 6) {
                    sound = 110;
                    volume = float(double(random.next()) * 0x1p-31 * double(.19999998807907104f) +
                                   double(.800000011920929f));
                }
                warning(OriginalSoundRequest{sound, 7, pitch, volume});
            }
            if (timers[i] <= 0) {
                const float pitch = float(double(random.next()) * 0x1p-31 * double(.08000000566244125f) +
                                          double(.10000000149011612f));
                const float volume = float(double(random.next()) * 0x1p-31 * double(.19999998807907104f) +
                                           double(.800000011920929f));
                burst(OriginalSoundRequest{67, 6, pitch, volume, false, false, 1000, 2000}, locations[i]);
            }
        }
    }
};
} // namespace rq
