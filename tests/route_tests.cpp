// SPDX-License-Identifier: AGPL-3.0-or-later
#include "racer_data.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void readCursor(std::istream &in, RouteCursor &c) {
    in >> c.velocity >> c.t >> c.tangentLength;
    for (auto &n : c.nodes)
        in >> n;
    in >> c.end >> c.start >> c.branchSelector >> c.branchFlags;
}
template <class F> void rejects(F f) {
    try {
        f();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Malformed route accepted");
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("route_tests <exe-unused> <fixture>");
        std::ifstream in(argv[2]);
        int routes = 0, total = 0, failures = 0;
        in >> routes;
        if (routes != 28)
            throw std::runtime_error("Invalid route fixture count");
        float largest = 0;
        // A budget exhausted after real work must not commit a partial cursor.
        Route straight;
        straight.points.resize(3);
        for (int i = 0; i < 3; ++i) {
            auto &p = straight.points[i];
            p.position = {0, float(i * 10), 0};
            p.handleIn = {0, float(i * 10) - 10.f / 3, 0};
            p.handleOut = {0, float(i * 10) + 10.f / 3, 0};
            if (i < 2) {
                p.nextCount = 1;
                p.next[0] = i + 1;
            }
            if (i) {
                p.previousCount = 1;
                p.previous[0] = i - 1;
            }
        }
        auto limited = initRoute(straight);
        limited.t = .5f;
        limited.tangentLength = 7.25f;
        auto original = limited;
        if (projectRoutePoint(straight, limited, {0, 18, 0}, 1) || limited.nodes != original.nodes ||
            limited.t != original.t || limited.tangentLength != original.tangentLength ||
            limited.end != original.end || limited.start != original.start)
            throw std::runtime_error("Exhausted projection committed partial state");
        if (!projectRoutePoint(straight, limited, {0, 18, 0}) || limited.nodes[0] != 1 || limited.t < .79f ||
            limited.t > .82f)
            throw std::runtime_error("Cross-segment projection failed");
        rejects([&] { seekRouteProgress(straight, limited, -1); });
        rejects([&] { routeControlPoint(straight, limited, 4); });
        for (int ri = 0; ri < routes; ++ri) {
            std::string hex;
            int cases;
            in >> hex >> cases;
            Bytes data;
            for (size_t i = 0; i < hex.size(); i += 2)
                data.data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
            auto route = parseRoute(data);
            rejects([&] { parseRoute(Bytes{}); });
            auto bad = data;
            bad.data.pop_back();
            rejects([&] { parseRoute(bad); });
            bad = data;
            bad.data[16] = 0;
            bad.data[17] = 3;
            rejects([&] { parseRoute(bad); });
            bad = data;
            bad.data[18] = 0;
            bad.data[19] = 5;
            rejects([&] { parseRoute(bad); });
            bad = data;
            bad.data[16] = 0;
            bad.data[17] = 1;
            bad.data[20] = 0x7f;
            bad.data[21] = 0xff;
            rejects([&] { parseRoute(bad); });
            bad = data;
            bad.data[32] = 0x7f;
            bad.data[33] = 0x80;
            bad.data[34] = bad.data[35] = 0;
            rejects([&] { parseRoute(bad); });
            for (int j = 0; j < cases; ++j) {
                int mode, node, mask, forward;
                double dt;
                float offset;
                Vec3 target;
                in >> mode >> node >> dt >> offset >> mask >> forward >> target.x >> target.y >> target.z;
                RouteCursor c, expected;
                readCursor(in, c);
                readCursor(in, expected);
                std::array<float, 12> want, actual;
                actual.fill(37.5f);
                for (auto &v : want)
                    in >> v;
                std::array<int, 4> control;
                for (auto &v : control)
                    in >> v;
                if (!in)
                    throw std::runtime_error("Truncated route fixture");
                RouteSample sample;
                sample.position = sample.tangent = sample.normal = sample.up = {37.5f, 37.5f, 37.5f};
                if (mode == 0)
                    interpolateRoute(route, c.nodes, c.t, mask, sample);
                else if (mode == 1)
                    seekRoute(route, c, node);
                else if (mode == 2)
                    stepRoute(route, c, forward);
                else if (mode == 3) {
                    auto s = evaluateRoute(route, c, dt);
                    sample.position = s.position;
                    sample.tangent = s.tangent;
                    sample.up = s.up;
                } else if (mode == 4 || mode == 5) {
                    auto pose =
                        mode == 4 ? evaluateRoutePose(route, c, dt) : routePoseAtOffset(route, c, offset);
                    actual = {pose.right.x,   pose.right.y,    pose.right.z,    pose.forward.x,
                              pose.forward.y, pose.forward.z,  pose.up.x,       pose.up.y,
                              pose.up.z,      pose.position.x, pose.position.y, pose.position.z};
                } else if (mode == 6) {
                    auto saved = c;
                    if (projectRoutePoint(route, c, target, 0) || c.nodes != saved.nodes || c.t != saved.t)
                        throw std::runtime_error("Projection budget changed cursor");
                    if (!projectRoutePoint(route, c, target))
                        throw std::runtime_error("Projection exhausted budget");
                } else if (mode == 7)
                    seekRouteProgress(route, c, node);
                if (mode == 0 || mode == 3)
                    actual = {sample.position.x, sample.position.y, sample.position.z, sample.tangent.x,
                              sample.tangent.y,  sample.tangent.z,  sample.normal.x,   sample.normal.y,
                              sample.normal.z,   sample.up.x,       sample.up.y,       sample.up.z};
                auto near = [](float a, float b) {
                    return std::isfinite(a) && std::abs(a - b) <= .00002f + std::abs(b) * .000002f;
                };
                bool pass = c.nodes == expected.nodes && c.end == expected.end && c.start == expected.start &&
                            c.branchSelector == expected.branchSelector &&
                            c.branchFlags == expected.branchFlags && near(c.velocity, expected.velocity) &&
                            near(c.t, expected.t) && near(c.tangentLength, expected.tangentLength);
                for (int k = 0; k < 4; ++k)
                    pass &= routeControlPoint(route, c, k) == control[k];
                for (int k = 0; k < 12; ++k) {
                    pass &= near(actual[k], want[k]);
                    largest = std::max(largest, std::abs(actual[k] - want[k]));
                }
                ++total;
                if (!pass && failures++ < 15) {
                    std::cerr << "Mismatch route=" << ri << " case=" << j << " mode=" << mode << " t=" << c.t
                              << '/' << expected.t << " length=" << c.tangentLength << '/'
                              << expected.tangentLength << '\n';
                    for (int k = 0; k < 12; ++k)
                        if (!near(actual[k], want[k]))
                            std::cerr << " component " << k << ": " << actual[k] << '/' << want[k] << '\n';
                }
            }
        }
        if (total != 5600 || failures)
            throw std::runtime_error(std::to_string(failures) + " mismatches / " + std::to_string(total));
        std::cout << "PASS: 5600 original route cases, 25 tracks, all spline types, branches, ends, poses "
                     "and offsets, point projection and progress lookup; malformed route checks; max "
                     "absolute component error="
                  << largest << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
