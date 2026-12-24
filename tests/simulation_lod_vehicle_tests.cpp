// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("simulation_lod_vehicle_tests executable assets");
        auto track = loadTrack(argv[2], 115, 74);
        auto course = readCourseRaceInfo(argv[1], 115, 74);
        CollisionWorld geometry(std::move(track.collision), originalCourseCollisionMask(course.track));
        TrackQueries world(geometry);
        auto route = std::make_shared<TrackRoute>(track.route, geometry);
        RaceFieldConfig allAi;
        allAi.rosterMode = 1;
        RaceField field(argv[1], route, course, allAi);
        require(field.reset(world), "Could not reset LOD field");
        const std::vector<Vec3> far{{100000, 100000, 100000}};
        for (int tick = 0; tick < 600; ++tick)
            require(field.step(world, {}, 1. / 120, far), "Distant field step failed");
        for (size_t slot = 0; slot < field.size(); ++slot) {
            const auto &car = field.vehicle(slot);
            require((car.motionState().speed.flags1 & 2) && car.motionState().lodDistance > 1000,
                    "Distant active AI did not use route height");
            require(car.detailedTransitions == 0, "Distant AI invented a detailed transition");
        }
        for (int cycle = 0; cycle < 5; ++cycle) {
            std::vector<Vec3> cameras;
            for (size_t slot = 0; slot < field.size(); ++slot)
                cameras.push_back(field.vehicle(slot).position);
            require(field.step(world, {}, 1. / 120, cameras), "Near field step failed");
            for (size_t slot = 0; slot < field.size(); ++slot) {
                const auto &car = field.vehicle(slot);
                require(car.motionState().lodDistance == 0 && !(car.motionState().speed.flags1 & 2),
                        "Nearest camera did not restore detailed simulation");
                require(car.detailedTransitions == unsigned(cycle + 1), "Transition was omitted or repeated");
                require(length(field.pose(slot, 0).position - field.pose(slot, 1).position) < 20,
                        "Interpolation included the route-position restoration jump");
            }
            for (int tick = 0; tick < 30; ++tick)
                require(field.step(world, {}, 1. / 120, cameras), "Near continuation failed");
            for (int tick = 0; tick < 30; ++tick)
                require(field.step(world, {}, 1. / 120, far), "Far continuation failed");
        }
        // No camera is an explicit original all-detailed path, not stale prior distance.
        require(field.step(world, {}, 1. / 120), "No-camera field step failed");
        for (size_t slot = 0; slot < field.size(); ++slot)
            require(field.vehicle(slot).motionState().lodDistance == -1 &&
                        !(field.vehicle(slot).motionState().speed.flags1 & 2),
                    "No-camera step retained a distant state");
        RaceField mixed(argv[1], route, course);
        require(mixed.reset(world), "Could not reset mixed LOD field");
        auto *player = mixed.localVehicle();
        require(player != nullptr, "No local racer");
        Vec3 start = player->position;
        bool farAi = false;
        for (int tick = 0; tick < 1200; ++tick) {
            require(mixed.step(world, {1, 0}, 1. / 120, far), "Mixed distant-view step failed");
            require(!(player->motionState().speed.flags1 & 2) && player->detailedTransitions == 0,
                    "Local player incorrectly switched to route-only simulation");
            for (size_t slot = 0; slot < mixed.size(); ++slot)
                if (int(slot) != mixed.localIndex())
                    farAi |= (mixed.vehicle(slot).motionState().speed.flags1 & 2) != 0;
        }
        require(length(player->position - start) > 100 && farAi,
                "Mixed LOD test did not exercise player motion and distant opponents");
        auto finishOpponents = [&](RaceField &race, const TrackQueries &queries, const char *name,
                                   int deadline) {
            auto *local = race.localVehicle();
            bool finished = false;
            int tick = 0;
            for (; tick < deadline * 120 && !finished; ++tick) {
                if (local->needsReset)
                    require(local->beginRecovery(queries), "Local recovery failed in camera race");
                require(race.step(queries, {0, 0, true}, 1. / 120, {local->position}),
                        "Camera-following local race failed");
                require(!(local->motionState().speed.flags1 & 2), "Local camera race lost detailed physics");
                finished = true;
                for (size_t slot = 0; slot < race.size(); ++slot)
                    if (int(slot) != race.localIndex()) {
                        const auto &car = race.vehicle(slot);
                        finished &= car.race().finished();
                        require(car.routeFailures == 0, "Camera race route search failed");
                    }
            }
            if (!finished)
                for (size_t slot = 0; slot < race.size(); ++slot) {
                    const auto &car = race.vehicle(slot);
                    if (int(slot) != race.localIndex() && !car.race().finished())
                        std::cerr << name << " unfinished slot=" << slot
                                  << " laps=" << car.race().score.completedLaps
                                  << " progress=" << car.lapProgress << " speed=" << car.speed
                                  << " position=" << car.position.x << ',' << car.position.y << ','
                                  << car.position.z << " distance=" << car.motionState().lodDistance
                                  << " flags=" << car.motionState().speed.flags0 << ','
                                  << car.motionState().speed.flags1 << " recoveries=" << car.recoveryEvents
                                  << '\n';
                }
            require(finished && !local->race().finished(), "Opponents did not finish around local camera");
            std::cout << "PASS: " << name << " 11 opponents finish around a stopped local camera in "
                      << tick / 120. << "s, zero route failures\n";
        };
        finishOpponents(mixed, world, "Boonta", 1200);
        auto sunken = loadTrack(argv[2], 134, 26);
        auto sunkenCourse = readCourseRaceInfo(argv[1], 134, 26);
        CollisionWorld sunkenGeometry(std::move(sunken.collision),
                                      originalCourseCollisionMask(sunkenCourse.track));
        TrackQueries sunkenWorld(sunkenGeometry);
        auto sunkenRoute = std::make_shared<TrackRoute>(sunken.route, sunkenGeometry);
        RaceField sunkenField(argv[1], sunkenRoute, sunkenCourse);
        require(sunkenField.reset(sunkenWorld), "Could not reset Sunken City camera race");
        // The stopped player holds trailing AI at the original 0.5 pacing floor.
        // At 1200 seconds the last two were moving at 134/135 units/s, on lap 3.
        finishOpponents(sunkenField, sunkenWorld, "Sunken City", 2400);
        std::cout << "PASS: repeated near/far transitions for 12 racers, nearest-camera choice, "
                     "interpolation, no-camera restoration and local detailed-physics override\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
