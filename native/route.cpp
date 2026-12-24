// SPDX-License-Identifier: AGPL-3.0-or-later
// Original spline routines 0x44e660..0x44eef0; checked against the installed executable.
#include "route.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
const RoutePoint &point(const Route &r, int index) {
    if (index < 0 || size_t(index) >= r.points.size())
        throw std::runtime_error("Route node out of bounds");
    return r.points[index];
}
constexpr float matrices[2][3][16] = {
    {{-1.f / 6, .5f, -.5f, 1.f / 6, .5f, -1, .5f, 0, -.5f, 0, .5f, 0, 1.f / 6, 2.f / 3, 1.f / 6, 0},
     {0, 0, 0, 0, -.5f, 1.5f, -1.5f, .5f, 1, -2, 1, 0, -.5f, 0, .5f, 0},
     {0, 0, 0, 0, 0, 0, 0, 0, -1, 3, -3, 1, 1, -2, 1, 0}},
    {{-1, 3, -3, 1, 3, -6, 3, 0, -3, 3, 0, 0, 1, 0, 0, 0},
     {0, 0, 0, 0, -3, 9, -9, 3, 6, -12, 6, 0, -3, 3, 0, 0},
     {0, 0, 0, 0, 0, 0, 0, 0, -6, 18, -18, 6, 6, -12, 6, 0}}};
std::array<float, 4> basis(unsigned type, int derivative, float t) {
    const auto &m = matrices[type == 0 ? 0 : 1][derivative];
    // Retail spills t² but retains its extended value while forming t³.
    float square = t * t, cube = float(double(t) * t * t);
    std::array<float, 4> b;
    for (int i = 0; i < 4; ++i)
        b[i] = float(((double(m[i]) * cube + double(m[i + 4]) * square) + double(m[i + 8]) * t) + m[i + 12]);
    return b;
}
Vec3 blend(Vec3 a, Vec3 b, Vec3 c, Vec3 d, const std::array<float, 4> &w) {
    return {float(((double(a.x) * w[0] + double(c.x) * w[2]) + double(b.x) * w[1]) + double(d.x) * w[3]),
            float(((double(b.y) * w[1] + double(c.y) * w[2]) + double(a.y) * w[0]) + double(d.y) * w[3]),
            float(((double(b.z) * w[1] + double(c.z) * w[2]) + double(a.z) * w[0]) + double(d.z) * w[3])};
}
Vec3 routeNormalize(Vec3 a) {
    double n = std::sqrt((double(a.x) * a.x + double(a.y) * a.y) + double(a.z) * a.z);
    return n >= .0001f ? Vec3{float(a.x / n), float(a.y / n), float(a.z / n)} : a;
}
} // namespace
void interpolateRoute(const Route &r, const std::array<int, 4> &nodes, float t, unsigned mask,
                      RouteSample &out) {
    if (!std::isfinite(t))
        throw std::runtime_error("Non-finite route parameter");
    const auto &a = point(r, nodes[0]), &b = point(r, nodes[1]);
    Vec3 p0 = a.position, p1 = a.handleOut, p2 = b.handleIn, p3 = b.position;
    if (r.type == 0) {
        p1 = b.position;
        p2 = point(r, nodes[2]).position;
        p3 = point(r, nodes[3]).position;
    }
    auto w = basis(r.type, 0, t);
    if (mask & 1)
        out.position = blend(p0, p1, p2, p3, w);
    if (mask & 8) {
        if (r.type == 1)
            out.up = {0, 0, 1};
        else {
            Vec3 u0 = a.up, u1 = b.up, u2 = point(r, nodes[2]).up, u3 = point(r, nodes[3]).up;
            out.up = {float(((double(u3.x) * w[3] + double(u0.x) * w[0]) + double(u2.x) * w[2]) +
                            double(u1.x) * w[1]),
                      float(((double(u1.y) * w[1] + double(u2.y) * w[2]) + double(u0.y) * w[0]) +
                            double(u3.y) * w[3]),
                      float(((double(u3.z) * w[3] + double(u1.z) * w[1]) + double(u2.z) * w[2]) +
                            double(u0.z) * w[0])};
        }
    }
    if (mask & 2)
        out.tangent = blend(p0, p1, p2, p3, basis(r.type, 1, t));
    if (mask & 4)
        out.normal = blend(p0, p1, p2, p3, basis(r.type, 2, t));
}
void seekRoute(const Route &r, RouteCursor &c, int node) {
    const auto &p = point(r, node);
    c.nodes.fill(node);
    if (p.nextCount) {
        c.nodes[1] = p.next[0];
        const auto &next = point(r, c.nodes[1]);
        if (r.type == 0 && next.nextCount) {
            c.nodes[2] = next.next[0];
            const auto &far = point(r, c.nodes[2]);
            if (far.nextCount)
                c.nodes[3] = far.next[0];
        }
    }
}
RouteCursor initRoute(const Route &r) {
    RouteCursor c;
    seekRoute(r, c, 0);
    return c;
}
void stepRoute(const Route &r, RouteCursor &c, bool forward) {
    if (c.branchSelector < 0)
        throw std::runtime_error("Negative route branch selector");
    int selected = -1;
    if (forward) {
        c.start = 0;
        if (!c.end) {
            const auto &lead = point(r, c.nodes[r.type == 0 ? 3 : 1]);
            if (!lead.nextCount) {
                c.end = 1;
                c.t = 1;
            } else {
                if (lead.nextCount > 2)
                    throw std::runtime_error("Invalid forward route links");
                int branch = c.branchSelector % lead.nextCount;
                selected = lead.next[branch];
                point(r, selected);
                c.branchFlags = (c.branchFlags >> 1) | (r.type == 0 ? branch << 2 : branch);
            }
        }
        if (!c.end) {
            c.nodes[0] = c.nodes[1];
            if (r.type != 0)
                c.nodes[1] = selected;
            else {
                c.nodes[1] = c.nodes[2];
                c.nodes[2] = c.nodes[3];
                c.nodes[3] = selected;
            }
        }
    } else {
        c.end = 0;
        if (!c.start) {
            int tail = c.nodes[0];
            const auto &p = point(r, tail);
            if (!p.previousCount) {
                c.start = 1;
                c.t = 0;
            } else {
                if (p.previousCount > 4)
                    throw std::runtime_error("Invalid backward route links");
                selected = p.previous[c.branchSelector % p.previousCount];
                c.branchFlags = r.type == 0 ? (c.branchFlags & 3) << 1 : 0;
                if (tail != point(r, selected).next[0])
                    c.branchFlags |= 1;
            }
        }
        if (!c.start) {
            if (r.type == 0) {
                c.nodes[3] = c.nodes[2];
                c.nodes[2] = c.nodes[1];
            }
            c.nodes[1] = c.nodes[0];
            c.nodes[0] = selected;
        }
    }
}
RouteSample evaluateRoute(const Route &r, RouteCursor &c, double dt) {
    if (!std::isfinite(dt) || !std::isfinite(c.t) || !std::isfinite(c.velocity))
        throw std::runtime_error("Invalid route time");
    if ((c.velocity > 0 && !c.end) || (c.velocity < 0 && !c.start)) {
        // The executable multiplies the double delta time without a float spill.
        double step = double(c.velocity) * dt;
        c.t = float(c.t + step);
        if (step < 0)
            c.end = 0;
        else if (step > 0)
            c.start = 0;
    }
    if (!std::isfinite(c.t) || std::abs(c.t) > 100000)
        throw std::runtime_error("Route advance limit");
    while (c.t >= 1 && !c.end) {
        c.t -= 1;
        stepRoute(r, c, true);
    }
    while (c.t < 0 && !c.start) {
        c.t += 1;
        stepRoute(r, c, false);
    }
    c.t = std::clamp(c.t, 0.f, 1.f);
    RouteSample sample;
    interpolateRoute(r, c.nodes, c.t, 11, sample);
    c.tangentLength = length(sample.tangent);
    return sample;
}
RoutePose evaluateRoutePose(const Route &r, RouteCursor &c, double dt) {
    auto sample = evaluateRoute(r, c, dt);
    if (length(sample.tangent) < .0001f)
        interpolateRoute(r, c.nodes, c.t >= .5f ? .999f : .001f, 2, sample);
    RoutePose pose;
    auto right = cross(sample.tangent, sample.up);
    auto up = cross(right, sample.tangent);
    pose.right = routeNormalize(right);
    pose.up = routeNormalize(up);
    pose.forward = routeNormalize(sample.tangent);
    pose.position = sample.position;
    return pose;
}
RoutePose routePoseAtOffset(const Route &r, const RouteCursor &c, float offset) {
    auto copy = c;
    copy.t += offset;
    copy.velocity = 0;
    return evaluateRoutePose(r, copy, 0);
}
bool seekRouteProgress(const Route &r, RouteCursor &c, int progress) {
    if (progress < 0)
        throw std::runtime_error("Negative route progress");
    int band = progress / 10, node = band, flags = 0;
    if (size_t(band) >= r.points.size()) {
        node = -1;
        for (size_t i = 0; i < r.points.size() && node < 0; ++i)
            for (int j = 0; j < 8; ++j)
                if (r.points[i].branches[j] == band) {
                    node = int(i);
                    flags = j;
                    break;
                }
        if (node < 0)
            return false;
    }
    auto copy = c;
    copy.nodes[0] = node;
    for (int level = 1; level < (r.type == 1 ? 2 : 4); ++level) {
        const auto &p = point(r, copy.nodes[level - 1]);
        int branch = (flags >> (level - 1)) & 1;
        if (branch >= p.nextCount)
            throw std::runtime_error("Progress refers to absent route branch");
        copy.nodes[level] = p.next[branch];
        point(r, copy.nodes[level]);
    }
    copy.branchFlags = flags;
    copy.t = float((double(float(progress)) - double(float(band)) * 10.f) * .1f);
    c = copy;
    return true;
}
int routeControlPoint(const Route &r, const RouteCursor &c, int level) {
    if (level < 0 || level > 3 || c.branchFlags < 0 || c.branchFlags > 7)
        throw std::runtime_error("Invalid route control point");
    const auto &p = point(r, c.nodes[level]);
    return c.branchFlags == 0 ? c.nodes[level] : p.branches[c.branchFlags >> level];
}
bool projectRoutePoint(const Route &r, RouteCursor &cursor, Vec3 target, unsigned maxSteps) {
    if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z) || maxSteps > 4096)
        throw std::runtime_error("Invalid route projection");
    if (!maxSteps)
        return false;
    auto c = cursor;
    auto pose = evaluateRoutePose(r, c, 0);
    unsigned steps = 0;
    auto advance = [&](float amount) {
        if (++steps > maxSteps)
            return false;
        c.t += amount;
        pose = evaluateRoutePose(r, c, 0);
        return true;
    };
    auto plane = [&] {
        return (double(pose.position.z) * pose.forward.z + double(pose.position.y) * pose.forward.y) +
               double(pose.position.x) * pose.forward.x;
    };
    auto projected = [&] {
        return (double(pose.forward.x) * target.x + double(pose.forward.y) * target.y) +
               double(pose.forward.z) * target.z;
    };
    bool moved = false;
    while (plane() < projected()) {
        float previous = c.t;
        if (!advance(.01f))
            return false;
        moved = true;
        if (previous == c.t)
            break;
    }
    if (!moved) {
        if (!advance(-.01f))
            return false;
        while (projected() < plane()) {
            float previous = c.t;
            if (!advance(-.01f))
                return false;
            if (previous == c.t)
                break;
        }
        if (!advance(.01f))
            return false;
    }
    cursor = c;
    return true;
}
RouteAdvance advanceRaceRoute(const Route &r, RouteCursor &cursor, Vec3 position, Vec3 previous, double dt,
                              unsigned maxSteps) {
    if (!std::isfinite(dt) || dt < 0 || maxSteps > 4096 || !std::isfinite(length(position)) ||
        !std::isfinite(length(previous)))
        throw std::runtime_error("Invalid race route advance");
    RouteAdvance result;
    if (!maxSteps)
        return result;
    auto c = cursor;
    int node = c.nodes[0];
    auto pose = evaluateRoutePose(r, c, dt);
    unsigned steps = 0;
    auto advance = [&](float amount) {
        if (++steps > maxSteps)
            return false;
        c.t += amount;
        pose = evaluateRoutePose(r, c, dt);
        return true;
    };
    auto projected = [&](Vec3 v) {
        return (double(pose.forward.x) * v.x + double(pose.forward.y) * v.y) + double(pose.forward.z) * v.z;
    };
    auto plane = [&] {
        return (double(pose.position.z) * pose.forward.z + double(pose.position.y) * pose.forward.y) +
               double(pose.position.x) * pose.forward.x;
    };
    for (;;) {
        float now = float(projected(position)), at = float(plane()), before = float(projected(previous));
        if (!(at < now))
            break;
        bool end = c.end != 0;
        if (!end && !advance(.01f))
            return {};
        if (end || c.nodes[0] != node) {
            if (end || c.nodes[0] == 0) {
                float difference = now - before;
                result.crossingTime = difference >= .01f ? float((double(at) - before) * dt / difference) : 0;
            }
            node = c.nodes[0];
        }
        result.forward = true;
        if (end)
            break;
    }
    if (!result.forward && !c.start) {
        if (!advance(-.01f))
            return {};
        while (projected(position) < plane()) {
            bool start = c.start != 0;
            if (!start && !advance(-.01f))
                return {};
            result.backward = true;
            if (start)
                break;
        }
        if (!c.start && !advance(.01f))
            return {};
    }
    cursor = c;
    result.complete = true;
    return result;
}
} // namespace rq
