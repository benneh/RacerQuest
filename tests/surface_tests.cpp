// SPDX-License-Identifier: AGPL-3.0-or-later
#include "surface.hpp"
#include <fstream>
#include <iostream>
#include <vector>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("surface_tests executable fixture");
        std::ifstream in(argv[2]);
        int count = 0, failures = 0;
        double dt;
        float maxError = 0;
        auto near = [&](float a, float b) {
            float e = std::abs(a - b);
            maxError = std::max(maxError, e);
            return std::isfinite(a) && e < .00005f;
        };
        auto nearVec = [&](Vec3 a, Vec3 b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); };
        while (in >> dt) {
            MotionState m, want;
            SurfaceState s, expected;
            SurfaceBehavior behavior;
            SurfaceOptions options;
            Vec3 pos, prev;
            float speed;
            bool has;
            unsigned eventCount;
            in >> m.speed.flags0 >> m.speed.flags1 >> m.lodDistance >> speed >> pos >> prev >>
                m.traction.velocity >> m.slopeVelocity >> m.speed.surfaceSpeedBonus >>
                m.speed.surfaceSpeedFactor >> m.traction.surfaceGripFactor >> s.transitionValue >>
                s.partSinkOffset >> s.collisionToggles >> has >> behavior.flags >> behavior.reaction >>
                behavior.clearCollision >> behavior.setCollision >> behavior.trigger >>
                options.specialTrigger >> options.reflections >> options.debugToggleWallMode >>
                want.speed.flags0 >> want.speed.flags1 >> want.traction.velocity >> want.slopeVelocity >>
                want.speed.surfaceSpeedBonus >> want.speed.surfaceSpeedFactor >>
                want.traction.surfaceGripFactor >> expected.transitionValue >> expected.partSinkOffset >>
                expected.collisionToggles >> eventCount;
            if (eventCount > 2 || !in)
                throw std::runtime_error("Invalid surface fixture");
            std::vector<uint32_t> events, wantEvents(eventCount);
            for (auto &v : wantEvents)
                in >> v;
            updateOriginalSurface(m, s, has ? &behavior : nullptr, pos, prev, speed, dt, options,
                                  [&](uint32_t id) { events.push_back(id); });
            bool pass = m.speed.flags0 == want.speed.flags0 && m.speed.flags1 == want.speed.flags1 &&
                        nearVec(m.traction.velocity, want.traction.velocity) &&
                        nearVec(m.slopeVelocity, want.slopeVelocity) &&
                        near(m.speed.surfaceSpeedBonus, want.speed.surfaceSpeedBonus) &&
                        near(m.speed.surfaceSpeedFactor, want.speed.surfaceSpeedFactor) &&
                        near(m.traction.surfaceGripFactor, want.traction.surfaceGripFactor) &&
                        s.transitionValue == expected.transitionValue &&
                        s.partSinkOffset == expected.partSinkOffset &&
                        s.collisionToggles == expected.collisionToggles && events == wantEvents;
            if (!pass && failures++ < 12)
                std::cerr << "case=" << count << " flags=" << m.speed.flags0 << '/' << want.speed.flags0
                          << ',' << m.speed.flags1 << '/' << want.speed.flags1
                          << " bonus=" << m.speed.surfaceSpeedBonus << '/' << want.speed.surfaceSpeedBonus
                          << " events=" << events.size() << '/' << wantEvents.size() << '\n';
            ++count;
        }
        if (count != 5000 || failures)
            throw std::runtime_error(std::to_string(failures) + " surface mismatches / " +
                                     std::to_string(count));
        std::cout << "PASS: 5000 original surface-tag cases; flags, traction, collision masks, special-mode "
                     "transitions, trigger order and fall reset; max float error="
                  << maxError << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
