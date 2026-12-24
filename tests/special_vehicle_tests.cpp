// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vehicle.hpp"
#include <iostream>
using namespace rq;
void require(bool pass, const char *message) {
    if (!pass)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "special_vehicle_tests executable assets");
        auto track = loadTrack(argv[2], 115, 74);
        CollisionWorld normal(track.collision);
        auto route = std::make_shared<TrackRoute>(track.route, normal);
        auto tagged = [&](uint32_t reaction, uint16_t flags) {
            auto triangles = track.collision;
            for (auto &t : triangles) {
                t.surfaceFlags = reaction;
                t.behaviorFlags = flags;
            }
            return CollisionWorld(std::move(triangles));
        };
        auto tube = tagged(1, 0), exit = tagged(2, 0), magnet = tagged(0, 0x20);
        auto cursor = initRoute(track.route);
        auto start = routePoseAtOffset(track.route, cursor, 0);
        auto stats = readPodStats(argv[1], 0);
        auto offsets = readPodVisualOffsets(argv[1], 0);
        PracticeVehicle car(stats, offsets, route);
        require(car.reset(TrackQueries(normal), start.position, start.forward), "Special reset failed");
        car.step(TrackQueries(tube), {1, 0, false}, 1. / 120);
        require((car.motionState().speed.flags0 & 0x2000000) && !car.unsupportedSurface,
                "Tube entry still stops driving");
        for (int i = 0; i < 60; ++i) {
            Vec3 beforeUp = car.up;
            car.step(TrackQueries(tube), {1, .1f, false, .3f}, 1. / 120);
            require(!car.needsReset && !car.unsupportedSurface && car.routeValid,
                    "Tube movement lost route or reset");
            require(length(car.gravityState().worldDown + beforeUp) < .00001f &&
                        car.motionState().speed.pitch == 0,
                    "Tube controls did not use body-relative gravity and pitch-rate input");
            require(std::isfinite(car.position.x + car.position.y + car.position.z) &&
                        std::abs(length(car.forward) - 1) < .0001f,
                    "Tube orientation became invalid");
        }
        car.step(TrackQueries(exit), {1, 0, false}, 1. / 120);
        require(!(car.motionState().speed.flags0 & 0x2000000) && (car.motionState().speed.flags0 & 0x4000000),
                "Tube exit failed to enter the original transition state");
        for (int i = 0; i < 240 && (car.motionState().speed.flags0 & 0x4000000); ++i)
            car.step(TrackQueries(normal), {1, 0, false}, 1. / 120);
        require(!(car.motionState().speed.flags0 & 0x6000000) && !car.needsReset,
                "Tube exit failed to return to ordinary ground");
        require(car.gravityState().gravityScale == 8 && car.gravityState().worldDown.z == -1,
                "Ordinary movement failed to restore original default gravity");
        require(car.reset(TrackQueries(normal), start.position, start.forward), "Magnet reset failed");
        for (int i = 0; i < 120; ++i)
            car.step(TrackQueries(magnet), {1, .1f, false}, 1. / 120);
        require((car.motionState().speed.flags1 & 0x400) && !car.unsupportedSurface && !car.needsReset &&
                    car.routeValid,
                "Magnetic ground did not continue driving");
        car.step(TrackQueries(normal), {1, 0, false}, 1. / 120);
        require(!(car.motionState().speed.flags1 & 0x400),
                "Magnetic state failed to clear on ordinary surface");
        // This alters Boonta's surface tags to isolate transitions; it does not
        // certify the original special courses, dynamic geometry or VR comfort.
        std::cout << "PASS: integrated tube entry/body-relative gravity/pitch, spline orientation, "
                     "exit-to-ground and magnetic entry/exit on tagged Boonta geometry\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
