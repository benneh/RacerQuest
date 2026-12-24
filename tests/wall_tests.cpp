// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("wall_tests <exe-unused> <fixture>");
        std::ifstream in(argv[2]);
        auto read = [&](Vec3 &v) { in >> v.x >> v.y >> v.z; };
        double dt;
        int count = 0, failures = 0;
        float maxError = 0;
        while (in >> dt) {
            MotionState motion, expected;
            WallState wall, wanted;
            WallHitEvent event;
            Vec3 forward, down, normal, correction, expectedCorrection;
            float speed;
            in >> motion.speed.flags0 >> motion.speed.flags1;
            read(forward);
            read(down);
            read(normal);
            read(correction);
            read(motion.collisionVelocity);
            in >> speed >> motion.speed.accelThrust >> wall.turnModifier >> wall.hitCooldown;
            in >> expected.speed.flags0 >> expected.speed.accelThrust;
            read(expected.collisionVelocity);
            in >> wanted.turnModifier >> wanted.hitCooldown;
            read(expectedCorrection);
            in >> event.type >> event.force;
            if (!in)
                throw std::runtime_error("Invalid wall fixture");
            auto result =
                applyOriginalWallCollision(motion, wall, correction, normal, forward, down, speed, dt);
            float error = std::max({length(correction - expectedCorrection),
                                    length(motion.collisionVelocity - expected.collisionVelocity),
                                    std::abs(motion.speed.accelThrust - expected.speed.accelThrust),
                                    std::abs(wall.turnModifier - wanted.turnModifier),
                                    std::abs(wall.hitCooldown - wanted.hitCooldown),
                                    std::abs(result.force - event.force) * .001f});
            maxError = std::max(maxError, error);
            SpeedState impact, expectedImpact;
            float before, after, loss, modifier, minimum, drop;
            bool invincible;
            int explosion;
            in >> impact.flags0 >> impact.flags1 >> before >> after >> loss >> modifier >> impact.throttle >>
                invincible >> minimum >> drop >> expectedImpact.flags0 >> expectedImpact.flags1 >>
                expectedImpact.throttle >> explosion;
            if (!in)
                throw std::runtime_error("Invalid impact fixture");
            int requested =
                handleOriginalImpact(impact, before, after, loss, modifier, invincible, minimum, drop);
            if (requested != explosion || impact.flags0 != expectedImpact.flags0 ||
                impact.flags1 != expectedImpact.flags1 || impact.throttle != expectedImpact.throttle) {
                ++failures;
                if (failures < 12)
                    std::cerr << "Impact mismatch case=" << count + 1 << '\n';
            }
            ++count;
            if ((!std::isfinite(error) || error > .002f || result.type != event.type ||
                 motion.speed.flags0 != expected.speed.flags0) &&
                failures++ < 12)
                std::cerr << "Mismatch case=" << count << " error=" << error
                          << " flags=" << motion.speed.flags0 << '/' << expected.speed.flags0
                          << " event=" << result.type << '/' << event.type << '\n';
        }
        if (count != 2300 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 2300 original wall-force cases and 2300 impact/reset/explosion requests, max "
                     "scaled error="
                  << maxError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
