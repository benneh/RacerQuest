// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ground_contact.hpp"
#include "special_motion.hpp"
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
            throw std::runtime_error("special_motion_tests executable fixture");
        std::ifstream in(argv[2]);
        int mode, count = 0, failed = 0;
        double maximum = 0;
        auto near = [&](double a, double b) {
            double e = std::abs(a - b) / std::max(1., std::abs(b));
            maximum = std::max(maximum, e);
            return std::isfinite(a) && e < 3e-6;
        };
        auto vec = [&](Vec3 a, Vec3 b) { return near(a.x, b.x) & near(a.y, b.y) & near(a.z, b.z); };
        while (in >> mode) {
            bool pass = true;
            if (mode == 0) {
                MotionState m;
                Vec3 p, prev, n, push, scrape, block, wp, wn;
                float z, wground, wresult;
                uint32_t f0, f1;
                in >> m.speed.flags0 >> m.speed.flags1 >> m.lodDistance >> m.speed.groundDistance >> p >>
                    prev >> n >> push >> scrape >> block >> z >> f0 >> f1 >> wground >> wresult >> wp >> wn;
                m.wallPushback = push;
                unsigned length;
                in >> length;
                if (length > 21 || length % 7)
                    throw std::runtime_error("Bad wall event count");
                std::vector<double> want(length), events;
                for (auto &v : want)
                    in >> v;
                auto event = [&](int id, Vec3 a = {}, Vec3 b = {}) {
                    events.insert(events.end(), {double(id), a.x, a.y, a.z, b.x, b.y, b.z});
                };
                GroundContactHooks h;
                h.scrapeMove = [&](Vec3 &a, Vec3 b) {
                    event(1, a, b);
                    a = a + scrape;
                };
                h.wallCollision = [&](Vec3 a, Vec3 b) { event(2, a, b); };
                h.blockMove = [&](Vec3 &a, Vec3 b) {
                    event(3, a, b);
                    a = b + block;
                };
                h.splineHeight = [&] {
                    event(4);
                    return z;
                };
                float result = updateOriginalWallContact(m, p, prev, n, h);
                pass = m.speed.flags0 == f0 && m.speed.flags1 == f1 && events.size() == want.size();
                pass &=
                    near(m.speed.groundDistance, wground) & near(result, wresult) & vec(p, wp) & vec(n, wn);
                for (unsigned i = 0; i < std::min(events.size(), want.size()); ++i)
                    pass &= i % 7 ? near(events[i], want[i]) : events[i] == want[i];
            } else if (mode == 1) {
                OrientationState o;
                SplineOrientationState s;
                Vec3 p, proposed, base, target, wr, wf, wu, wp;
                double dt;
                float bank, wa, wt, wtilt, offset0, offset1;
                in >> dt >> o.flags0 >> o.right >> o.forward >> o.up >> p >> proposed >> s.lookAhead >>
                    s.tubeAngle >> s.pitchRate >> s.turnTarget >> o.manualTilt >> o.turnRate >> bank >>
                    o.tiltAngle >> base >> target >> wa >> wt >> wr >> wf >> wu >> wp >> wtilt >> offset0 >>
                    offset1;
                std::vector<float> offsets;
                updateOriginalSplineOrientation(o, s, p, proposed, bank, dt, [&](float a) {
                    offsets.push_back(a);
                    return offsets.size() == 1 ? base : target;
                });
                pass = offsets.size() == 2;
                pass &= near(s.lookAhead, wa) & near(s.tubeAngle, wt) & vec(o.right, wr) &
                        vec(o.forward, wf) & vec(o.up, wu) & vec(p, wp) & near(o.tiltAngle, wtilt);
                if (offsets.size() == 2)
                    pass &= offsets[0] == offset0 && offsets[1] == offset1;
                if (!pass && failed < 10)
                    std::cerr << "basis right=" << o.right.x << ',' << o.right.y << ',' << o.right.z
                              << " expected=" << wr.x << ',' << wr.y << ',' << wr.z
                              << " ahead=" << s.lookAhead << '/' << wa << " tube=" << s.tubeAngle << '/' << wt
                              << '\n';
            } else
                throw std::runtime_error("Bad special-motion mode");
            if (!in)
                throw std::runtime_error("Truncated special-motion fixture");
            if (!pass && failed++ < 10)
                std::cerr << "case=" << count << " mode=" << mode << '\n';
            ++count;
        }
        std::cout << "Special-motion maximum normalized error=" << maximum << '\n';
        if (count != 10000 || failed)
            throw std::runtime_error(std::to_string(failed) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 5000 original wall-contact sequences and 5000 spline-orientation cases; "
                     "local/AI/LOD paths, banking, zero-G, look-ahead and local rotations\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
