// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player_control.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool pass, const char *message) {
    if (!pass)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "player_control_tests <exe> <fixture>");
        PodStats pods[23];
        for (int i = 0; i < 23; ++i)
            pods[i] = readPodStats(argv[1], i);
        std::ifstream in(argv[2]);
        int pod, count = 0, failures = 0;
        while (in >> pod) {
            double dt;
            float steer, pitch, speed, roll, cooldown;
            int thrust, brake, bank;
            uint32_t flags0, flags1, wantFlags0;
            EngineDamageState damage;
            bool damaged = false;
            in >> dt >> steer >> pitch >> thrust >> brake >> bank >> speed >> flags0 >> flags1;
            for (auto &v : damage.damage)
                in >> v;
            for (int i = 0; i < 6; ++i) {
                unsigned status;
                in >> status;
                damaged |= (status & 0x14) != 0;
            }
            float wantTurn, wantPitch, wantThrottle, wantRoll;
            in >> roll >> cooldown >> wantTurn >> wantPitch >> wantThrottle >> wantRoll >> wantFlags0;
            require(bool(in), "Invalid player control fixture");
            const float pull = originalDamageSteering(flags0, flags1, damage, damaged);
            const float trim = std::abs(pitch) > .1f ? 1 - pitch * .4f : 1;
            const float turn = -std::clamp(originalSteeringDemand(steer + pull) * trim, -1.f, 1.f) * pods[pod].maxTurnRate;
            require(std::abs(turn + stickTurnShare(steer, pull, pitch) * pods[pod].maxTurnRate) < .002f, "Thumbstick turn differs");
            easeOriginalManualRoll(roll, damaged ? 0 : float((bank == 2) - (bank == 1)), speed, dt);
            const bool pass = std::abs(turn - wantTurn) < .002f && std::abs(roll - wantRoll) < .00001f && pitch == wantPitch;
            if (!pass && failures++ < 12)
                std::cerr << "case " << count << " turn " << turn << '/' << wantTurn << " roll " << roll << '/' << wantRoll << '\n';
            ++count;
        }
        require(count == 6000 && !failures, "Player control differs from the original");
        for (float share = -1; share <= 1.001f; share += .05f)
            require(std::abs(steeringTurnShare(share, 0, 0) - std::clamp(share, -1.f, 1.f)) < 1e-6f,
                    "Level steering changed");
        require(std::abs(steeringTurnShare(1, 0, .8f) - 1.25f * .68f) < 1e-5f && steeringTurnShare(1, 0, -.8f) == 1 &&
                    steeringTurnShare(-1, 0, -.8f) == -1,
                "Nose trim at full lock differs from the original");
        require(std::abs(stickTurnShare(.5f, 0, 0) - .3125f) < 1e-6f && stickTurnShare(-1, 0, 0) == -1, "Thumbstick curve");
        // Original analogue throttle frames: axis position, then the throttle it gives.
        std::ifstream axes(std::string(argv[2]) + ".throttle");
        float position, wanted;
        int coasting, samples = 0;
        while (axes >> position >> wanted >> coasting) {
            const auto axis = originalThrottleAxis((position + 1) / 2);
            require(std::abs(axis.thrust - wanted) < 1e-5f && (axis.position <= .5f) == bool(coasting), "Throttle axis differs");
            ++samples;
        }
        require(samples == 100, "Missing throttle samples");
        for (float keep : {.9f, .5f, .875f, 0.f}) {
            float a = 1, b = 1;
            for (int i = 0; i < 30; ++i) a *= keepOriginalFrame(keep, 1. / 30, 0);
            for (int i = 0; i < 120; ++i) b *= keepOriginalFrame(keep, 1. / 120, 30);
            require(std::abs(a - b) < 1e-5f, "Frame blend changes with step length");
        }
        std::cout << "PASS: 6000 original player control frames; level steering, nose trim and frame blends\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
