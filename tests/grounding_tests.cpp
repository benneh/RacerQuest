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
            throw std::runtime_error("grounding_tests <GOG exe> <grounding oracle>");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("Missing grounding fixture");
        rq::PodStats pods[23];
        for (unsigned i = 0; i < 23; i++)
            pods[i] = rq::readPodStats(argv[1], i);
        rq::GravityState s, expected;
        rq::Vec3 position, expectedPosition;
        int pod, count = 0, failures = 0, expectedEvents;
        double dt;
        float ground, rate, heading, target, response, modifier, kick, expectedForce, expectedRate,
            expectedHeading;
        while (in >> pod >> dt >> s.flags0 >> s.flags1 >> ground >> s.rollExtent >> s.rightAxisZ >>
               s.fallTimer >> s.fallVelocity >> s.gravityScale >> s.speed >> s.pitch >> s.worldDown >> s.up >>
               position >> rate >> heading >> target >> response >> modifier >> kick >> expected.flags0 >>
               expected.flags1 >> expected.fallTimer >> expected.fallVelocity >> expected.fallStep >>
               expectedPosition >> expectedEvents >> expectedForce >> expectedRate >> expectedHeading) {
            if (pod < 0 || pod >= 23)
                throw std::runtime_error("Invalid pod index");
            count++;
            auto event = rq::applyOriginalGravity(s, pods[pod], position, ground, dt);
            rq::updateOriginalTurn(rate, heading, target, response, modifier, kick, dt);
            if (!near(position, expectedPosition) || !near(s.fallTimer, expected.fallTimer) ||
                !near(s.fallVelocity, expected.fallVelocity) || !near(s.fallStep, expected.fallStep) ||
                s.flags0 != expected.flags0 || s.flags1 != expected.flags1 ||
                int(event.emitted) != expectedEvents || !near(event.force, expectedForce) ||
                !near(rate, expectedRate) || !near(heading, expectedHeading)) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " fall=" << s.fallStep
                              << " expected=" << expected.fallStep << " velocity=" << s.fallVelocity
                              << " expected=" << expected.fallVelocity << " flags=" << s.flags0 << ","
                              << s.flags1 << " expected=" << expected.flags0 << "," << expected.flags1
                              << " event=" << event.force << " expected=" << expectedForce << " turn=" << rate
                              << "," << heading << " expected=" << expectedRate << "," << expectedHeading
                              << "\n";
            }
        }
        if (count != 4600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " grounding cases");
        std::cout
            << "PASS: 4600 original-x86 vs native gravity/steering cases, including landing event emission\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
