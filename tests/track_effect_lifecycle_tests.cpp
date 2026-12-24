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
        require(argc == 4, "track_effect_lifecycle_tests assets executable oracle");
        const auto block = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        TrackObstacleEffects effects;
        effects.assets[0] = parseTrackEffect(block.asset(252, 2, 1), textures);
        effects.assets[1] = parseTrackEffect(block.asset(251, 2, 1), textures);
        std::ifstream in(argv[3]);
        require(bool(in), "Missing lifecycle oracle");
        unsigned type, flags, follow, alpha, count = 0, previousType = 0;
        float elapsed;
        while (in >> type >> flags >> elapsed >> follow >> alpha) {
            Mat4 expected;
            for (auto &v : expected.m)
                in >> v;
            require(bool(in), "Truncated lifecycle oracle");
            if (type != previousType) {
                effects.reset();
                previousType = type;
            }
            const auto slot = obstacleEffectSlot(type);
            if (elapsed < 0) {
                effects.active.clear(); // Retain the shared model's preceding basis.
                TrackTrigger trigger;
                trigger.type = type;
                trigger.source = count + 1;
                trigger.center = {11, 22, 33};
                effects.start(trigger, {&effects, {110, 220, 330}, {0, 1, 0}, flags});
                require(effects.active.size() == 1, "Effect did not activate");
                require(bool(effects.active[0].owner) == bool(follow), "Wrong follow policy");
            } else {
                effects.active[0].elapsed = elapsed;
                effects.place([&](const void *owner, TrackTriggerActor &actor) {
                    require(owner == &effects, "Wrong racer identity");
                    actor.position = {100, 200, 300};
                    actor.forward = {.6f, .8f, 0};
                    return true;
                });
                require(std::abs(effects.slots[slot].alpha * 255 - alpha) < .01f, "Fade differs from retail");
            }
            for (unsigned i = 0; i < 16; ++i)
                require(std::abs(effects.slots[slot].placement.m[i] - expected.m[i]) < .001f,
                        "Effect placement differs from retail");
            ++count;
        }
        require(count == 60, "Incomplete lifecycle comparisons");
        effects.reset();
        TrackTrigger first, second;
        first.type = 100;
        first.source = 1;
        second.type = 202;
        second.source = 2;
        effects.start(first, {});
        effects.start(second, {});
        effects.animate(.1);
        effects.tick(.1);
        require(effects.active.size() == 2 && effects.slots[0].visible && effects.slots[1].visible,
                "Independent slots lost an effect");
        first.source = 3;
        effects.start(first, {});
        require(effects.active.size() == 3, "Overlapping shared-slot object discarded");
        auto fresh = parseTrackEffect(block.asset(252, 2, 1), textures);
        restartTrackEffect(fresh);
        updateTrackTransformAnimations(fresh, 0);
        for (size_t i = 0; i < fresh.animationTargets.size(); ++i)
            for (unsigned n = 0; n < 16; ++n)
                require(std::abs(fresh.animationTargets[i].local.m[n] -
                                 effects.assets[0].animationTargets[i].local.m[n]) < 1e-5f,
                        "Restart displayed the preceding debris pose");
        for (unsigned i = 0; i < 1200 && !effects.active.empty(); ++i) {
            effects.animate(1.0 / 120);
            effects.tick(1.0 / 120);
        }
        require(effects.active.empty() && !effects.slots[0].visible && !effects.slots[1].visible,
                "Completed effects remain visible");
        unsigned obstacles = 0, courses = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[1], entry.model, entry.spline);
            const auto course = readCourseRaceInfo(argv[2], entry.model, entry.spline);
            for (int mirrored = 0; mirrored < 2; ++mirrored) {
                if (mirrored)
                    mirrorTrack(track);
                effects.assets = loadObstacleEffects(argv[1], course.planet, track, mirrored);
                effects.reset();
                TrackEvents events;
                events.prepare(track);
                events.breakEffect = [&](const TrackTrigger &trigger, const TrackTriggerActor &actor) {
                    effects.start(trigger, actor);
                };
                for (const auto &[source, trigger] : track.triggers) {
                    if (!breakableTrackTrigger(trigger.type))
                        continue;
                    uint32_t mesh = 0;
                    for (const auto &[candidate, head] : track.meshTriggerHeads)
                        for (auto p = head; p; p = track.triggers.at(p).next)
                            if (p == source)
                                mesh = candidate;
                    require(mesh != 0, "Obstacle has no surface binding");
                    events.reset(track);
                    effects.reset();
                    Vec3 current = trigger.center, previous = current;
                    if (trigger.type == 102) {
                        current = current + trigger.direction * 1;
                        previous = previous - trigger.direction * 1;
                    }
                    // Try both crossing directions; only the authored side triggers102.
                    events.process(track, mesh, current, previous, 200, true, 0, {}, {&effects});
                    if (!events.disabled.count(source))
                        events.process(track, mesh, previous, current, 200, true, 0, {}, {&effects});
                    require(events.disabled.count(source), "Authored obstacle did not activate");
                    const auto found = std::find_if(effects.active.begin(), effects.active.end(),
                                                    [sourceId = source](const auto &e) {
                                                        return e.source == sourceId;
                                                    });
                    require(found != effects.active.end(), "Obstacle activated without its effect");
                    require(effects.slots[obstacleEffectSlot(trigger.type)].visible,
                            "Activated effect hidden");
                    const auto before = effects.active.size();
                    events.process(track, mesh, current, previous, 200, true, 0, {}, {&effects});
                    require(effects.active.size() == before, "Repeated obstacle contact duplicated FX");
                    ++obstacles;
                }
                ++courses;
            }
        }
        std::cout << "PASS " << count << " retail placement/fade states; shared/independent slot expiry; "
                  << obstacles << " authored obstacle activations across " << courses
                  << " normal/mirrored courses\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
