// SPDX-License-Identifier: AGPL-3.0-or-later
#include "energy_binder.hpp"
#include "race_session.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 2, "binder_ignition_tests fixture");
        std::ifstream in(argv[1]);
        BinderIgnitionClock clock, expected;
        float command;
        double dt;
        uint32_t flags;
        int pilot, present, sound;
        unsigned count = 0;
        while (in >> clock.eventTime >> clock.ignitionTime >> command >> dt >> flags >> pilot >> present >>
               expected.eventTime >> expected.ignitionTime >> sound) {
            const auto cue = updateOriginalBinderIgnition(clock, command, dt, flags, pilot, present);
            require(clock.eventTime == expected.eventTime && clock.ignitionTime == expected.ignitionTime,
                    "Original ignition clock mismatch");
            require(cue.sound == sound, "Original ignition cue mismatch");
            if (sound >= 0)
                require(cue.priority == 6 && cue.pitch == .25f && cue.volume == .5f && !cue.loop,
                        "Ignition sound parameters mismatch");
            ++count;
        }
        require(count == 4000, "Missing ignition fixture rows");
        // The VR start uses the retail skipped-sweep command. Check every pod
        // ordinal through countdown/Go, pause (no ticks), restart and recovery.
        for (int ordinal = 0; ordinal < 20; ++ordinal) {
            for (int hz : {72, 90, 120}) {
                BinderIgnitionClock c;
                TimedRace race;
                uint32_t f0 = 0x21, f1 = 0;
                auto cue = updateOriginalBinderIgnition(c, 1000, 0, f0, 0);
                require(cue.sound == -1 && c.ignitionTime == 0, "Skipped intro cue/state incorrect");
                EnergyBinderPose beam;
                float previous = 0;
                bool seen = false;
                for (int step = 0; step < hz * 5; ++step) {
                    cue = updateOriginalBinderIgnition(c, -2, 1.0 / hz, f0, 0);
                    race.beforeStep(f0, f1, 0, false, 0, 1.0 / hz);
                    updateOriginalEnergyBinder(beam, c.ignitionTime, int16_t(ordinal), f0, {-2, 0, 1},
                                               {2, 0, 1});
                    require(cue.sound == -1, "Skipped intro replayed ignition cue");
                    if (beam.visible) {
                        require(beam.scale.m[5] >= previous, "Ignition shrank before race start");
                        previous = beam.scale.m[5];
                        seen = true;
                    } else
                        require(!seen, "Binder disappeared after ignition");
                    if (!race.countdown())
                        require(beam.visible && beam.scale.m[5] == 1, "Go did not fully ignite binder");
                }
                const auto saved = c;
                for (int i = 0; i < 10; ++i)
                    updateOriginalEnergyBinder(beam, c.ignitionTime, int16_t(ordinal), f0, {-2, 0, 1},
                                               {2, 0, 1});
                require(c.eventTime == saved.eventTime && c.ignitionTime == 1000,
                        "Paused presentation advanced ignition");
                f0 = (f0 & ~15u) | 3;
                updateOriginalEnergyBinder(beam, c.ignitionTime, int16_t(ordinal), f0, {-2, 0, 1}, {2, 0, 1});
                require(beam.visible && beam.scale.m[5] == 1, "Recovery restarted ignition");
                c = {};
                updateOriginalBinderIgnition(c, 1000, 0, 0x21, 0);
                updateOriginalEnergyBinder(beam, c.ignitionTime, int16_t(ordinal), 0x21, {-2, 0, 1},
                                           {2, 0, 1});
                require(!beam.visible, "Race restart retained old lightning");
            }
        }
        std::cout << count
                  << " exact original ignition cases; 60 countdown/pause/restart/recovery sequences passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
