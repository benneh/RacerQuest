// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include "mirror_track.hpp"
#include "track_events.hpp"
#include "tracks.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    if (argc < 3) {
        std::cerr << "race_course_probe executable assets [model] [seconds] [trace|follow|distant|none] [mirror] [scene|scene-init|scene-static] [hz=30|60|72|90|120] [profile]\n";
        return 1;
    }
    unsigned selected = argc > 3 ? unsigned(std::stoul(argv[3])) : 0;
    int limit = argc > 4 ? std::stoi(argv[4]) : 900;
    bool trace = argc > 5 && std::string(argv[5]) == "trace";
    bool follow = argc > 5 && std::string(argv[5]) == "follow";
    bool distant = argc > 5 && std::string(argv[5]) == "distant";
    bool mirror = false, scene = false, profile = false;
    int hz = 120;
    std::string sceneMode = "off";
    for (int i = 6; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "mirror") mirror = true;
        else if (option == "profile") profile = true;
        else if (option.rfind("hz=", 0) == 0) {
            hz = std::stoi(option.substr(3));
            if (hz != 30 && hz != 60 && hz != 72 && hz != 90 && hz != 120)
                throw std::invalid_argument("Unsupported simulation rate");
        }
        else if (option == "scene" || option == "scene-init" || option == "scene-static") {
            scene = true;
            sceneMode = option;
        }
        else throw std::invalid_argument("Unknown probe option: " + option);
    }
    if (trace && !selected)
        throw std::invalid_argument("Trace needs one selected course");
    std::cout << std::setprecision(9);
    std::cout << "SIMULATION_HZ " << hz << '\n';
    const double dt = 1. / hz;
    if (limit < 1 || limit > 3600)
        return 1;
    bool failed = false;
    for (auto &entry : trackCatalog) {
        if (selected && selected != entry.model)
            continue;
        try {
            auto track = loadTrack(argv[2], entry.model, entry.spline);
            if (mirror) mirrorTrack(track);
            auto course = readCourseRaceInfo(argv[1], entry.model, entry.spline);
            CollisionWorld geometry(std::move(track.collision), originalCourseCollisionMask(course.track));
            TrackEvents events;
            uint64_t triggerCalls = 0;
            if (scene) {
                events.prepare(track, course.planet);
                geometry.setSceneFlags(events.flags);
                geometry.globalTriggers = events.specialHead != 0;
                geometry.trigger = [&](uint32_t mesh, Vec3 current, Vec3 previous, float speed,
                                       bool local, unsigned lap, const TrackImpactCallback &impact,
                                       const TrackTriggerActor &actor) {
                    ++triggerCalls;
                    if (sceneMode != "scene-init")
                        events.process(track, mesh, current, previous, speed, local, lap, impact, actor);
                };
                geometry.updateTransforms(track.animatedWorldTransforms);
            }
            TrackQueries world(geometry);
            auto route = std::make_shared<TrackRoute>(track.route, geometry);
            RaceFieldConfig config;
            config.rosterMode = 1; // Same all-AI, normal pacing setup as the integration test.
            RaceField field(argv[1], route, course, config);
            if (!field.reset(world)) {
                auto start = routePoseAtOffset(route->route, initRoute(route->route), 0);
                for (size_t slot = 0; slot < field.size(); ++slot) {
                    auto grid = originalGridPose(start, int(field.size()), int(slot));
                    auto ground = world.ground(grid.position, {0, 0, -1}, {0, 0, 1}, false);
                    auto high = world.ground(grid.position + Vec3{0, 0, 1000}, {0, 0, -1}, {0, 0, 1}, false);
                    auto both = geometry.raycast(gameToVR(grid.position + Vec3{0, 0, 1000}),
                                                 gameDirectionToVR({0, 0, -1}), 100, true);
                    std::cout << "GRID model=" << entry.model << " slot=" << slot
                              << " position=" << grid.position.x << ',' << grid.position.y << ','
                              << grid.position.z << " ground=" << ground.hit << " raised=" << high.hit
                              << " both_faces=" << both.hit << " mesh=" << high.surface.meshId << '\n';
                }
                throw std::runtime_error(field.error());
            }
            if (scene) events.randomizeLapGates(track, field.raceRandom());
            auto started = std::chrono::steady_clock::now();
            int tick = 0;
            std::vector<unsigned> failures(field.size()), traced(field.size());
            std::vector<int> lastTrace(field.size(), -hz);
            auto writeCursor = [](const RouteCursor &c) {
                std::cout << ' ' << c.velocity << ' ' << c.t << ' ' << c.tangentLength;
                for (int node : c.nodes)
                    std::cout << ' ' << node;
                std::cout << ' ' << c.end << ' ' << c.start << ' ' << c.branchSelector << ' '
                          << c.branchFlags;
            };
            uint64_t tube = 0, magnet = 0, exit = 0, distantTicks = 0;
            std::vector<Vec3> cameras;
            std::vector<double> stepMs;
            if(profile)stepMs.reserve(size_t(limit)*hz);
            for (; tick < limit * hz; ++tick) {
                const auto stepStart=profile?std::chrono::steady_clock::now():
                    std::chrono::steady_clock::time_point{};
                if (scene) {
                    // Match the App's one-render/one-physics-step ordering.
                    // Scene geometry/triggers only: presentation FX/RNG are not a whole-App replay.
                    if (sceneMode == "scene") {
                        updateTrackTransformAnimations(track, dt);
                        geometry.updateTransforms(track.animatedWorldTransforms);
                    }
                    if (sceneMode != "scene-init") {
                        events.tick(dt);
                        events.tickQuakes(track, dt);
                    }
                }
                if (follow)
                    cameras = {field.vehicle(0).position};
                if (distant)
                    cameras = {{100000, 100000, 100000}};
                if (!field.step(world, {}, dt, cameras)) {
                    failed = true;
                    break;
                }
                if(profile)stepMs.push_back(std::chrono::duration<double,std::milli>(
                    std::chrono::steady_clock::now()-stepStart).count());
                for (size_t i = 0; i < field.size(); ++i) {
                    auto &m = field.vehicle(i).motionState();
                    tube += (m.speed.flags0 & 0x2000000) != 0;
                    exit += (m.speed.flags0 & 0x4000000) != 0;
                    magnet += (m.speed.flags1 & 0x400) != 0;
                    distantTicks += (m.speed.flags1 & 2) != 0;
                    const auto &car = field.vehicle(i);
                    if (trace &&
                        ((car.routeFailures > failures[i] && tick - lastTrace[i] >= hz && traced[i] < 12) ||
                         (tick == limit * hz - 1 && !car.race().finished()))) {
                        lastTrace[i] = tick;
                        ++traced[i];
                        // Post-step diagnostic inputs, not a claim of full-frame
                        // replay: later pod contacts may have moved this car.
                        // Replay both the current cursor and the ground-mesh
                        // anchor to distinguish marching from binding limits.
                        for (int source = 0; source < 2; ++source) {
                            auto before = car.routeCursor();
                            auto binding = route->meshBindings.find(car.groundState().terrain);
                            int anchor = binding == route->meshBindings.end() ? 0 : binding->second.anchor;
                            if (source && (!anchor || !seekRouteProgress(route->route, before, anchor)))
                                continue;
                            auto shortCursor = before, longCursor = before;
                            auto previous = car.podContactState().previous;
                            auto shortResult =
                                advanceRaceRoute(route->route, shortCursor, car.position, previous, dt);
                            auto longResult = advanceRaceRoute(route->route, longCursor, car.position,
                                                               previous, dt, 4096);
                            std::cout << "ROUTE_CASE " << entry.model << ' ' << tick << ' ' << i << ' '
                                      << source << ' ' << anchor << ' ' << car.groundState().terrain << ' '
                                      << shortResult.complete << ' ' << longResult.complete << ' '
                                      << car.position.x << ' ' << car.position.y << ' ' << car.position.z
                                      << ' ' << previous.x << ' ' << previous.y << ' ' << previous.z;
                            writeCursor(before);
                            writeCursor(longCursor);
                            std::cout << ' ' << longResult.crossingTime << ' ' << longResult.forward << ' '
                                      << longResult.backward << '\n';
                        }
                        auto ai = car.autopilotState();
                        ai.throttle = ai.turnTarget = 0;
                        auto cursor = car.routeCursor();
                        auto random = field.raceRandom();
                        const int script = originalTrackAiSettings(course.planet, course.track, 0).script;
                        std::cout << "AI_CASE " << entry.model << ' ' << tick << ' ' << i << ' '
                                  << mirror << ' ' << script << ' ' << random.state << ' '
                                  << ai.flags0 << ' ' << ai.flags1;
                        for (const auto v : {ai.position, ai.forward, ai.down})
                            std::cout << ' ' << v.x << ' ' << v.y << ' ' << v.z;
                        std::cout << ' ' << ai.groundDistance << ' ' << ai.lookAhead << ' '
                                  << ai.lookAheadDistanceSq << ' ' << ai.lodDistance << ' ' << ai.progress
                                  << ' ' << ai.maximumProgress << ' ' << ai.pace << ' ' << ai.maximumTurn;
                        writeCursor(cursor);
                        const float lookAhead = std::clamp(ai.lookAhead, .01f, 2.f);
                        updateOriginalAutopilot(ai, route->route, cursor, script, random);
                        std::cout << ' ' << ai.throttle << ' ' << ai.pitch << ' ' << ai.lookAhead << ' '
                                  << ai.turnTarget << ' ' << cursor.branchSelector << ' ' << random.state << '\n';
                        const auto target = routePoseAtOffset(route->route, cursor, lookAhead).position;
                        const auto delta = target - ai.position;
                        const auto planar = delta - ai.down * dot(delta, ai.down);
                        const float distance = length(planar);
                        const auto direction = distance > .01f ? planar * (1.f / distance) : Vec3{};
                        const auto query = world.forVehicle(car.surface().collisionToggles, car.speed);
                        const auto obstruction = query.raycast(ai.position, direction, distance);
                        std::cout << "AI_GEOMETRY " << entry.model << ' ' << tick << ' ' << i
                                  << " target=" << target.x << ',' << target.y << ',' << target.z
                                  << " distance=" << distance << " forward_dot=" << dot(ai.forward, direction)
                                  << " turn_error=" << dot(cross(ai.forward, direction), ai.down)
                                  << " obstruction=" << obstruction.hit << ',' << obstruction.meshId
                                  << ',' << obstruction.distance << '\n';
                    }
                    failures[i] = car.routeFailures;
                }
                if (field.allFinished()) {
                    ++tick;
                    break;
                }
            }
            int finished = 0, minLaps = 3, maxLaps = 0;
            unsigned resets = 0, routeFailures = 0, transitions = 0, stationaryResets = 0;
            for (size_t i = 0; i < field.size(); ++i) {
                auto &car = field.vehicle(i);
                int laps = car.race().score.completedLaps;
                finished += car.race().finished();
                minLaps = std::min(minLaps, laps);
                maxLaps = std::max(maxLaps, laps);
                resets += car.recoveryEvents;
                stationaryResets += car.stationaryRecoveryRequests;
                routeFailures += car.routeFailures;
                transitions += car.detailedTransitions;
                if (!car.race().finished())
                    std::cout << "unfinished model=" << entry.model << " slot=" << i << " laps=" << laps
                              << " progress=" << car.lapProgress << " position=" << car.position.x << ','
                              << car.position.y << ',' << car.position.z << " speed=" << car.speed
                              << " flags=" << car.motionState().speed.flags0 << ','
                              << car.motionState().speed.flags1 << " reset=" << car.needsReset
                              << " unsupported=" << car.unsupportedSurface
                              << " idle=" << car.lapGateState().idleTime
                              << " forward_ticks=" << car.lapGateState().forwardTicks
                              << " backward=" << car.lapGateState().backwardCrossings
                              << " throttle=" << car.motionState().speed.throttle
                              << " ground=" << car.groundState().terrain
                              << " cached=" << route->meshAt(car.routeCursor())
                              << " rebinds=" << car.routeRebindings
                              << " mask=" << car.surface().collisionToggles
                              << " node=" << car.routeCursor().nodes[0] << " t=" << car.routeCursor().t
                              << '\n';
            }
            double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            if(profile && !stepMs.empty()) {
                double total=0;
                unsigned overBudget=0;
                for(double ms:stepMs){total+=ms;overBudget+=ms>1000./hz;}
                std::sort(stepMs.begin(),stepMs.end());
                const auto percentile=[&](double fraction){
                    return stepMs[size_t(std::ceil(fraction*stepMs.size()))-1];
                };
                std::cout<<"STEP_PROFILE model="<<entry.model<<" mirror="<<mirror
                    <<" samples="<<stepMs.size()<<" mean_ms="<<total/stepMs.size()
                    <<" p95_ms="<<percentile(.95)<<" p99_ms="<<percentile(.99)
                    <<" max_ms="<<stepMs.back()<<" over_budget="<<overBudget
                    <<" budget_ms="<<1000./hz<<"\n";
            }
            std::cout << "COURSE model=" << entry.model << " name=" << entry.name << " finished=" << finished
                      << " laps=" << minLaps << '-' << maxLaps << " sim_seconds=" << tick / double(hz)
                      << " hz=" << hz << " stationary_recoveries=" << stationaryResets
                      << " recoveries=" << resets << " route_failures=" << routeFailures
                      << " tube_ticks=" << tube << " magnet_ticks=" << magnet << " exit_ticks=" << exit
                      << " observer="
                      << (follow    ? "follow0"
                          : distant ? "distant"
                                    : "none")
                      << " distant_ticks=" << distantTicks << " detailed_transitions=" << transitions
                      << " scene=" << sceneMode << " trigger_calls=" << triggerCalls
                      << " scene_disabled=" << events.disabled.size()
                      << " cpu_seconds=" << seconds << " error=" << field.error() << std::endl;
        } catch (const std::exception &e) {
            failed = true;
            std::cout << "COURSE model=" << entry.model << " name=" << entry.name << " error=" << e.what()
                      << std::endl;
        }
    }
    return failed ? 1 : 0;
}
