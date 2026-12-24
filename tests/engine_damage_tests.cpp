// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("engine_damage_tests <exe> <fixture>");
        std::ifstream in(argv[2]);
        PodStats pods[23];
        for (int i = 0; i < 23; ++i)
            pods[i] = readPodStats(argv[1], i);
        auto near = [](float a, float b) { return std::isfinite(a) && std::abs(a - b) < .00005f; };
        int pod, count = 0, failures = 0;
        while (in >> pod) {
            double dt;
            SpeedState speed;
            HeatState heat, expectedHeat;
            EngineDamageState damage, expected;
            OriginalRandom random;
            uint32_t expectedFlags, expectedRandom;
            int expectedExplosion;
            in >> dt >> speed.flags0 >> speed.flags1 >> damage.repairTimer >> damage.warningTimer >>
                damage.totalDamage >> random.state;
            for (float &v : damage.damage)
                in >> v;
            for (float &v : damage.worstDamage)
                in >> v;
            for (auto &v : heat.engineStatus)
                in >> v;
            in >> expectedFlags >> expected.repairTimer >> expected.warningTimer >> expected.totalDamage >>
                expectedRandom;
            for (float &v : expected.damage)
                in >> v;
            for (float &v : expected.worstDamage)
                in >> v;
            for (auto &v : expectedHeat.engineStatus)
                in >> v;
            in >> expectedExplosion;
            if (!in || pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid fixture");
            applyOriginalEngineFireDamage(speed, heat, damage, pods[pod], dt, random);
            auto event = repairOriginalEngines(speed, heat, damage, pods[pod], dt, random);
            bool pass = speed.flags0 == expectedFlags && random.state == expectedRandom &&
                        heat.engineStatus == expectedHeat.engineStatus &&
                        near(damage.repairTimer, expected.repairTimer) &&
                        near(damage.warningTimer, expected.warningTimer) &&
                        near(damage.totalDamage, expected.totalDamage) &&
                        event.explodeSide == expectedExplosion;
            for (int i = 0; i < 6; ++i)
                pass &= near(damage.damage[i], expected.damage[i]) &&
                        near(damage.worstDamage[i], expected.worstDamage[i]);
            ++count;
            if (!pass && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " flags=" << speed.flags0 << '/' << expectedFlags
                          << " rng=" << random.state << '/' << expectedRandom
                          << " explosion=" << event.explodeSide << '/' << expectedExplosion << '\n';
        }
        if (count != 2300 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 2300 original fire-damage/repair sequences, all 23 pods\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
