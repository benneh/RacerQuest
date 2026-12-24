#include "physics.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("physics_tests <GOG exe> <oracle fixture>");
        std::ifstream in(argv[2]);
        if (!in)
            throw std::runtime_error("No oracle fixture");
        rq::PodStats pods[23];
        for (unsigned i = 0; i < 23; i++)
            pods[i] = rq::readPodStats(argv[1], i);
        for (unsigned i = 0; i < 23; i++) {
            auto offsets = rq::readPodVisualOffsets(argv[1], i);
            if (!std::isfinite(rq::length(offsets.cockpit)) ||
                !std::isfinite(rq::length(offsets.rightEngine)))
                throw std::runtime_error("Invalid visual offsets");
        }
        int pod, count = 0, failures = 0;
        rq::SpeedState s;
        double dt;
        float expectedSpeed, expectedThrust, expectedBoostReturn, expectedBoost;
        uint32_t expectedFlags0, expectedFlags1;
        auto near = [](float a, float b) {
            return std::isfinite(a) && std::isfinite(b) &&
                   std::abs(a - b) <= std::max(.0001f, std::abs(b) * .00001f);
        };
        while (in >> pod >> s.flags0 >> s.flags1 >> s.scoreFlags >> dt >> s.throttle >> s.accelThrust >>
               s.boostValue >> s.speedMultiplier >> s.groundDistance >> s.surfaceSpeedFactor >>
               s.surfaceSpeedBonus >> s.pitch >> expectedSpeed >> expectedThrust >> expectedFlags1 >>
               expectedBoostReturn >> expectedBoost >> expectedFlags0) {
            if (pod < 0 || pod >= 23)
                throw std::runtime_error("Bad fixture pod");
            count++;
            float speed = rq::updateOriginalSpeed(s, pods[pod], dt),
                  boost = rq::updateOriginalBoost(s, pods[pod], dt);
            if (!near(speed, expectedSpeed) || !near(s.accelThrust, expectedThrust) ||
                !near(boost, expectedBoostReturn) || !near(s.boostValue, expectedBoost) ||
                s.flags0 != expectedFlags0 || s.flags1 != expectedFlags1) {
                if (failures++ < 12)
                    std::cerr << "case=" << count << " speed=" << speed << " expected=" << expectedSpeed
                              << " thrust=" << s.accelThrust << " expected=" << expectedThrust
                              << " boost=" << boost << " expected=" << expectedBoostReturn
                              << " flags=" << s.flags1 << " expected=" << expectedFlags1 << "\n";
            }
        }
        if (count != 2300 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(count) +
                                     " original-x86 cases");
        std::cout << "PASS: 2300 original-x86 vs native speed/boost cases, all 23 pods and 30/60/72/90/120 "
                     "Hz deltas\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
