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
        require(argc == 4, "track_quake_tests assets executable oracle");
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        const auto asset = parseTrackEffect(models.asset(306, 2, 1), textures);
        std::ifstream in(argv[3]);
        require(bool(in), "Missing quake fixture");
        char op;
        unsigned count = 0;
        while (in >> op) {
            Track track;
            TrackTrigger t;
            t.source = 1;
            t.target = 10;
            t.type = 306;
            t.width = t.height = 20;
            t.direction = {1, 0, 0};
            track.triggers[1] = t;
            track.triggerInitializationHeads = {1};
            TrackEvents events;
            if (op == 'G') {
                uint32_t seed, flags, rng;
                in >> seed >> flags >> rng;
                OriginalRandom random{seed};
                events.prepare(track);
                events.randomizeLapGates(track, random);
                const auto found = events.lapFlags.find(1);
                require((36u | (found == events.lapFlags.end() ? 0 : found->second)) == flags &&
                            random.state == rng,
                        "Quake lap RNG differs");
            } else {
                unsigned kind, pose, emitted, flags, visual, collision, started, stopped, freed;
                float elapsed, expectedTime;
                in >> kind >> pose >> emitted >> elapsed >> flags >> expectedTime >> visual >> collision >>
                    started >> stopped >> freed;
                Mat4 expected;
                for (auto &v : expected.m)
                    in >> v;
                track.triggers[1].type = kind;
                track.nodeFlags[10] = {7, 0x116, 53349};
                track.nodeFlags[20] = {7, 0x116, 12388};
                track.nodeChildren[10] = {20};
                track.nodeFirstMeshBounds[20] = {Vec3{-2, -4, -6}, Vec3{8, 10, 12}};
                ModelTransformNode node;
                node.source = 10;
                if (pose) {
                    node.local.m[0] = node.local.m[5] = 0;
                    node.local.m[1] = 2;
                    node.local.m[4] = -3;
                    node.local.m[10] = 4;
                }
                node.local.m[12] = 10;
                node.local.m[13] = 20;
                node.local.m[14] = 30;
                track.transformNodes = {node};
                events.prepare(track);
                events.disabled.insert(1);
                events.created.insert(1);
                events.quakes.push_back({1, elapsed, bool(emitted)});
                TrackObstacleEffects effects;
                const auto slot = obstacleEffectSlot(kind);
                effects.assets[slot] = asset;
                effects.reset();
                auto &state = effects.slots[slot];
                state.visible = true;
                state.placement.m[0] = 2;
                state.placement.m[5] = 3;
                state.placement.m[10] = 4;
                state.placement.m[12] = 9;
                state.placement.m[13] = 8;
                state.placement.m[14] = 7;
                if (emitted)
                    effects.active.push_back({kind, 1, nullptr, elapsed});
                unsigned begins = 0, ends = 0;
                events.quakeEffect = [&](const TrackTrigger &trigger, bool begin) {
                    begins += begin;
                    ends += !begin;
                    effects.quake(trigger, begin ? trackFirstMeshCenter(track, trigger.target) : Vec3{},
                                  begin);
                };
                events.tickQuakes(track, 0);
                require(begins == started && ends == stopped && events.quakes.empty() == bool(freed),
                        "Quake phase threshold differs");
                if (!events.quakes.empty())
                    require(events.quakes[0].elapsed == expectedTime &&
                                events.quakes[0].emitted == bool(flags & 4),
                            "Quake clock differs");
                const auto v = events.flags->visual.find(10), c = events.flags->collision.find(10);
                require((v == events.flags->visual.end() ? 7 : v->second) == visual &&
                            (c == events.flags->collision.end() ? 0x116 : c->second) == collision,
                        "Quake target flags differ");
                for (unsigned i = 0; i < 16; ++i)
                    require(std::abs(state.placement.m[i] - expected.m[i]) < .0001f,
                            "First-mesh quake placement differs from retail");
            }
            require(bool(in), "Truncated quake fixture");
            ++count;
        }
        require(count == 48, "Incomplete quake oracle");
        unsigned volumes = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[1], entry.model, entry.spline);
            if (std::none_of(track.triggers.begin(), track.triggers.end(),
                             [](const auto &item) { return quakeTrackEffect(item.second.type); }))
                continue;
            const auto info = readCourseRaceInfo(argv[2], entry.model, entry.spline);
            for (unsigned mirrored = 0; mirrored < 2; ++mirrored) {
                if (mirrored)
                    mirrorTrack(track);
                TrackEvents events;
                events.prepare(track, info.planet);
                TrackObstacleEffects effects;
                effects.assets = loadObstacleEffects(argv[1], info.planet, track, mirrored);
                effects.prepareAttachments(track, info.planet);
                events.quakeEffect = [&](const TrackTrigger &t, bool begin) {
                    effects.quake(t, begin ? trackFirstMeshCenter(track, t.target) : Vec3{}, begin);
                };
                for (const auto &[source, t] : track.triggers) {
                    if (!quakeTrackEffect(t.type))
                        continue;
                    events.reset(track);
                    effects.reset();
                    OriginalRandom random{42};
                    events.randomizeLapGates(track, random);
                    auto &trigger = track.triggers.at(source);
                    const auto next = trigger.next;
                    trigger.next = 0;
                    events.specialHead = source;
                    auto enter = [&, center = t.center](bool local, unsigned lap) {
                        events.process(track, globalTrackTriggerToken, center, center, 200, local, lap);
                    };
                    enter(true, 0);
                    enter(false, 2);
                    require(events.quakes.empty(), "Quake ignored first-lap/local gates");
                    enter(true, 2);
                    enter(true, 2);
                    require(events.quakes.size() == 1 && events.disabled.count(source), "Quake activation");
                    const auto slot = obstacleEffectSlot(t.type);
                    events.tickQuakes(track, 1.5);
                    require(effects.active.empty() && !events.flags->visual.count(t.target),
                            "Quake removed scenery before its delay");
                    events.tickQuakes(track, 1.0 / 120);
                    require(effects.active.size() == 1 && effects.slots[slot].visible &&
                                !(events.flags->visual.at(t.target) & 3) &&
                                !(events.flags->collision.at(t.target) & 2),
                            "Quake did not replace target");
                    stopTrackEffect(effects.assets[slot]);
                    effects.tick(0);
                    require(effects.active.size() == 1, "Quake incorrectly used animation completion");
                    events.tickQuakes(track, 2.2f);
                    require(effects.active.size() == 1, "Quake expired at equal boundary");
                    events.tickQuakes(track, 1.0 / 120);
                    require(effects.active.empty() && events.quakes.empty() && !effects.slots[slot].visible &&
                                events.disabled.count(source),
                            "Quake expiry/repeat suppression");
                    events.reset(track);
                    require(!events.flags->visual.count(t.target) && !events.disabled.count(source),
                            "Race restart retained destroyed scenery");
                    trigger.next = next;
                    ++volumes;
                }
            }
        }
        require(volumes == 10, "Missing authored quake volumes");
        std::cout << "PASS " << count << " retail timing/bounds/removal/RNG states; " << volumes
                  << " normal/mirrored volumes, local/lap gates, delayed collision removal, fixed expiry and "
                     "reset\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
