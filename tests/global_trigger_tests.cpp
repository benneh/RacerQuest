#include "mirror_track.hpp"
#include "track_events.hpp"
#include "track_impact.hpp"
#include "tracks.hpp"
#include "vehicle.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "global_trigger_tests executable assets oracle");
        std::ifstream input(argv[3]);
        require(bool(input), "Missing global trigger reference");
        char type;
        unsigned a, b, c, initializers = 0, kills = 0;
        while (input >> type >> a >> b >> c) {
            if (type == 'I') {
                Track track;
                for (unsigned i = 0; i < 3; ++i) {
                    auto &t = track.triggers[i + 1];
                    t.source = i + 1;
                    t.type = b == 1 ? (i == 1 ? 104 : 202) : (i == 0 ? 104 : i == 1 ? 202 : 103);
                    t.next = b < 2 && i < 2 ? i + 2 : 0;
                }
                track.triggerInitializationHeads =
                    b < 2 ? std::vector<uint32_t>{1} : std::vector<uint32_t>{1, 2, 1};
                TrackEvents events;
                events.prepare(track, a);
                require(events.specialHead == c, "Global head differs from retail traversal");
                events.reset(track);
                require(events.specialHead == c, "Race reset lost global head");
                ++initializers;
            } else {
                require(type == 'K', "Unknown oracle row");
                OriginalRandom rng{a};
                require(originalTrackKillSide(rng) == b && rng.state == c,
                        "Kill-trigger RNG differs from retail");
                ++kills;
            }
        }
        require(initializers == 24 && kills == 12, "Incomplete reference cases");
        unsigned globalCourses = 0, chains = 0, deathVolumes = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[2], entry.model, entry.spline);
            const auto info = readCourseRaceInfo(argv[1], entry.model, entry.spline);
            for (int mirror = 0; mirror < 2; ++mirror) {
                if (mirror)
                    mirrorTrack(track);
                TrackEvents events;
                events.prepare(track, info.planet);
                if (!events.specialHead)
                    continue;
                ++globalCourses;
                for (auto p = events.specialHead; p; p = track.triggers.at(p).next) {
                    const auto &t = track.triggers.at(p);
                    ++chains;
                    if (t.type != 104 && t.type != 202)
                        continue;
                    events.reset(track);
                    auto current = t.center, previous = current;
                    if (t.type == 104) {
                        auto offset =
                            normalize(Vec3{t.direction.x, t.direction.y, 0}) * std::min(1.f, t.width * .1f);
                        previous = previous - offset;
                        current = current + offset;
                    }
                    unsigned calls = 0;
                    auto react = [&](unsigned kind) { calls += kind == t.type; };
                    events.process(track, globalTrackTriggerToken, current, previous, 200, true, 0, react);
                    require(calls > 0, "Authored global volume did not fire without a surface mesh");
                    if (t.type == 104) {
                        require(!events.disabled.count(t.source), "Death binder became one-shot");
                        events.process(track, globalTrackTriggerToken, current, previous, 200, true, 0,
                                       react);
                        require(calls >= 2, "Death binder did not re-arm");
                        ++deathVolumes;
                    } else
                        require(events.disabled.count(t.source), "Global obstacle lost one-shot state");
                }
            }
        }
        require(globalCourses > 0 && chains > 0 && deathVolumes > 0, "No authored global hazards covered");
        // Exercise the actual vehicle F2 -> surface -> query callback with no
        // ground beneath it, and the existing engine explosion pipeline.
        CollisionTriangle floor{gameToVR({-1000, -1000, 0}), gameToVR({1000, -1000, 0}),
                                gameToVR({0, 1000, 0})};
        CollisionWorld ground({floor}), airborne({});
        PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
        require(car.reset(TrackQueries(ground), {0, 0, 20}, {0, 1, 0}), "Vehicle setup failed");
        airborne.globalTriggers = true;
        unsigned dispatches = 0;
        airborne.trigger = [&](uint32_t token, Vec3, Vec3, float, bool, unsigned,
                               const TrackImpactCallback &impact, const TrackTriggerActor &actor) {
            require(token == globalTrackTriggerToken && actor.owner == &car, "Lost global/racer context");
            ++dispatches;
            impact(104);
        };
        car.step(TrackQueries(airborne), {}, 1.0 / 120);
        require(dispatches == 1 && car.exploding(), "Airborne kill trigger did not start engine explosion");
        auto sounds = car.takeSoundEvents();
        require(sounds.count > 0, "Kill-trigger explosion lost audio");
        std::cout << "PASS " << initializers << " retail global heads, " << kills
                  << " RNG/engine selections; " << globalCourses << " normal/mirrored global courses, "
                  << chains << " chain entries, " << deathVolumes
                  << " repeatable death volumes; airborne vehicle explosion/audio\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
