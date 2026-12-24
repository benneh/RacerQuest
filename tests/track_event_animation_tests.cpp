#include "track_events.hpp"
#include "tracks.hpp"
#include "collision.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "track_event_animation_tests oracle assets");
        std::ifstream input(argv[1]);
        unsigned rows = 0;
        for (unsigned kind : {105u, 312u, 304u}) {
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
            const auto prepared = track.transformAnimations;
            for (unsigned phase = 0; phase < 2; ++phase) {
                if (phase) {
                    if (kind != 304) {
                        events.process(track, 77, {}, {}, 200, false, 0);
                        require(events.disabled.empty(), "AI activated local-only collapse");
                    }
                    events.process(track, 77, {100, 0, 0}, {}, 200, true, 0);
                    require(events.disabled.empty() && events.created.count(1) &&
                                track.transformAnimations[0].clock.time == 0 &&
                                track.transformAnimations[0].clock.speed == 0,
                            "Surface entry failed to initialize animation before range check");
                    track.transformAnimations[0].clock.time = .25f;
                    events.process(track, 77, {100, 0, 0}, {}, 200, true, 0);
                    require(track.transformAnimations[0].clock.time == .25f,
                            "Existing trigger object reinitialized on surface entry");
                    track.transformAnimations[0].clock.time = 0;
                    events.process(track, 77, {}, {}, 200, true, 0);
                    require(events.disabled.count(1), "Animation trigger not disabled after activation");
                }
                for (unsigned i = 0; i < 5; ++i) {
                    unsigned expectedKind, expectedPhase, expectedIndex, flags;
                    float speed, time;
                    int key;
                    input >> expectedKind >> expectedPhase >> expectedIndex >> flags >> speed >> time >> key;
                    const auto &clock = track.transformAnimations[i].clock;
                    require(bool(input) && expectedKind == kind && expectedPhase == phase && expectedIndex == i,
                            "Malformed animation event oracle");
                    require(clock.flags == flags && std::abs(clock.speed - speed) < 1e-6f &&
                                clock.time == time && clock.key == key,
                            "Animation event differs from original game");
                    ++rows;
                }
            }
            events.reset(track);
            for (unsigned i = 0; i < 5; ++i)
                require(track.transformAnimations[i].clock.flags == prepared[i].clock.flags &&
                            track.transformAnimations[i].clock.speed == prepared[i].clock.speed &&
                            track.transformAnimations[i].clock.time == prepared[i].clock.time,
                        "Race restart did not restore initialized animations");
        }
        unsigned authored = 0;
        for (const auto &course : trackCatalog) {
            auto track = loadTrack(argv[2], course.model, course.spline);
            TrackEvents events;
            events.prepare(track);
            for (const auto &[source, trigger] : track.triggers) {
                if (trigger.type != 105 && trigger.type != 312 && trigger.type != 304)
                    continue;
                events.reset(track);
                require(track.nodeFlags.count(trigger.target), "Missing authored animation event node");
                std::unordered_set<uint32_t> targets;
                std::function<void(uint32_t)> collect = [&](uint32_t node) {
                    targets.insert(node);
                    const auto children = track.nodeChildren.find(node);
                    if (children != track.nodeChildren.end())
                        for (auto child : children->second)
                            collect(child);
                };
                collect(trigger.target);
                unsigned channels = 0;
                for (const auto &channel : track.transformAnimations)
                    if (targets.count(track.animationTargets[channel.target].source)) {
                        ++channels;
                        if (trigger.type != 304)
                            require(!(channel.clock.flags & 0x10000000), "Collapse animation starts enabled");
                    }
                require(channels > 0, "Authored animation target has no decoded channels");
                for (const auto &[mesh, head] : track.meshTriggerHeads)
                    events.process(track, mesh, trigger.center, trigger.center, 200, true, 0);
                require(events.disabled.count(source), "Authored animation event failed to activate");
                bool moved = false;
                for (unsigned frame = 0; frame < 120; ++frame) {
                    updateTrackTransformAnimations(track, 1.0 / 60);
                    for (unsigned i = 0; i < track.animationTargets.size(); ++i)
                        if (targets.count(track.animationTargets[i].source))
                            for (unsigned j = 0; j < 16; ++j)
                                moved |= std::abs(track.animationTargets[i].local.m[j] -
                                                  events.initialTargets[i].m[j]) > 1e-4f;
                    if (moved)
                        break; // Check collision while displaced, before a loop returns to its start.
                }
                if (!moved) {
                    for (const auto &channel : track.transformAnimations)
                        if (targets.count(track.animationTargets[channel.target].source))
                            std::cerr << "NO_MOVE model=" << course.model << " type=" << trigger.type
                                      << " flags=" << channel.clock.flags << " speed=" << channel.clock.speed
                                      << " time=" << channel.clock.time << " end=" << channel.clock.end << '\n';
                    throw std::runtime_error("Authored event produced no scenery movement");
                }
                CollisionWorld world(track.collision);
                world.updateTransforms(track.animatedWorldTransforms);
                unsigned collisionChecks = 0;
                for (const auto &triangle : track.collision) {
                    if (triangle.transformNode < 0)
                        continue;
                    const auto &node = track.transformNodes.at(triangle.transformNode);
                    if (!targets.count(node.source))
                        continue;
                    const auto matrix = track.animatedWorldTransforms.at(triangle.transformNode) *
                                        triangle.inverseBind;
                    const auto a = matrix.point(triangle.gameVertices[0]),
                               b = matrix.point(triangle.gameVertices[1]),
                               c = matrix.point(triangle.gameVertices[2]);
                    const auto normal = normalize(cross(b - a, c - a));
                    if (length(normal) < .5f)
                        continue;
                    const auto center = (a + b + c) * (1.f / 3);
                    const auto hit = world.raycastGame(center + normal * 2, normal * -1, 4, true,
                                                       triangle.meshId);
                    require(hit.hit, "Event collision failed to follow moved geometry");
                    ++collisionChecks;
                    break;
                }
                std::cout << "EVENT model=" << course.model << " type=" << trigger.type
                          << " channels=" << channels << " moved=1 collisionChecks=" << collisionChecks << '\n';
                ++authored;
            }
            events.reset(track);
        }
        require(rows == 30 && authored == 4, "Incomplete animation event coverage");
        std::cout << "PASS 30 retail animation event states; hierarchy, disabled channels, local-only gate, "
                     "race restart; 4 authored animation events move scenery with collision refit\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
