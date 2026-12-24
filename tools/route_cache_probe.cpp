// SPDX-License-Identifier: AGPL-3.0-or-later
#include "track_route.hpp"
#include "mirror_track.hpp"
#include "track_events.hpp"
#include "tracks.hpp"
#include "race_field.hpp"
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 3) throw std::runtime_error("route_cache_probe executable assets [model]");
        const unsigned selected = argc > 3 ? unsigned(std::stoul(argv[3])) : 0;
        for (const auto &entry : trackCatalog) {
            if (selected && selected != entry.model) continue;
            for (bool mirrored : {false, true}) {
                auto track = loadTrack(argv[2], entry.model, entry.spline);
                if (mirrored) mirrorTrack(track);
                const auto course = readCourseRaceInfo(argv[1], entry.model, entry.spline);
                CollisionWorld world(track.collision, originalCourseCollisionMask(course.track));
                TrackRoute before(track.route, world);
                TrackEvents events;
                events.prepare(track, course.planet);
                world.setSceneFlags(events.flags);
                world.updateTransforms(track.animatedWorldTransforms);
                TrackRoute after(track.route, world);
                unsigned initialized = 0, coordinates = 0, samples = 0;
                for (size_t i = 0; i < before.sampleMeshes.size(); ++i)
                    if (before.sampleMeshes[i] != after.sampleMeshes[i]) {
                        if (initialized < 8)
                            std::cout << "INIT model=" << entry.model << " mirror=" << mirrored
                                      << " sample=" << i << " before=" << before.sampleMeshes[i]
                                      << " after=" << after.sampleMeshes[i] << '\n';
                        ++initialized;
                    }
                forEachRouteSegment(track.route, [&](const RouteCursor &seed) {
                    for (float t = 0; t < 1; t += .1f) {
                        auto cursor = seed;
                        cursor.t = t;
                        const auto pose = evaluateRoutePose(track.route, cursor, 0);
                        auto direct = world.raycastGame(pose.position, {0, 0, -1}, 5000, true);
                        if (!direct.hit) direct = world.raycastGame(pose.position, {0, 0, 1}, 5000, true);
                        auto converted = world.raycast(gameToVR(pose.position), {0, -1, 0}, 50, true);
                        if (!converted.hit) converted = world.raycast(gameToVR(pose.position), {0, 1, 0}, 50, true);
                        ++samples;
                        if (direct.meshId != converted.meshId) {
                            if (coordinates < 8)
                                std::cout << "COORD model=" << entry.model << " mirror=" << mirrored
                                          << " node=" << routeControlPoint(track.route, cursor, 0)
                                          << " t=" << t << " converted=" << converted.meshId
                                          << " direct=" << direct.meshId << '\n';
                            ++coordinates;
                        }
                    }
                });
                std::cout << "CACHE model=" << entry.model << " mirror=" << mirrored
                          << " samples=" << samples << " initialization_changes=" << initialized
                          << " coordinate_changes=" << coordinates << '\n' << std::flush;
            }
        }
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
