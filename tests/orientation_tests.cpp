#include "physics.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
bool near(float a, float b, float tolerance) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= tolerance;
}
bool near(Vec3 a, Vec3 b, float tolerance) {
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("orientation_tests <verified exe> <orientation fixture>");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("Missing orientation fixture");
        PodStats pods[23];
        for (unsigned i = 0; i < 23; ++i)
            pods[i] = readPodStats(argv[1], i);
        OrientationState s, expected;
        Vec3 normal, beforeExpected, afterExpected;
        float ground, yawDelta;
        double dt;
        int pod, count = 0, failures = 0;
        float maxAngleError = 0, maxBasisError = 0;
        auto error = [](Vec3 a, Vec3 b) {
            return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
        };
        while (in >> pod >> dt >> s.flags0 >> s.flags1 >> s.lodDistance >> s.renormalizeCounter >> s.right >>
               s.forward >> s.up >> s.worldDown >> normal >> ground >> s.pitch >> s.turnRate >>
               s.tiltTarget >> s.manualTilt >> yawDelta >> beforeExpected >> afterExpected >>
               expected.tiltTarget >> expected.tiltAngle >> expected.right >> expected.forward >>
               expected.up >> expected.renormalizeCounter) {
            if (pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid pod index");
            ++count;
            Vec3 before = computeOriginalTilt(s.forward, s.right, s.worldDown), after = before;
            after.x = yawDelta;
            calculateOriginalTilt(s, pods[pod], normal, ground, after, dt);
            rotateOriginalBasis(s, after - before);
            maxAngleError =
                std::max({maxAngleError, error(before, beforeExpected), error(after, afterExpected)});
            maxBasisError = std::max({maxBasisError, error(s.right, expected.right),
                                      error(s.forward, expected.forward), error(s.up, expected.up)});
            // Different floating-point evaluation widths: x87 extended versus ARM64 float/double.
            if (!near(before, beforeExpected, .003f) || !near(after, afterExpected, .003f) ||
                !near(s.tiltTarget, expected.tiltTarget, .003f) ||
                !near(s.tiltAngle, expected.tiltAngle, .003f) || !near(s.right, expected.right, .0002f) ||
                !near(s.forward, expected.forward, .0002f) || !near(s.up, expected.up, .0002f) ||
                s.renormalizeCounter != expected.renormalizeCounter) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " before_error=" << error(before, beforeExpected)
                              << " after_error=" << error(after, afterExpected)
                              << " right_error=" << error(s.right, expected.right)
                              << " forward_error=" << error(s.forward, expected.forward)
                              << " up_error=" << error(s.up, expected.up) << '\n';
            }
        }
        std::cout << "Orientation maximum angle error=" << maxAngleError << " basis error=" << maxBasisError
                  << '\n';
        if (count != 4600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " orientation sequences");
        std::cout << "PASS: 4600 original-x86 vs native tilt/alignment/basis sequences\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
