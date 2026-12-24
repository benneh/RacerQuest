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
        require(argc == 4, "track_replacement_tests assets executable oracle");
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        TrackObstacleEffects effects;
        effects.assets[2] = parseTrackEffect(models.asset(196, 2, 1), textures);
        effects.assets[3] = parseReplacementScenery(models.asset(197, 2, 1), textures, 1);
        effects.assets[4] = parseReplacementScenery(models.asset(197, 2, 1), textures, 0);
        require(!effects.assets[3].meshes.empty() && !effects.assets[4].meshes.empty(),
                "Missing static scenery variant");
        Track track;
        TrackTrigger trigger;
        trigger.source = 1;
        trigger.target = 10;
        trigger.type = 108;
        trigger.center = {11, 22, 33};
        track.triggers[1] = trigger;
        track.triggerInitializationHeads = {1};
        effects.prepareAttachments(track, 1);
        std::ifstream in(argv[3]);
        require(bool(in), "Missing replacement oracle");
        unsigned count = 0, consumed = 0;
        effects.consumed = [&](uint32_t) { ++consumed; };
        char op;
        while (in >> op) {
            if (op == 'S') {
                unsigned available, interrupted, targetFlags, wrapperFlags;
                Vec3 delta;
                in >> available >> delta.x >> delta.y >> delta.z >> interrupted >> targetFlags >>
                    wrapperFlags;
                Mat4 expected;
                for (auto &v : expected.m)
                    in >> v;
                effects.reset();
                consumed = 0;
                if (!available) {
                    effects.active.push_back({108, 99});
                    restartTrackEffect(effects.assets[2]);
                }
                effects.replace(trigger, delta);
                require(consumed == interrupted && targetFlags == 4 && wrapperFlags == 4 &&
                            effects.active.size() == 1 && effects.slots[2].visible &&
                            effects.replacements[0].broken && !effects.replacements[0].visible,
                        "Replacement activation/interruption differs");
                for (unsigned i = 0; i < 16; ++i)
                    require(std::abs(effects.slots[2].placement.m[i] - expected.m[i]) < 1e-6f &&
                                effects.replacements[0].placement.m[i] == effects.slots[2].placement.m[i],
                            "Replacement pose differs from retail");
            } else {
                unsigned flags, wrapperFlags, fxFlags, freed;
                in >> flags >> wrapperFlags >> fxFlags >> freed;
                const auto before = consumed;
                for (unsigned i = 0; i < 600 && !effects.active.empty(); ++i) {
                    effects.animate(1.0 / 120);
                    effects.tick(1.0 / 120);
                }
                require(flags == 1 && (wrapperFlags & 3) == 3 && !(fxFlags & 3) && freed &&
                            consumed == before + 1 && effects.active.empty() && !effects.slots[2].visible &&
                            effects.replacements[0].visible && effects.replacements[0].broken,
                        "Replacement did not restore changed static object");
            }
            require(bool(in), "Truncated replacement fixture");
            ++count;
        }
        require(count == 24, "Incomplete replacement comparisons");
        unsigned authored = 0, inert = 0;
        for (const auto &entry : trackCatalog) {
            auto course = loadTrack(argv[1], entry.model, entry.spline);
            const auto info = readCourseRaceInfo(argv[2], entry.model, entry.spline);
            for (unsigned mirrored = 0; mirrored < 2; ++mirrored) {
                if (mirrored)
                    mirrorTrack(course);
                TrackEvents events;
                events.prepare(course, info.planet);
                TrackObstacleEffects scene;
                scene.assets = loadObstacleEffects(argv[1], info.planet, course, mirrored);
                scene.prepareAttachments(course, info.planet);
                scene.consumed = [&](uint32_t source) { events.created.erase(source); };
                events.replacementEffect = [&](const TrackTrigger &t, Vec3 delta) {
                    scene.replace(t, delta);
                };
                for (const auto &[source, t] : course.triggers) {
                    const bool noop = t.type == 107 || t.type == 301 || t.type == 503;
                    if (t.type != 108 && !noop)
                        continue;
                    events.reset(course);
                    scene.reset();
                    auto &actual = course.triggers.at(source);
                    const auto next = actual.next;
                    actual.next = 0;
                    events.specialHead = source;
                    if (noop) {
                        const auto before = events.disabled;
                        events.process(course, globalTrackTriggerToken, t.center + Vec3{0, 0, t.height + 10},
                                       {}, 200, true, 0);
                        require(events.created.count(source) && events.disabled == before,
                                "Inert handler skipped generic creation");
                        for (const auto &channel : course.transformAnimations)
                            if (!(channel.clock.flags & 0x80000000) &&
                                course.animationTargets[channel.target].source == t.target)
                                require(channel.clock.time == 0 && channel.clock.speed == 0,
                                        "Inert handler failed to reset direct animation");
                        ++inert;
                    } else {
                        auto enter = [&, center = t.center](Vec3 delta) {
                            events.process(course, globalTrackTriggerToken, center, center - delta, 200, true,
                                           0);
                        };
                        enter({1, 2, 0});
                        const auto hidden = events.flags->visual.find(t.target);
                        require(events.disabled.count(source) &&
                                    (!t.target || (hidden != events.flags->visual.end() && !(hidden->second & 3))) &&
                                    !events.flags->collision.count(t.target),
                                "Replacement target flags");
                        enter({3, 4, 0});
                        require(scene.active.size() == 1, "Repeated contact restarted replacement");
                        for (unsigned i = 0; i < 600 && !scene.active.empty(); ++i) {
                            scene.animate(1.0 / 120);
                            scene.tick(1.0 / 120);
                        }
                        require(scene.active.empty() && events.disabled.count(source) &&
                                    !events.created.count(source),
                                "Replacement consumption");
                        const auto changed =
                            std::find_if(scene.replacements.begin(), scene.replacements.end(),
                                         [id = source](const auto &r) { return r.source == id; });
                        require(changed != scene.replacements.end() && changed->visible && changed->broken,
                                "Authored static replacement missing");
                        const auto expected = replacementPlacement(t, {1, 2, 0}, mirrored);
                        for (unsigned i = 0; i < 16; ++i)
                            require(std::abs(changed->placement.m[i] - expected.m[i]) < 1e-5f,
                                    "Mirrored replacement pose mismatch");
                        events.reset(course);
                        scene.reset();
                        require(!events.disabled.count(source) && !events.flags->visual.count(t.target) &&
                                    !changed->broken && changed->visible,
                                "Replacement restart");
                        ++authored;
                    }
                    actual.next = next;
                }
                // Exercise interruption with two real wrappers, not only a fake old owner.
                if (scene.replacements.size() > 1) {
                    scene.reset();
                    const auto a = scene.replacements[0].source, b = scene.replacements[1].source;
                    scene.replace(course.triggers.at(a), {1, 0, 0});
                    scene.replace(course.triggers.at(b), {0, 1, 0});
                    require(scene.replacements[0].visible && scene.replacements[0].broken &&
                                !scene.replacements[1].visible && scene.active.size() == 1 &&
                                scene.active[0].source == b,
                            "Interrupted wrapper not restored");
                }
            }
        }
        require(authored == 52 && inert == 8, "Missing authored replacement/inert descriptions");
        std::cout << "PASS " << count << " retail replacement states; " << authored
                  << " normal/mirrored hazards, shared interruption, changed-object restoration, collision "
                     "preservation and reset; "
                  << inert << " inert descriptions retain generic animation reset\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
