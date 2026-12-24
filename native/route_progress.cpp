// SPDX-License-Identifier: AGPL-3.0-or-later
// Original route graph processing 0x47ee20, 0x47f060, 0x47f470 and 0x47f810.
#include "route.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
void forEachRouteSegment(const Route &r, const std::function<void(const RouteCursor &)> &visit,
                         bool ordered) {
    auto c = initRoute(r);
    auto node = [&](int i) {
        c.nodes[0] = i;
        c.branchFlags = 0;
        const auto &p = r.points.at(i);
        for (int a = 0; a < p.nextCount; ++a) {
            c.nodes[1] = p.next[a];
            c.branchFlags = (c.branchFlags & ~1) | a;
            if (r.type == 1) {
                visit(c);
                continue;
            }
            const auto &q = r.points.at(c.nodes[1]);
            for (int b = 0; b < q.nextCount; ++b) {
                c.nodes[2] = q.next[b];
                c.branchFlags = (c.branchFlags & ~2) | (b << 1);
                if (c.nodes[2] == c.nodes[0])
                    continue;
                const auto &s = r.points.at(c.nodes[2]);
                for (int d = 0; d < s.nextCount; ++d) {
                    c.nodes[3] = s.next[d];
                    c.branchFlags = (c.branchFlags & ~4) | (d << 2);
                    if (c.nodes[3] != c.nodes[1])
                        visit(c);
                }
            }
        }
    };
    if (ordered) {
        for (size_t band = 0; band < r.points.size(); ++band)
            for (size_t i = 0; i < r.points.size(); ++i)
                if (r.points[i].progress == int(band))
                    node(int(i));
    } else
        for (size_t i = 0; i < r.points.size(); ++i)
            node(int(i));
}
RouteProgress buildRouteProgress(const Route &r) {
    if (r.points.empty() || r.segments < r.points.size() || r.segments >= 251)
        throw std::runtime_error("Unsupported route progress size");
    RouteProgress table;
    table.entries.resize(r.segments);
    table.finishNode = r.points[0].previousCount ? -1 : -2;
    int order = 0;
    auto entry = [&](int i) -> RouteProgressEntry & {
        if (i < 0 || size_t(i) >= table.entries.size())
            throw std::runtime_error("Route progress mapping out of bounds");
        return table.entries[i];
    };
    auto distance = [](Vec3 a, Vec3 b) {
        double x = double(b.x) - a.x, y = double(b.y) - a.y, z = double(b.z) - a.z;
        return std::sqrt((x * x + y * y) + z * z);
    };
    forEachRouteSegment(
        r,
        [&](const RouteCursor &initial) {
            int first = routeControlPoint(r, initial, 0);
            if (entry(first).start > 0)
                return;
            bool main = initial.branchFlags == 0;
            float base = main ? 0 : entry(initial.nodes[0]).start;
            entry(first).start = base;
            auto c = initial;
            c.t = 0;
            Vec3 previous = evaluateRoutePose(r, c, 0).position;
            float length = 0, end = 0;
            int last = -1, count = 0;
            for (;;) {
                if (++count > int(r.segments) * 2 + 2)
                    throw std::runtime_error("Route trace failed to terminate");
                float offset = 0;
                for (int sample = 1; sample < 100; ++sample) {
                    offset += .01f;
                    auto p = routePoseAtOffset(r, c, offset).position;
                    length = float(double(length) + distance(previous, p));
                    previous = p;
                }
                c.t = 1;
                auto pose = evaluateRoutePose(r, c, 0);
                int next = routeControlPoint(r, c, 0);
                if (next == last) {
                    end = 1;
                    table.finishNode = table.finishNode == -2 ? next : -3;
                    break;
                }
                length = float(double(length) + distance(previous, pose.position));
                previous = pose.position;
                if (entry(next).start >= 0) {
                    end = entry(next).start;
                    break;
                }
                c.t = 0;
                entry(next).start = length;
                last = next;
            }
            if (end == 0)
                end = 1;
            if (!std::isfinite(length) || length <= 0)
                throw std::runtime_error("Zero length route trace");
            if (main)
                table.length = length;
            c = initial;
            int previousId = -1;
            for (int i = 0; i < count; ++i) {
                int id = routeControlPoint(r, c, 0);
                auto &e = entry(id);
                e.order = order;
                float t = float((double(e.start) - base) / length);
                e.start = float(double(t) * end + (1.0 - double(t)) * base);
                if (i)
                    entry(previousId).span = e.start - entry(previousId).start;
                c.t = 1;
                evaluateRoutePose(r, c, 0);
                c.t = 0;
                previousId = id;
            }
            entry(previousId).span = end - entry(previousId).start;
            ++order;
        },
        true);
    return table;
}
float routeLapProgress(const Route &r, const RouteCursor &c, const RouteProgress &table) {
    const auto &p = table.entries.at(routeControlPoint(r, c, 0));
    float result = float(double(c.t) * p.span + p.start);
    return table.finishNode < 0 ? (result >= 1 ? .9999f : result) : std::min(result, 1.f);
}
} // namespace rq
