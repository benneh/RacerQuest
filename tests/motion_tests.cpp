#include "physics.hpp"
#include <fstream>
#include <iostream>
bool near(float a, float b) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= std::max(.002f, std::abs(b) * .00002f);
}
bool near(rq::Vec3 a, rq::Vec3 b) {
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}
std::istream &operator>>(std::istream &in, rq::Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("motion_tests <GOG exe> <motion oracle>");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("Missing motion fixture");
        rq::PodStats pods[23];
        for (unsigned i = 0; i < 23; i++)
            pods[i] = rq::readPodStats(argv[1], i);
        rq::MotionState s, expected;
        rq::Vec3 position, forward, resultExpected;
        int pod, count = 0, failures = 0;
        double dt;
        while (in >> pod >> dt >> s.speed.flags0 >> s.speed.flags1 >> s.speed.scoreFlags >>
               s.speed.throttle >> s.speed.accelThrust >> s.speed.boostValue >> s.speed.speedMultiplier >>
               s.speed.groundDistance >> s.speed.surfaceSpeedFactor >> s.speed.surfaceSpeedBonus >>
               s.speed.pitch >> s.traction.surfaceGripFactor >> s.traction.slide >>
               s.traction.paceMultiplier >> s.lodDistance >> position >> forward >> s.traction.velocity >>
               s.collisionVelocity >> s.opponentVelocity >> s.slopeVelocity >> expected.speed.flags0 >>
               expected.speed.flags1 >> expected.speed.accelThrust >> expected.speed.boostValue >>
               expected.traction.slide >> expected.traction.velocity >> expected.collisionVelocity >>
               expected.opponentVelocity >> expected.wallPushback >> resultExpected) {
            if (pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid pod index");
            count++;
            auto result = rq::integrateOriginalMotion(
                s, pods[pod], position, forward, dt, [](rq::Vec3 &, rq::Vec3) -> bool {
                    throw std::runtime_error("Unexpected collision path in flat/distant fixture");
                });
            if (!near(result, resultExpected) || !near(s.speed.accelThrust, expected.speed.accelThrust) ||
                !near(s.speed.boostValue, expected.speed.boostValue) ||
                !near(s.traction.slide, expected.traction.slide) ||
                !near(s.traction.velocity, expected.traction.velocity) ||
                !near(s.collisionVelocity, expected.collisionVelocity) ||
                !near(s.opponentVelocity, expected.opponentVelocity) ||
                !near(s.wallPushback, expected.wallPushback) || s.speed.flags0 != expected.speed.flags0 ||
                s.speed.flags1 != expected.speed.flags1) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " position=" << result.x << "," << result.y << ","
                              << result.z << " expected=" << resultExpected.x << "," << resultExpected.y
                              << "," << resultExpected.z << " thrust=" << s.speed.accelThrust
                              << " expected=" << expected.speed.accelThrust << "\n";
            }
        }
        if (count != 2300 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " motion cases");
        std::cout << "PASS: 2300 original-x86 vs native flat/distant motion cases\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
