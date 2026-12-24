#include "track_events.hpp"
#include "tracks.hpp"
#include <fstream>
#include <functional>
#include <iostream>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "track_door_tests oracle assets");
        std::ifstream input(argv[1]);
        unsigned rows = 0, authored = 0;
        for (unsigned kind : {101u, 307u}) {
            Track track;
            for (auto [node, type] : {std::pair{10u, 53349u}, {20u, 20580u}, {30u, 53349u}, {40u, 53348u}})
                track.nodeFlags[node] = {7, 0x112, type};
            track.nodeChildren[10] = {20, 40};
            track.nodeChildren[20] = {30};
            for (auto node : {10u, 30u, 40u})
                track.animationTargets.push_back({node, {}});
            for (unsigned i = 0; i < 5; ++i) {
                CourseTransformAnimation channel;
                channel.target = i < 2 ? 0 : i == 3 ? 2 : 1;
                channel.clock.flags = (i == 0 || i == 4 ? 0x11000038 : 0x11000039) |
                                      (i == 4 ? 0x80000000 : 0);
                channel.clock.speed = i == 1 ? -1 : 1;
                channel.clock.time = 2;
                channel.clock.end = channel.clock.duration = channel.clock.outsideDuration = 10;
                channel.times = {0, 10};
                track.transformAnimations.push_back(channel);
            }
            TrackTrigger trigger;
            trigger.source = 1;
            trigger.target = 10;
            trigger.type = uint16_t(kind);
            trigger.width = trigger.height = 20;
            trigger.direction = {1, 0, 0};
            track.triggers[1] = trigger;
            track.meshTriggerHeads[77] = 1;
            track.triggerInitializationHeads = {1};
            TrackEvents events;
            events.prepare(track);
            for (unsigned phase = 0; phase < 6; ++phase) {
                if (phase) {
                    const double dt = phase == 2 ? 3 : phase == 3 ? 1.0 / 120 : phase == 5 ? 3.5 : 0;
                    events.tick(dt);
                    // Cooldown continues outside the volume; another racer can
                    // then activate the same door without an independent timer.
                    events.process(track, 77, {100, 0, 0}, {}, 200, true, 0);
                    events.process(track, 77, {}, {}, 200, phase != 5, 0);
                    require(events.disabled.empty(), "Repeatable door was disabled");
                }
                for (unsigned i = 0; i < 5; ++i) {
                    unsigned expectedKind, expectedPhase, expectedIndex, flags, active;
                    float speed, time, elapsed;
                    int key;
                    input >> expectedKind >> expectedPhase >> expectedIndex >> flags >> speed >> time >>
                        key >> elapsed >> active;
                    const auto &clock = track.transformAnimations[i].clock;
                    require(bool(input) && expectedKind == kind && expectedPhase == phase && expectedIndex == i,
                            "Malformed door oracle");
                    require(clock.flags == flags && std::abs(clock.speed - speed) < 1e-6f &&
                                clock.time == time && clock.key == key,
                            "Door animation differs from retail");
                    const auto state = events.doors.find(1);
                    require((state == events.doors.end() ? 0 : state->second.active) == bool(active & 1) &&
                                std::abs((state == events.doors.end() ? 0 : state->second.elapsed) - elapsed) < 1e-6f,
                            "Door cooldown differs from retail");
                    ++rows;
                }
            }
            events.reset(track);
            require(events.doors.empty() && events.created.empty(), "Door reset retains runtime state");
        }
        for (const auto &course : trackCatalog) {
            auto track = loadTrack(argv[2], course.model, course.spline);
            TrackEvents events;
            events.prepare(track);
            for (const auto &entry : track.triggers) {
                const auto source = entry.first;
                const auto &trigger = entry.second;
                if (trigger.type != 101 && trigger.type != 307)
                    continue;
                events.reset(track);
                require(track.nodeFlags.count(trigger.target), "Missing authored door target");
                auto enter = [&] {
                    for (const auto &[mesh, head] : track.meshTriggerHeads)
                        events.process(track, mesh, trigger.center, trigger.center, 200, true, 0);
                };
                enter();
                require(events.doors.count(source), "Authored door failed to activate");
                events.tick(3);
                enter();
                require(events.doors.at(source).elapsed == 3, "Door reversed at exact cooldown boundary");
                events.tick(1.0 / 120);
                enter();
                require(events.doors.at(source).elapsed == 0, "Door failed to reverse after cooldown");
                std::unordered_set<uint32_t> targets;
                std::function<void(uint32_t)> collect = [&](uint32_t node) {
                    targets.insert(node);
                    const auto children = track.nodeChildren.find(node);
                    if (children != track.nodeChildren.end())
                        for (auto child : children->second)
                            collect(child);
                };
                collect(trigger.target);
                const auto before = track.animationTargets;
                bool moved = false;
                for (unsigned frame = 0; frame < 240 && !moved; ++frame) {
                    updateTrackTransformAnimations(track, 1.0 / 60);
                    for (unsigned i = 0; i < track.animationTargets.size(); ++i)
                        if (targets.count(track.animationTargets[i].source))
                            for (unsigned j = 0; j < 16; ++j)
                                moved |= std::abs(track.animationTargets[i].local.m[j] -
                                                  before[i].local.m[j]) > 1e-4f;
                }
                require(moved, "Authored door event did not move its scene geometry");
                std::cout << "DOOR model=" << course.model << " type=" << trigger.type << " moved=1\n";
                ++authored;
            }
        }
        require(rows == 60 && authored == 5, "Incomplete repeatable-door coverage");
        std::cout << "PASS 60 retail door states; strict cooldown, hierarchy, repeated contacts, "
                     "shared timer, reset; 5 authored doors\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
