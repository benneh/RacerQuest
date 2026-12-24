#include "physics.hpp"
#include "track_effects.hpp"
#include "track_events.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "placed_track_effect_tests assets executable oracle");
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        TrackObstacleEffects effects;
        effects.assets[0] = parseTrackEffect(models.asset(296, 2, 1), textures);
        effects.assets[5] = parseTrackEffect(models.asset(311, 2, 1), textures);
        unsigned rearmed = 0;
        effects.rearm = [&](uint32_t) { ++rearmed; };
        std::ifstream in(argv[3]);
        require(bool(in), "Missing placed effect oracle");
        char op;
        unsigned kind, count = 0;
        while (in >> op >> kind) {
            const auto slot = obstacleEffectSlot(kind);
            if (op == 'S') {
                unsigned available, pose, started, freed, disabled;
                in >> available >> pose >> started >> freed >> disabled;
                Mat4 expected;
                for (auto &v : expected.m)
                    in >> v;
                effects.reset();
                if (!available) {
                    restartTrackEffect(effects.assets[slot]);
                    require(!trackEffectDone(effects.assets[slot]), "Fresh effect unexpectedly complete");
                }
                Mat4 target;
                if (pose) {
                    target.m[0] = target.m[5] = 0;
                    target.m[1] = 2;
                    target.m[4] = -3;
                    target.m[10] = 4;
                }
                target.m[12] = 101;
                target.m[13] = 202;
                target.m[14] = 303;
                TrackTrigger trigger;
                trigger.type = kind;
                trigger.source = 1;
                const bool accepted = effects.startPlaced(trigger, target);
                require(accepted == bool(started) && accepted == bool(disabled & 1) &&
                            accepted != bool(freed),
                        "Placed effect availability differs");
                for (unsigned i = 0; i < 16; ++i)
                    require(effects.slots[slot].placement.m[i] == expected.m[i],
                            "Placed effect matrix differs");
                if (accepted) {
                    // A second description must wait without altering this effect.
                    trigger.source = 2;
                    require(!effects.startPlaced(trigger, {}), "Busy shared effect was replaced");
                    const auto placement = gameTransformToVR(target);
                    const auto stretch = trackEffectStretch(target);
                    for (const auto &mesh : effects.assets[slot].meshes)
                        for (const auto &vertex : mesh.vertices)
                            require(length(placement.point(vertex.p) - placement.point(mesh.center)) <=
                                        mesh.radius * stretch + .001f,
                                    "Placed effect culling bound too small");
                }
            } else if (op == 'F') {
                float elapsed;
                unsigned alpha;
                in >> elapsed >> alpha;
                effects.active.at(0).elapsed = elapsed;
                effects.place([](const void *, TrackTriggerActor &) { return false; });
                require(std::abs(effects.slots[slot].alpha * 255 - alpha) < .01f, "Placed fade differs");
            } else {
                require(op == 'R', "Unknown reference row");
                unsigned flags, visual, freed, stopped;
                in >> flags >> visual >> freed >> stopped;
                const auto before = rearmed;
                stopTrackEffect(effects.assets[slot]);
                effects.tick(0);
                require(!flags && !(visual & 3) && freed && stopped && effects.active.empty() &&
                            !effects.slots[slot].visible && rearmed == before + 1,
                        "Placed effect did not rearm on expiry");
            }
            require(bool(in), "Truncated placed fixture");
            ++count;
        }
        require(count == 28, "Incomplete placed fixture");
        unsigned authored = 0;
        for (const auto &course : trackCatalog) {
            auto track = loadTrack(argv[1], course.model, course.spline);
            if (std::none_of(track.triggers.begin(), track.triggers.end(),
                             [](const auto &entry) { return placedTrackEffect(entry.second.type); }))
                continue;
            const auto info = readCourseRaceInfo(argv[2], course.model, course.spline);
            for (unsigned mirrored = 0; mirrored < 2; ++mirrored) {
                if (mirrored)
                    mirrorTrack(track);
                effects.assets = loadObstacleEffects(argv[1], info.planet, track, mirrored);
                effects.reset();
                TrackEvents events;
                events.prepare(track, info.planet);
                effects.rearm = [&](uint32_t id) {
                    events.disabled.erase(id);
                    events.created.erase(id);
                };
                events.placedEffect = [&](const TrackTrigger &t) {
                    return effects.startPlaced(t, trackEffectTargetTransform(track, t.target));
                };
                for (const auto &[source, t] : track.triggers) {
                    if (!placedTrackEffect(t.type))
                        continue;
                    events.reset(track);
                    effects.reset();
                    require((events.flags->visual.at(t.target) & 3) == 0 &&
                                !events.flags->collision.count(t.target),
                            "Placed effect changed target collision or failed to hide it");
                    // Isolate this authored descriptor from neighbouring triggers.
                    auto &trigger = track.triggers.at(source);
                    const auto next = trigger.next;
                    trigger.next = 0;
                    events.specialHead = source;
                    auto enter = [&, center = t.center](bool local) {
                        events.process(track, globalTrackTriggerToken, center, center, 200, local, 0);
                    };
                    auto busy = t;
                    busy.source = 0;
                    require(effects.startPlaced(busy, {}), "Unable to occupy shared slot");
                    enter(true);
                    require(!events.disabled.count(source) && !events.created.count(source) &&
                                effects.active.size() == 1,
                            "Busy rejection consumed the authored trigger or retained its temporary object");
                    effects.reset();
                    if (t.type == 314) {
                        enter(false);
                        require(effects.active.empty(), "Nonlocal pod started314");
                    }
                    enter(t.type == 314);
                    require(effects.active.size() == 1 && events.disabled.count(source),
                            "Authored placed effect failed to activate");
                    enter(true);
                    require(effects.active.size() == 1, "Repeated contact duplicated placed effect");
                    const auto slot = obstacleEffectSlot(t.type);
                    for (unsigned frame = 0; frame < 3600 && !effects.active.empty(); ++frame) {
                        effects.animate(1.0 / 120);
                        effects.tick(1.0 / 120);
                    }
                    require(effects.active.empty() && !events.disabled.count(source) &&
                                !events.created.count(source),
                            "Authored placed effect failed to rearm");
                    enter(true);
                    require(effects.slots[slot].visible && effects.active.size() == 1,
                            "Second authored activation failed");
                    trigger.next = next;
                    ++authored;
                }
            }
        }
        require(authored == 42, "Missing normal/mirrored placed descriptions");
        std::cout << "PASS " << count << " retail availability/placement/fade/rearm states; " << authored
                  << " authored normal/mirrored activations, expiry/reuse, local gate, "
                     "shared-slot rejection, collision preservation and rotated culling bounds\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
