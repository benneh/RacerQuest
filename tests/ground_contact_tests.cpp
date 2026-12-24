// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ground_contact.hpp"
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
            throw std::runtime_error("ground_contact_tests executable fixture");
        std::ifstream in(argv[2]);
        int count = 0, failures = 0;
        double maximum = 0;
        auto near = [&](double a, double b) {
            double error = std::abs(a - b) / std::max(1., std::abs(b));
            maximum = std::max(maximum, error);
            return std::isfinite(a) && error < 2e-6;
        };
        auto vec = [&](Vec3 a, Vec3 b) { return near(a.x, b.x) & near(a.y, b.y) & near(a.z, b.z); };
        for (;;) {
            MotionState m;
            GroundContactState c;
            HoverPads pads;
            if (!(in >> m.speed.flags0))
                break;
            Vec3 pos, prev, rayNormal, gravityDelta, blockDelta, scrapeDelta;
            float rayDistance, rayZ, splineZ, padDistance;
            uint32_t rayMask, gravityMask0, gravityMask1;
            in >> m.speed.flags1 >> m.lodDistance >> m.speed.throttle >> pos >> prev >> c.normal >>
                m.wallPushback >> c.groundZ >> c.terrain >> c.splineTerrain >> rayNormal >> rayDistance >>
                rayZ >> rayMask >> gravityDelta >> gravityMask0 >> gravityMask1 >> blockDelta >>
                scrapeDelta >> splineZ >> padDistance;
            for (auto &pad : pads.transforms)
                in >> pad.m[14];
            uint32_t flags0, flags1, terrain;
            Vec3 wantPos, wantNormal, wantStored;
            float wantZ, wantDistance;
            std::array<float, 4> wantPads;
            in >> flags0 >> flags1 >> wantPos >> wantNormal >> wantStored >> wantZ >> terrain >> wantDistance;
            for (auto &v : wantPads)
                in >> v;
            unsigned length;
            in >> length;
            if (!in || length > 90 || length % 10)
                throw std::runtime_error("Invalid ground-contact fixture");
            std::vector<double> events, expected(length);
            for (auto &v : expected)
                in >> v;
            if (!in)
                throw std::runtime_error("Truncated ground-contact fixture");
            auto event = [&](int id, Vec3 p = {}, float distance = 0, Vec3 n = {}) {
                events.insert(events.end(), {double(id), double(m.speed.flags0), double(m.speed.flags1), p.x,
                                             p.y, p.z, distance, n.x, n.y, n.z});
            };
            GroundContactHooks h;
            h.raycast = [&](Vec3 p, Vec3 &n) {
                event(1, p);
                n = rayNormal;
                m.speed.flags1 ^= rayMask;
                c.groundZ = rayZ;
                c.terrain = 111;
                return rayDistance;
            };
            h.slope = [&](bool magnet, Vec3 p, float distance, Vec3 n) {
                event(magnet ? 3 : 2, p, distance, n);
            };
            h.gravity = [&](Vec3 &p, float distance) {
                event(4, p, distance);
                p = p + gravityDelta;
                m.speed.flags0 ^= gravityMask0;
                m.speed.flags1 ^= gravityMask1;
            };
            h.splineHeight = [&] {
                event(5);
                return splineZ;
            };
            h.blockMove = [&](Vec3 &p, Vec3 before) {
                event(6, p, 0, before);
                p = before + blockDelta;
            };
            h.scrapeMove = [&](Vec3 &p, Vec3 before) {
                event(7, p, 0, before);
                p = p + scrapeDelta;
            };
            h.wallCollision = [&](Vec3 correction, Vec3 n) { event(8, correction, 0, n); };
            h.hoverPads = [&](Vec3 p, float distance, Vec3 n) {
                event(9, p, distance, n);
                return padDistance;
            };
            Vec3 normal = updateOriginalGroundContact(m, c, pads, pos, prev, h);
            bool pass = m.speed.flags0 == flags0 && m.speed.flags1 == flags1 && c.terrain == terrain;
            pass &= vec(pos, wantPos) & vec(normal, wantNormal) & vec(c.normal, wantStored) &
                    near(c.groundZ, wantZ) & near(m.speed.groundDistance, wantDistance);
            for (int i = 0; i < 4; ++i)
                pass &= near(pads.transforms[i].m[14], wantPads[i]);
            pass &= events.size() == expected.size();
            for (unsigned i = 0; i < std::min(events.size(), expected.size()); ++i)
                pass &= i % 10 < 3 ? events[i] == expected[i] : near(events[i], expected[i]);
            if (!pass && failures++ < 10)
                std::cerr << "case=" << count << " flags=" << m.speed.flags0 << '/' << flags0 << ','
                          << m.speed.flags1 << '/' << flags1 << " events=" << events.size() << '/'
                          << expected.size() << " distance=" << m.speed.groundDistance << '/' << wantDistance
                          << '\n';
            ++count;
        }
        std::cout << "Ground contact maximum normalized error=" << maximum << '\n';
        if (failures || count != 5000)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(count));
        std::cout << "PASS: 5000 original ground-contact sequences; child order/arguments, cached planes, "
                     "magnetic normals, slope/gravity gates, AI/local collisions and LOD paths\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
