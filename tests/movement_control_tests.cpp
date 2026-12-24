// SPDX-License-Identifier: AGPL-3.0-or-later
#include "movement_control.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
std::istream &operator>>(std::istream &in, Vec3 &v) {
    return in >> v.x >> v.y >> v.z;
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("movement_control_tests executable fixture");
        std::ifstream in(argv[2]);
        int pod, count = 0, failed = 0;
        float maximum = 0, angleError = 0;
        auto near = [&](float a, float b) {
            float e = std::abs(a - b) / std::max(1.f, std::abs(b));
            maximum = std::max(maximum, e);
            return std::isfinite(a) && e < 3e-6;
        };
        auto vec = [&](Vec3 a, Vec3 b) { return near(a.x, b.x) & near(a.y, b.y) & near(a.z, b.z); };
        auto angle = [&](Vec3 a, Vec3 b) {
            float e = std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
            angleError = std::max(angleError, e);
            return e < .003f;
        };
        while (in >> pod) {
            double dt;
            unsigned damaged;
            MotionState m;
            GravityState g;
            OrientationState o;
            WallState w;
            MovementControlState c;
            Vec3 p, delta, prev, wp, wprev, wdown, wbefore, wangles, wcallPosition, wcallForward;
            uint32_t f0, f1, terrain;
            float scale, rate, target, modifier, pitch, factor, grip;
            in >> dt >> m.speed.flags0 >> m.speed.flags1 >> damaged >> o.right >> o.forward >> o.up >> p >>
                delta >> g.worldDown >> g.gravityScale >> m.traction.paceMultiplier >> c.turnRate >>
                c.turnTarget >> c.autoTilt >> c.contactKick >> w.turnModifier >> c.pitchRate >>
                c.pitchTarget >> o.manualTilt >> m.speed.surfaceSpeedFactor >> m.traction.surfaceGripFactor >>
                f0 >> f1 >> scale >> wdown >> rate >> target >> modifier >> pitch >> wbefore >> wangles >>
                terrain >> factor >> grip >> wp >> wprev >> wcallPosition >> wcallForward;
            if (!in)
                throw std::runtime_error("Truncated movement-control fixture");
            c.terrain = 111;
            c.splineTerrain = 222;
            unsigned calls = 0;
            Vec3 callPosition;
            updateOriginalMovementControl(m, g, o, w, c, readPodStats(argv[1], pod), p, prev, damaged, dt,
                                          [&](Vec3 a) {
                                              ++calls;
                                              callPosition = a;
                                              return a + delta;
                                          });
            bool pass = m.speed.flags0 == f0 && m.speed.flags1 == f1 && c.terrain == terrain && calls == 1;
            pass &= near(g.gravityScale, scale) & vec(g.worldDown, wdown) & near(c.turnRate, rate) &
                    near(c.turnTarget, target) & near(w.turnModifier, modifier) & near(c.pitchRate, pitch) &
                    angle(c.beforeAngles, wbefore) & angle(c.angles, wangles) &
                    near(m.speed.surfaceSpeedFactor, factor) & near(m.traction.surfaceGripFactor, grip) &
                    vec(p, wp) & vec(prev, wprev) & vec(callPosition, wcallPosition) &
                    vec(o.forward, wcallForward);
            if (!pass && failed++ < 10)
                std::cerr << "case=" << count << " rate=" << c.turnRate << '/' << rate
                          << " target=" << c.turnTarget << '/' << target << " pitch=" << c.pitchRate << '/'
                          << pitch << " gravity=" << g.gravityScale << '/' << scale << '\n';
            ++count;
        }
        std::cout << "Movement-control maximum normalized=" << maximum << " angle absolute=" << angleError
                  << '\n';
        if (count != 5000 || failed)
            throw std::runtime_error(std::to_string(failed) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 5000 original movement-control sequences; gravity reset, "
                     "damage/boost/manual/magnet steering, pitch-rate slew and wall-mode state\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
