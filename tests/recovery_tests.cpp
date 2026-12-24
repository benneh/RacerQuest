// SPDX-License-Identifier: AGPL-3.0-or-later
#include "racer_data.hpp"
#include "recovery.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void readCursor(std::istream &in, RouteCursor &c) {
    in >> c.velocity >> c.t >> c.tangentLength;
    for (auto &n : c.nodes)
        in >> n;
    in >> c.end >> c.start >> c.branchSelector >> c.branchFlags;
}
void readPose(std::istream &in, RoutePose &p) {
    for (auto v : {&p.right, &p.forward, &p.up, &p.position})
        in >> v->x >> v->y >> v->z;
}
struct States {
    MotionState m;
    GravityState g;
    OrientationState o;
    WallState w;
    HeatState h;
    EngineDamageState d;
    BoostChargeState b;
    float speed = 0, turn = 0, tilt = 0;
    std::vector<float *> fields() {
        std::vector<float *> f = {&m.speed.throttle,          &m.speed.accelThrust,
                                  &m.speed.boostValue,        &m.speed.groundDistance,
                                  &m.speed.speedMultiplier,   &m.speed.surfaceSpeedFactor,
                                  &m.speed.surfaceSpeedBonus, &m.speed.pitch};
        for (auto v : {&m.traction.velocity, &m.slopeVelocity, &m.collisionVelocity, &m.opponentVelocity,
                       &m.wallPushback}) {
            f.push_back(&v->x);
            f.push_back(&v->y);
            f.push_back(&v->z);
        }
        for (auto v : {&m.traction.surfaceGripFactor,
                       &m.traction.slide,
                       &m.traction.paceMultiplier,
                       &g.gravityScale,
                       &g.worldDown.x,
                       &g.worldDown.y,
                       &g.worldDown.z,
                       &g.fallStep,
                       &g.fallVelocity,
                       &g.fallTimer,
                       &w.turnModifier,
                       &w.hitCooldown,
                       &h.temperature,
                       &h.manualTilt,
                       &speed,
                       &turn,
                       &tilt,
                       &o.tiltTarget,
                       &o.tiltAngle,
                       &b.timer,
                       &d.repairTimer,
                       &d.warningTimer,
                       &d.totalDamage,
                       &d.hitFlashTimer,
                       &d.vehicleBumpTimer})
            f.push_back(v);
        for (auto &v : d.damage)
            f.push_back(&v);
        for (auto &v : d.worstDamage)
            f.push_back(&v);
        return f;
    }
};
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("recovery_tests <exe-unused> <fixture>");
        std::ifstream in(argv[2]);
        int tracks;
        in >> tracks;
        if (tracks != 25)
            throw std::runtime_error("Bad recovery fixture");
        int total = 0, failures = 0;
        float maxBasis = 0;
        for (int track = 0; track < tracks; ++track) {
            std::string hex;
            int cases;
            in >> hex >> cases;
            Bytes data;
            for (size_t i = 0; i < hex.size(); i += 2)
                data.data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
            auto route = parseRoute(data);
            for (int i = 0; i < cases; ++i) {
                int mode, live, n;
                float offset;
                in >> mode >> live >> offset >> n;
                std::vector<int> pattern(n);
                for (auto &v : pattern)
                    in >> v;
                in >> n;
                std::vector<int> calls(n);
                for (auto &v : calls)
                    in >> v;
                RouteCursor c, expected;
                RoutePose pose, wantPose;
                readCursor(in, c);
                readPose(in, pose);
                States s;
                in >> s.m.speed.flags0 >> s.m.speed.flags1;
                for (auto p : s.fields())
                    in >> *p;
                for (auto &v : s.h.engineStatus)
                    in >> v;
                readCursor(in, expected);
                readPose(in, wantPose);
                uint32_t flags0, flags1;
                in >> flags0 >> flags1;
                std::vector<float> want(s.fields().size());
                for (auto &v : want)
                    in >> v;
                std::array<uint32_t, 6> status;
                for (auto &v : status)
                    in >> v;
                if (!in)
                    throw std::runtime_error("Truncated recovery fixture");
                bool pass = true;
                std::vector<int> actualCalls;
                if (mode == 0) {
                    pass = findOriginalRecoveryPosition(
                        route, c, pose, live, [&](const RouteCursor &, const RoutePose &, bool ray) {
                            int result = pattern[std::min(actualCalls.size(), pattern.size() - 1)];
                            actualCalls.push_back(ray);
                            return result == 1;
                        });
                    pass &= actualCalls == calls;
                } else if (mode == 1) {
                    pose = originalResetPose(routePoseAtOffset(route, c, offset));
                    resetOriginalMovement(s.m, s.g, s.o, s.w, s.h, s.speed, s.turn, s.tilt, pose);
                } else {
                    repairOriginalRecoveryDamage(s.h, s.d);
                    // The separately isolated HandleDeathSnap wrapper clears these on expiry.
                    s.m.speed.accelThrust = 0;
                    s.m.speed.flags0 &= ~0x810u;
                }
                pass &= c.nodes == expected.nodes && c.end == expected.end && c.start == expected.start &&
                        c.branchFlags == expected.branchFlags && std::abs(c.t - expected.t) < 1e-6f &&
                        s.m.speed.flags0 == flags0 && s.m.speed.flags1 == flags1 &&
                        s.h.engineStatus == status;
                auto fields = s.fields();
                for (size_t j = 0; j < fields.size(); ++j)
                    if (std::abs(*fields[j] - want[j]) > .00001f) {
                        pass = false;
                        if (failures < 10)
                            std::cerr << " field " << j << ": " << *fields[j] << '/' << want[j] << '\n';
                    }
                float error =
                    std::max({length(pose.right - wantPose.right), length(pose.forward - wantPose.forward),
                              length(pose.up - wantPose.up)});
                maxBasis = std::max(maxBasis, error);
                pass &= error < .0002f && length(pose.position - wantPose.position) < .01f;
                if (!pass && failures++ < 12)
                    std::cerr << "Recovery track=" << track << " case=" << i << " mode=" << mode
                              << " calls=" << actualCalls.size() << '/' << calls.size() << " t=" << c.t << '/'
                              << expected.t << " basis=" << error << '\n';
                ++total;
            }
        }
        if (failures || total != 2500)
            throw std::runtime_error(std::to_string(failures) + " recovery mismatches / " +
                                     std::to_string(total));
        std::cout << "PASS: 2500 original recovery search, movement reset and partial repair cases across 25 "
                     "routes; max basis error="
                  << maxBasis << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
