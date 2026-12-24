// SPDX-License-Identifier: AGPL-3.0-or-later
#include "recovery.hpp"
#include "recovery_view.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool v, const char *m) {
    if (!v)
        throw std::runtime_error(m);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "crash_tests executable fixture");
        std::ifstream in(argv[2]);
        char mode;
        int total = 0;
        while (in >> mode) {
            SpeedState s;
            in >> s.flags0 >> s.flags1;
            uint32_t f0, f1;
            bool pass = true;
            if (mode == 'E') {
                float timer, wantTimer;
                unsigned side, seed, wantSeed, count;
                in >> timer >> side >> seed >> f0 >> f1 >> wantTimer >> wantSeed >> count;
                OriginalRandom random{seed};
                auto event = startOriginalExplosion(s, timer, side, random);
                pass = std::abs(timer - wantTimer) < .000001f && random.state == wantSeed;
                require(count == 0 || count == 2, "Invalid explosion fixture");
                for (unsigned i = 0; i < count; ++i) {
                    unsigned sound;
                    float pitch;
                    in >> sound >> pitch;
                    pass &= event.sounds[i] == sound && std::abs(event.pitches[i] - pitch) < .000001f;
                }
                pass &= (event.side != 0) == (count == 2);
            } else if (mode == 'C') {
                float immune, wantImmune, wantTimer;
                unsigned stage;
                int released;
                double dt;
                DeathCameraClock clock;
                clock.active = true;
                in >> immune >> clock.stage >> clock.timer >> dt >> f0 >> f1 >> wantImmune >> stage >>
                    wantTimer >> released;
                bool actual = advanceOriginalDeathClock(clock, s, immune, dt);
                pass = actual == bool(released) && clock.active == !bool(released) && clock.stage == stage &&
                       std::abs(clock.timer - wantTimer) < .000001f && immune == wantImmune;
            } else if (mode == 'S') {
                float idle, wantIdle;
                in >> idle >> f0 >> f1 >> wantIdle;
                requestOriginalAiStallRecovery(s.flags0, idle);
                pass = idle == wantIdle;
            } else
                throw std::runtime_error("Unknown crash fixture");
            pass &= bool(in) && s.flags0 == f0 && s.flags1 == f1;
            if (!pass) {
                std::cerr << "Mismatch case=" << total << " mode=" << mode << '\n';
                return 1;
            }
            ++total;
        }
        require(total == 5000, "Missing crash cases");
        for (int hz : {30, 60, 72, 90, 120}) {
            const double dt = 1. / hz;
            StationaryAiRecovery stationary;
            unsigned requests = 0;
            for (int frame = 0; frame < 9 * hz; ++frame) {
                // Captured wall-contact jitter must not prevent recovery.
                Vec3 position{400 + float(std::sin(frame * .1) * 3), 6352,
                              -382 + float(std::cos(frame * .1) * 4)};
                if (stationary.update(position, 0x92, .98f, true, dt)) {
                    require(frame >= 8 * hz && frame <= 8 * hz + 1,
                            "Stationary recovery did not respect elapsed seconds");
                    ++requests;
                }
            }
            require(requests == 1, "Stationary AI was not recovered exactly once");
            for (const auto velocity : {Vec3{20, 0, 0}, Vec3{0, 0, 20}}) {
                StationaryAiRecovery moving;
                for (int frame = 0; frame < 20 * hz; ++frame)
                    require(!moving.update(velocity * float(frame * dt), 0x92, .98f, true, dt),
                            "Moving AI incorrectly requested stationary recovery");
            }
            for (uint32_t flags : {0xa2u, 0x22u, 0x91u, 0x1092u, 0x2092u, 0x4092u})
                for (int frame = 0; frame < 9 * hz; ++frame)
                    require(!stationary.update({}, flags, 1, true, dt),
                            "Local, countdown, or recovering pod requested fallback recovery");
            for (int frame = 0; frame < 9 * hz; ++frame) {
                require(!stationary.update({}, 0x92, 0, true, dt),
                        "AI without throttle requested fallback recovery");
                require(!stationary.update({}, 0x92, 1, false, dt),
                        "Inactive/finished AI requested fallback recovery");
            }
            for (int frame = 0; frame < 7 * hz; ++frame)
                require(!stationary.update({}, 0x92, 1, true, dt), "Premature recovery");
            require(!stationary.update({}, 0x92, 0, true, dt), "Throttle release failed");
            for (int frame = 0; frame < 7 * hz; ++frame)
                require(!stationary.update({}, 0x92, 1, true, dt),
                        "Throttle release did not start a fresh observation window");
        }
        // At every supported display rate, switching between route poses occurs under
        // full black. At least one submitted frame is black on both sides of the switch.
        for (int hz : {72, 80, 90, 120}) {
            RecoveryView view;
            Mat4 body;
            body.m[12] = 42;
            view.start(body, {1, 2, 3}, .5f);
            double accumulator = 0;
            bool previousHold = true;
            float previousBrightness = 1;
            int switches = 0;
            for (int frame = 0; frame < hz; ++frame) {
                accumulator += 1. / hz;
                while (accumulator >= 1. / 120) {
                    view.step(1. / 120);
                    accumulator -= 1. / 120;
                }
                float light = view.brightness();
                bool hold = view.holdOldPose();
                require(light >= 0 && light <= 1, "Invalid recovery fade brightness");
                if (previousHold && !hold) {
                    require(light == 0 && previousBrightness == 0, "Recovery teleport was visible");
                    ++switches;
                }
                previousHold = hold;
                previousBrightness = light;
            }
            require(switches == 1 && !view.active && view.brightness() == 1, "Recovery fade never completed");
        }
        // End-to-end clock boundaries: no control release in the same tick as stage 3 entry.
        SpeedState s;
        s.flags0 = 0x4022;
        float immunity = 10;
        DeathCameraClock clock{0, 1, true};
        int ticks = 0;
        while (clock.active && ticks < 400) {
            advanceOriginalDeathClock(clock, s, immunity, 1. / 120);
            ++ticks;
        }
        require(ticks >= 301 && ticks <= 304 && (s.flags0 & 0x4000) == 0 && (s.flags0 & 0x2000) &&
                    immunity == 3,
                "Death sequence released control early");
        s.flags1 = 0x4000;
        float timer = 0;
        advanceOriginalExplosion(s, 200, timer, 1. / 120);
        require(s.flags0 & 0x1000, "Expired explosion did not request recovery");
        s.flags0 = 0x22;
        timer = 1;
        advanceOriginalExplosion(s, 199.9f, timer, 1. / 120);
        require(s.flags0 & 0x1000, "Slow explosion did not request recovery");
        s.flags0 = 0x2022;
        immunity = .001;
        advanceOriginalRecoveryImmunity(s, immunity, 1. / 120);
        require(!(s.flags0 & 0x2000) && (s.flags1 & 0x200000), "Immunity did not expire");
        std::cout << "PASS: 5000 original explosion/death-clock/AI-stall comparisons; native stationary "
                     "AI recovery at 30/60/72/90/120 Hz; recovery clock ticks="
                  << ticks << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
