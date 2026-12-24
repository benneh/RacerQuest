// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>
namespace rq {
// Original game coordinates (Z up), retained without the render decoder's scale.
struct RoutePoint {
    uint16_t nextCount = 0, previousCount = 0;
    std::array<int, 2> next{-1, -1};
    std::array<int, 4> previous{-1, -1, -1, -1};
    Vec3 position, up{0, 0, 1}, handleIn, handleOut;
    int progress = 0;
    std::array<int, 8> branches{};
};
struct Route {
    unsigned type = 1, segments = 0;
    std::vector<RoutePoint> points;
};
struct RouteCursor {
    float velocity = 0, t = 0, tangentLength = 0;
    std::array<int, 4> nodes{};
    int end = 0, start = 0, branchSelector = 0, branchFlags = 0;
};
struct RouteSample {
    Vec3 position, tangent, normal, up;
};
struct RoutePose {
    Vec3 right, forward, up, position;
};
void interpolateRoute(const Route &route, const std::array<int, 4> &nodes, float t, unsigned mask,
                      RouteSample &out);
void seekRoute(const Route &route, RouteCursor &cursor, int node);
void stepRoute(const Route &route, RouteCursor &cursor, bool forward);
RouteCursor initRoute(const Route &route);
RouteSample evaluateRoute(const Route &route, RouteCursor &cursor, double dt);
RoutePose evaluateRoutePose(const Route &route, RouteCursor &cursor, double dt);
RoutePose routePoseAtOffset(const Route &route, const RouteCursor &cursor, float offset);
// Progress bands include alternate branches; absent bands leave the cursor unchanged.
bool seekRouteProgress(const Route &route, RouteCursor &cursor, int progress);
int routeControlPoint(const Route &route, const RouteCursor &cursor, int level);
// Retail tangent-plane march, bounded to protect the VR frame loop. On exhaustion
// returns false without changing the caller's cursor. Route velocity is not advanced.
bool projectRoutePoint(const Route &route, RouteCursor &cursor, Vec3 target, unsigned maxSteps = 256);
struct RouteProgressEntry {
    float start = -1, span = 0;
    int order = -1;
};
struct RouteProgress {
    std::vector<RouteProgressEntry> entries;
    float length = 0;
    int finishNode = -1;
};
// Post-load processing from the original executable; run on the asset worker.
void forEachRouteSegment(const Route &route, const std::function<void(const RouteCursor &)> &visit,
                         bool progressOrder = false);
RouteProgress buildRouteProgress(const Route &route);
float routeLapProgress(const Route &route, const RouteCursor &cursor, const RouteProgress &progress);
struct RouteAdvance {
    bool complete = false, forward = false, backward = false;
    float crossingTime = 0;
};
RouteAdvance advanceRaceRoute(const Route &route, RouteCursor &cursor, Vec3 position, Vec3 previous,
                              double dt, unsigned maxSteps = 256);
} // namespace rq
