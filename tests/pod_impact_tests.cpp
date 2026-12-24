// SPDX-License-Identifier: AGPL-3.0-or-later
#include "recovery.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("pod_impact_tests executable fixture");
        std::ifstream in(argv[2]);
        int pod, count = 0, failures = 0;
        auto near = [](float a, float b) { return std::isfinite(a) && std::abs(a - b) < .00005f; };
        while (in >> pod) {
            SpeedState s, want;
            HeatState heat, wantHeat;
            EngineDamageState damage, expected;
            OriginalRandom random;
            float speed, maximum, force, turn, timer, wantTimer;
            uint32_t wantSeed;
            in >> s.flags0 >> s.flags1 >> speed >> maximum >> force >> turn >> s.throttle >> timer >>
                damage.totalDamage >> damage.hitFlashTimer >> damage.vehicleBumpTimer >> random.state;
            for (auto &v : damage.damage)
                in >> v;
            for (auto &v : damage.worstDamage)
                in >> v;
            for (auto &v : heat.engineStatus)
                in >> v;
            in >> want.flags0 >> want.flags1 >> want.throttle >> wantTimer >> expected.totalDamage >>
                expected.hitFlashTimer >> expected.vehicleBumpTimer >> wantSeed;
            for (auto &v : expected.damage)
                in >> v;
            for (auto &v : expected.worstDamage)
                in >> v;
            for (auto &v : wantHeat.engineStatus)
                in >> v;
            if (!in || pod < 0 || pod >= 23)
                throw std::runtime_error("Malformed impact fixture");
            applyOriginalHitDamage(s, heat, damage, readPodStats(argv[1], pod), {0x56684c74, force}, random);
            applyOriginalImpact(s, maximum, speed, force, turn, timer, random);
            bool pass = s.flags0 == want.flags0 && s.flags1 == want.flags1 && random.state == wantSeed &&
                        s.throttle == want.throttle && near(timer, wantTimer) &&
                        near(damage.totalDamage, expected.totalDamage) &&
                        near(damage.hitFlashTimer, expected.hitFlashTimer) &&
                        near(damage.vehicleBumpTimer, expected.vehicleBumpTimer) &&
                        heat.engineStatus == wantHeat.engineStatus;
            for (int i = 0; i < 6; ++i)
                pass &= near(damage.damage[i], expected.damage[i]) &&
                        near(damage.worstDamage[i], expected.worstDamage[i]);
            if (!pass && failures++ < 12)
                std::cerr << "Mismatch case=" << count << " flags=" << s.flags0 << '/' << want.flags0 << ','
                          << s.flags1 << '/' << want.flags1 << " random=" << random.state << '/' << wantSeed
                          << '\n';
            ++count;
        }
        if (count != 4000 || failures)
            throw std::runtime_error(std::to_string(failures) + " impact mismatches / " +
                                     std::to_string(count));
        std::cout << "PASS: 4000 original vehicle-hit + complete DeathSpeed cases; damage, reset, explosion, "
                     "immunity and paired RNG\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
