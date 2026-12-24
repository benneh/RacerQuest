// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("boost_heat_tests <exe> <fixture>");
        std::ifstream in(argv[2]);
        PodStats pods[23];
        for (int i = 0; i < 23; ++i)
            pods[i] = readPodStats(argv[1], i);
        auto near = [](float a, float b) { return std::isfinite(a) && std::abs(a - b) < .00005f; };
        char kind;
        unsigned count = 0, failures = 0;
        while (in >> kind) {
            bool pass = false;
            OriginalRandom random;
            if (kind == 'R') {
                uint32_t expectedState, expectedValue;
                in >> random.state >> expectedState >> expectedValue;
                auto value = random.next();
                pass = value == expectedValue && random.state == expectedState;
            } else if (kind == 'B') {
                double dt;
                uint32_t flags, expectedFlags, expectedRandom;
                BoostChargeState charge, expected;
                BoostInputs input;
                int fired, effects;
                float pitch;
                in >> dt >> flags >> charge.stage >> charge.timer >> input.throttle >> input.digitalThrust >>
                    input.pitch >> input.button >> random.state >> expectedFlags >> expected.stage >>
                    expected.timer >> fired >> expectedRandom >> effects >> pitch;
                auto event = updateOriginalBoostCharge(flags, charge, input, dt, random);
                pass = flags == expectedFlags && charge.stage == expected.stage &&
                       near(charge.timer, expected.timer) && event.fired == bool(fired) &&
                       random.state == expectedRandom && effects == int(event.fired) &&
                       near(event.soundPitch, pitch);
            } else if (kind == 'H') {
                int pod;
                double dt;
                SpeedState speed;
                HeatState heat, expected;
                uint32_t expectedFlags, expectedRandom;
                HeatEvent eventExpected;
                in >> pod >> dt >> speed.flags0 >> speed.flags1 >> heat.temperature >> heat.manualTilt >>
                    random.state;
                for (auto &status : heat.engineStatus)
                    in >> status;
                in >> expectedFlags >> expected.temperature >> expectedRandom;
                for (auto &status : expected.engineStatus)
                    in >> status;
                in >> eventExpected.damagedPart >> eventExpected.fireballEngine;
                if (pod < 0 || pod >= 23)
                    throw std::runtime_error("Invalid fixture pod");
                auto event = updateOriginalHeat(speed, heat, pods[pod], dt, random);
                pass = speed.flags0 == expectedFlags && near(heat.temperature, expected.temperature) &&
                       random.state == expectedRandom && heat.engineStatus == expected.engineStatus &&
                       event.damagedPart == eventExpected.damagedPart &&
                       event.fireballEngine == eventExpected.fireballEngine;
            } else
                throw std::runtime_error("Unknown fixture case");
            if (!in)
                throw std::runtime_error("Truncated fixture");
            ++count;
            if (!pass && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " kind=" << kind << '\n';
        }
        if (count != 5400 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 100 original random, 3000 boost-charge and 2300 heat cases\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
