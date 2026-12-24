// SPDX-License-Identifier: AGPL-3.0-or-later
#include "track_route.hpp"
#include "recovery.hpp"
namespace rq {
TrackRoute::TrackRoute(Route r, const CollisionWorld &world)
    : route(std::move(r)), progress(buildRouteProgress(route)) {
    sampleMeshes.resize(route.segments * 10 + 1);
    forEachRouteSegment(route, [&](const RouteCursor &seed) {
        for (float t = 0; t < 1; t += .1f) {
            auto c = seed;
            c.t = t;
            auto pose = evaluateRoutePose(route, c, 0);
            auto origin = gameToVR(pose.position);
            auto hit = world.raycast(origin, {0, -1, 0}, 50, true);
            if (!hit.hit)
                hit = world.raycast(origin, {0, 1, 0}, 50, true);
            int band = routeControlPoint(route, c, 0);
            int sample = int((double(band) + c.t) * 10.);
            sampleMeshes.at(sample) = hit.hit ? hit.meshId : 0;
            if (hit.hit && hit.meshId) {
                auto &binding = meshBindings[hit.meshId];
                binding.surfaceFlags = hit.surfaceFlags;
                binding.ambiguous |= (hit.behaviorFlags & 8) != 0;
                if (!binding.anchor)
                    binding.anchor = sample;
                else if (progress.entries.at(band).order != progress.entries.at(binding.anchor / 10).order)
                    binding.ambiguous = true;
            }
        }
    });
}
uint32_t TrackRoute::meshAt(const RouteCursor &c) const {
    int sample = int(std::floor(double(c.t) * 10)) + routeControlPoint(route, c, 0) * 10;
    return sample >= 0 && size_t(sample) < sampleMeshes.size() ? sampleMeshes[sample] : 0;
}
int TrackRoute::rebind(RouteCursor &c, Vec3 position, Vec3 previous, const RayHit &ground, uint32_t flags1,
                       double dt) const {
    auto mesh = meshAt(c);
    if (!mesh || !ground.hit || !ground.meshId || mesh == ground.meshId || (flags1 & 0x20000000))
        return 0;
    auto found = meshBindings.find(ground.meshId);
    if ((ground.behaviorFlags & 8) || (found != meshBindings.end() && found->second.ambiguous))
        return -1;
    if (found != meshBindings.end() && found->second.anchor) {
        auto copy = c;
        if (!seekRouteProgress(route, copy, found->second.anchor))
            return -2;
        // A road mesh can span several spline sections: its first anchor is
        // deliberately distant from later contact points on the same mesh.
        // Aquilaris retail replays need up to 487 increments here. Keep a work
        // bound for VR, but do not apply the short per-frame movement budget.
        if (!advanceRaceRoute(route, copy, position, previous, dt, 4096).complete)
            return -2;
        c = copy;
    }
    return 1;
}
bool TrackRoute::recoveryPose(RouteCursor &c, RoutePose &pose, const TrackQueries &world) const {
    pose = routePoseAtOffset(route, c, 0);
    return findOriginalRecoveryPosition(
        route, c, pose, true, [&](const RouteCursor &candidate, const RoutePose &matrix, bool live) {
            if (live) {
                auto ground = world.raycast(matrix.position, {0, 0, -1}, 5000);
                return ground.hit && !(ground.surfaceFlags & 0x16000);
            }
            // No opponents exist yet. Original also rejects nearby Test objects here.
            auto found = meshBindings.find(meshAt(candidate));
            return found != meshBindings.end() && !(found->second.surfaceFlags & 0x16000);
        });
}
} // namespace rq
