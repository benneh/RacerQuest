// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("hit_damage_tests <exe> <fixture>");
        PodStats pods[23];
        for (int i = 0; i < 23; ++i)
            pods[i] = readPodStats(argv[1], i);
        std::ifstream in(argv[2]);
        int pod, count = 0, failures = 0;
        auto near = [](float a, float b) { return std::isfinite(a) && std::abs(a - b) < .00005f; };
        while (in >> pod) {
            SpeedState speed;
            HeatState heat, expectedHeat;
            EngineDamageState damage, expected;
            OriginalRandom random;
            WallHitEvent hit;
            int lod;
            bool score, invincible;
            uint32_t flags, seed, mask;
            in >> hit.type >> hit.force >> speed.flags0 >> speed.flags1 >> lod >> score >> invincible >>
                damage.totalDamage >> damage.hitFlashTimer >> damage.vehicleBumpTimer >> random.state;
            for (auto &v : damage.damage)
                in >> v;
            for (auto &v : damage.worstDamage)
                in >> v;
            for (auto &v : heat.engineStatus)
                in >> v;
            in >> flags >> expected.totalDamage >> expected.hitFlashTimer >> expected.vehicleBumpTimer >>
                seed >> mask;
            for (auto &v : expected.damage)
                in >> v;
            for (auto &v : expected.worstDamage)
                in >> v;
            for (auto &v : expectedHeat.engineStatus)
                in >> v;
            if (!in || pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid hit fixture");
            auto actual =
                applyOriginalHitDamage(speed, heat, damage, pods[pod], hit, random, lod, score, invincible);
            bool pass = actual == mask && speed.flags0 == flags && random.state == seed &&
                        heat.engineStatus == expectedHeat.engineStatus &&
                        near(damage.totalDamage, expected.totalDamage) &&
                        near(damage.hitFlashTimer, expected.hitFlashTimer) &&
                        near(damage.vehicleBumpTimer, expected.vehicleBumpTimer);
            for (int i = 0; i < 6; ++i)
                pass &= near(damage.damage[i], expected.damage[i]) &&
                        near(damage.worstDamage[i], expected.worstDamage[i]);
            ++count;
            if (!pass && failures++ < 12)
                std::cerr << "Mismatch " << count << " type=" << hit.type << " mask=" << actual << '/' << mask
                          << " rng=" << random.state << '/' << seed << " total=" << damage.totalDamage << '/'
                          << expected.totalDamage << " bump=" << damage.vehicleBumpTimer << '/'
                          << expected.vehicleBumpTimer << '\n';
        }
        if (count != 4600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 4600 original hit-damage cases, all 23 pods, wall/landing/bump/trigger types, "
                     "immunity and RNG\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
