#include "physics.hpp"
#include <fstream>
#include <iostream>
bool near(float a, float b) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= std::max(.0005f, std::abs(b) * .00002f);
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
            throw std::runtime_error("traction_tests <GOG exe> <traction oracle>");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("Missing traction fixture");
        rq::PodStats pods[23];
        for (unsigned i = 0; i < 23; i++)
            pods[i] = rq::readPodStats(argv[1], i);
        int pod, count = 0, failures = 0;
        double dt;
        float speed, expectedSlide;
        rq::TractionState state;
        rq::Vec3 forward, expectedVelocity, expected;
        while (in >> pod >> state.flags1 >> dt >> speed >> state.surfaceGripFactor >> state.slide >>
               state.paceMultiplier >> forward >> state.velocity >> expectedVelocity >> expectedSlide >>
               expected) {
            if (pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid pod index");
            count++;
            auto result = rq::applyOriginalTraction(state, pods[pod], speed, forward, dt);
            if (!near(result, expected) || !near(state.velocity, expectedVelocity) ||
                !near(state.slide, expectedSlide)) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " output=" << result.x << "," << result.y << ","
                              << result.z << " expected=" << expected.x << "," << expected.y << ","
                              << expected.z << " slide=" << state.slide << " expected=" << expectedSlide
                              << "\n";
            }
        }
        if (count != 4600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " traction cases");
        std::cout << "PASS: 4600 original-x86 vs native traction cases\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
