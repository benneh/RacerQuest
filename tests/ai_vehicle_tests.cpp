// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include "tracks.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("ai_vehicle_tests executable assets");
        auto track = loadTrack(argv[2], 115, 74);
        CollisionWorld geometry(std::move(track.collision));
        TrackQueries world(geometry);
        auto route = std::make_shared<TrackRoute>(track.route, geometry);
        auto course = readCourseRaceInfo(argv[1], 115, 74);
        if (course.planet != 0 || course.track != 0 || course.favorite != 2)
            throw std::runtime_error("Wrong Boonta race metadata");
        for (const auto &entry : trackCatalog) {
            auto metadata = readCourseRaceInfo(argv[1], entry.model, entry.spline);
            auto ai = originalTrackAiSettings(metadata.planet, metadata.track, 0);
            if (ai.level <= 0)
                throw std::runtime_error("Course mapped to an unused AI settings row");
        }
        bool rejected = false;
        try {
            readCourseRaceInfo(argv[1], 115, 10);
        } catch (const std::exception &) {
            rejected = true;
        }
        if (!rejected)
            throw std::runtime_error("Mismatched course assets accepted");
        constexpr int count = 12;
        RaceFieldConfig config;
        config.count = count;
        config.rosterMode = 1; // All AI for the full-lap integration run.
        RaceField field(argv[1], route, course, config);
        if (!field.reset(world) || field.localVehicle() || field.localIndex() != -1)
            throw std::runtime_error("All-AI field setup failed");
        std::array<Vec3, count> origins;
        for (int i = 0; i < count; ++i)
            origins[i] = field.vehicle(i).position;
        float maxDistance = 0;
        unsigned recoveries = 0, contacts = 0;
        int simulatedTicks = 0;
        for (int tick = 0; tick < 72000; ++tick) {
            simulatedTicks = tick + 1;
            if (!field.step(world, {}, 1. / 120))
                throw std::runtime_error(field.error());
            for (int i = 0; i < count; ++i) {
                const auto &car = field.vehicle(i);
                maxDistance = std::max(maxDistance, length(car.position - origins[i]));
                if (!std::isfinite(car.position.x + car.position.y + car.position.z))
                    throw std::runtime_error("Nonfinite AI motion");
                if (tick < 383 && length(car.position - origins[i]) != 0)
                    throw std::runtime_error("AI moved before GO");
            }
            if (field.allFinished())
                break;
        }
        for (int i = 0; i < count; ++i) {
            const auto &car = field.vehicle(i);
            recoveries += car.recoveryEvents;
            contacts += car.podContactEvents;
            std::cout << "AI slot=" << i << " pilot=" << field.roster()[i].pilot
                      << " laps=" << car.race().score.completedLaps << " time=" << car.race().score.totalTime
                      << " progress=" << car.lapProgress << " speed=" << car.speed
                      << " recoveries=" << car.recoveryEvents << " contacts=" << car.podContactEvents
                      << " route_failures=" << car.routeFailures << " position=" << car.position.x << ','
                      << car.position.y << ',' << car.position.z << '\n';
            if (!car.routeValid)
                throw std::runtime_error("AI lost route binding");
            if (!car.race().finished() || car.race().score.completedLaps != 3)
                throw std::runtime_error("AI failed to finish three physical laps within 600 seconds");
            for (int lap = 0; lap < 3; ++lap)
                if (car.race().score.lapTimes[lap] < 30)
                    throw std::runtime_error("AI missing a timed lap");
        }
        // A human-controlled grid start uses the same field and must not award a
        // lap just for crossing the line after the countdown. Repeat after reset
        // to detect stale handling, random state, timing or interpolation history.
        config.rosterMode = 0;
        RaceField mixed(argv[1], route, course, config);
        auto *player = mixed.localVehicle();
        if (!player || mixed.localIndex() != 0)
            throw std::runtime_error("Local roster ownership lost");
        std::array<Vec3, count> repeated;
        for (int run = 0; run < 2; ++run) {
            if (!mixed.reset(world) || player != mixed.localVehicle())
                throw std::runtime_error("Race restart invalidated local vehicle");
            auto origin = player->position;
            for (int tick = 0; tick < 1200; ++tick) {
                if (!mixed.step(world, {1, 0}, 1. / 120))
                    throw std::runtime_error(mixed.error());
                if (tick < 383 && length(player->position - origin) != 0)
                    throw std::runtime_error("Local player moved before GO");
                if (player->race().score.completedLaps != 0)
                    throw std::runtime_error("Grid-to-line crossing awarded a lap");
                for (size_t slot = 0; slot < mixed.size(); ++slot) {
                    auto pose = mixed.pose(slot, .5f);
                    if (!std::isfinite(pose.position.x + pose.position.y + pose.position.z) ||
                        std::abs(length(pose.forward) - 1) > 1e-5f ||
                        std::abs(dot(pose.forward, pose.up)) > 1e-5f)
                        throw std::runtime_error("Invalid interpolated racer pose");
                }
            }
            if (length(player->position - origin) < 100 || !player->routeValid)
                throw std::runtime_error("Local field controls did not drive down Boonta");
            for (int i = 0; i < count; ++i) {
                if (!run)
                    repeated[i] = mixed.vehicle(i).position;
                else if (length(repeated[i] - mixed.vehicle(i).position) != 0)
                    throw std::runtime_error("Restart did not replay the same race inputs");
            }
        }
        // Original tether pacing follows the stopped local player down to 0.5.
        // Low-throttle AI then travels near 90 units/s: allow 20 minutes for three
        // physical laps, rather than the 10-minute all-AI completion deadline.
        int mixedTicks = 0;
        for (; mixedTicks < 144000; ++mixedTicks) {
            if (player->needsReset && !player->beginRecovery(world))
                throw std::runtime_error("Local race recovery failed");
            if (!mixed.step(world, {0, 0, true}, 1. / 120))
                throw std::runtime_error(mixed.error());
            bool finished = true;
            for (size_t slot = 1; slot < mixed.size(); ++slot)
                finished &= mixed.vehicle(slot).race().finished();
            if (mixedTicks % 12000 == 0)
                for (int slot : {8, 9}) {
                    auto &car = mixed.vehicle(slot);
                    std::cout << "mixed_trace t=" << mixedTicks / 120 << " slot=" << slot
                              << " position=" << car.position.x << ',' << car.position.y << ','
                              << car.position.z << " speed=" << car.speed
                              << " pace=" << car.pacingState().pace
                              << " throttle=" << car.motionState().speed.throttle
                              << " progress=" << car.lapProgress << " laps=" << car.race().score.completedLaps
                              << " flags=" << car.motionState().speed.flags0 << ','
                              << car.motionState().speed.flags1 << " walls=" << car.wallEvents << "\n";
                }
            if (finished)
                break;
        }
        for (size_t slot = 0; slot < mixed.size(); ++slot)
            std::cout << "mixed slot=" << slot << " pilot=" << mixed.roster()[slot].pilot
                      << " rank=" << mixed.results()[slot].rank
                      << " laps=" << mixed.vehicle(slot).race().score.completedLaps
                      << " time=" << mixed.vehicle(slot).race().score.totalTime
                      << " progress=" << mixed.vehicle(slot).lapProgress
                      << " recovery=" << mixed.vehicle(slot).recoveryEvents << "\n";
        if (mixedTicks == 144000 || mixed.results()[0].rank != count || player->race().finished())
            throw std::runtime_error("AI field did not finish around a stopped local player");
        std::cout << "PASS: all 11 opponents finish around a stopped local player; local rank="
                  << mixed.results()[0].rank << " elapsed=" << 10 + (mixedTicks + 1) / 120. << "s\n";
        std::cout << "PASS: all 25 course mappings; local plus 11 AI grid/countdown/first-crossing, "
                     "interpolated poses and deterministic restart\n";
        if (!contacts)
            throw std::runtime_error("Full race exercised no pod contact");
        if (maxDistance < 1000)
            throw std::runtime_error("Autopilot did not traverse Boonta");
        {
            // Regression for two independent Aquilaris failures: long ground
            // mesh anchors exhausted the short cursor budget, and stalled AI
            // never acted on the original idle-progress recovery timer.
            auto water = loadTrack(argv[2], 133, 24);
            auto metadata = readCourseRaceInfo(argv[1], 133, 24);
            CollisionWorld waterGeometry(std::move(water.collision),
                                         originalCourseCollisionMask(metadata.track));
            TrackQueries waterWorld(waterGeometry);
            auto waterRoute = std::make_shared<TrackRoute>(water.route, waterGeometry);
            RaceFieldConfig allAi;
            allAi.rosterMode = 1;
            RaceField waterField(argv[1], waterRoute, metadata, allAi);
            if (!waterField.reset(waterWorld))
                throw std::runtime_error(waterField.error());
            int tick = 0;
            for (; tick < 900 * 120 && !waterField.allFinished(); ++tick)
                if (!waterField.step(waterWorld, {}, 1. / 120))
                    throw std::runtime_error(waterField.error());
            unsigned recovered = 0;
            for (size_t slot = 0; slot < waterField.size(); ++slot) {
                const auto &car = waterField.vehicle(slot);
                recovered += car.recoveryEvents;
                if (!car.race().finished() || car.race().score.completedLaps != 3 || car.routeFailures)
                    throw std::runtime_error("Aquilaris AI failed its three-lap route/recovery regression");
            }
            if (!recovered)
                throw std::runtime_error("Aquilaris regression did not exercise recovery");
            std::cout << "PASS: 12 Aquilaris AI finish three laps in " << tick / 120.
                      << "s, recoveries=" << recovered << ", zero route failures\n";
        }
        std::cout << "PASS: " << count << " native AI pods finished three physical Boonta laps in "
                  << simulatedTicks / 120. << " simulated seconds; max displacement=" << maxDistance
                  << " recoveries=" << recoveries << " contact_events=" << contacts
                  << " (integration probe, not full race fidelity)\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
