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
        require(argc == 4, "attached_track_effect_tests assets executable oracle");
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textures = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        std::ifstream in(argv[3]);
        require(bool(in), "Missing attachment oracle");
        unsigned kind, pose, phase, flags, visual, count = 0;
        Track track;
        TrackEvents events;
        TrackObstacleEffects effects;
        while (in >> kind >> pose >> phase >> flags >> visual) {
            Mat4 expected;
            for (auto &v : expected.m)
                in >> v;
            if (!phase) {
                track = {};
                TrackTrigger t;
                t.source = 1;
                t.target = 10;
                t.type = kind;
                track.triggers[1] = t;
                track.triggerInitializationHeads = {1};
                ModelTransformNode node;
                node.source = 10;
                if (pose) {
                    node.local.m[0] = node.local.m[5] = 0;
                    node.local.m[1] = 2;
                    node.local.m[4] = -3;
                    node.local.m[10] = 4;
                }
                node.local.m[12] = 101;
                node.local.m[13] = 202;
                node.local.m[14] = 303;
                track.transformNodes = {node};
                events.prepare(track);
                effects.assets = {};
                effects.assets[attachedEffectSlot(kind)] =
                    parseTrackEffect(models.asset(kind == 208 ? 308 : 155, 2, 1), textures);
                effects.prepareAttachments(track, kind == 208 ? 0 : 2);
            } else {
                auto &matrix = track.transformNodes[0].local;
                matrix.m[12] = 404;
                matrix.m[13] = 505;
                matrix.m[14] = 606;
                effects.placeAttachments(track);
            }
            require(bool(in) && bool(flags & 1) == bool(events.disabled.count(1)) && (visual & 3) == 3 &&
                        effects.attachments.size() == 1,
                    "Attachment initialization state differs");
            const auto &matrix = effects.attachments[0].placement;
            for (unsigned i = 0; i < 16; ++i)
                require(matrix.m[i] == expected.m[i], "Attachment local matrix differs from retail");
            ++count;
        }
        require(count == 12, "Incomplete attachment fixture");
        unsigned instances = 0, followers = 0, moving = 0;
        for (const auto &entry : trackCatalog) {
            auto course = loadTrack(argv[1], entry.model, entry.spline);
            if (std::none_of(course.triggers.begin(), course.triggers.end(),
                             [](const auto &item) { return attachedTrackEffect(item.second.type); }))
                continue;
            const auto info = readCourseRaceInfo(argv[2], entry.model, entry.spline);
            for (unsigned mirrored = 0; mirrored < 2; ++mirrored) {
                if (mirrored)
                    mirrorTrack(course);
                TrackEvents state;
                state.prepare(course, info.planet);
                TrackObstacleEffects scenery;
                scenery.assets = loadObstacleEffects(argv[1], info.planet, course, mirrored);
                scenery.prepareAttachments(course, info.planet);
                const auto initial = scenery.attachments;
                require(!initial.empty(), "Missing authored attachments");
                std::cout << "ATTACHED course=" << entry.model << " planet=" << info.planet
                          << " mirror=" << mirrored << " instances=" << initial.size() << '\n';
                for (const auto &a : initial) {
                    require(!scenery.standalone[a.slot] && scenery.slots[a.slot].visible,
                            "Attached root duplicated or hidden at startup");
                    const auto &t = course.triggers.at(a.source);
                    require(state.disabled.count(a.source) == (t.type == 310),
                            "Wrong static/following description state");
                    if (a.follows) {
                        ++followers;
                        for (const auto &channel : course.transformAnimations)
                            if (!(channel.clock.flags & 0x80000000) &&
                                course.animationTargets[channel.target].source == a.target)
                                require(channel.clock.speed == 1 && channel.clock.time == 0,
                                        "Attached target animation was not started");
                    }
                }
                for (unsigned frame = 0; frame < 120; ++frame) {
                    updateTrackTransformAnimations(course, 1.0 / 120);
                    scenery.animate(1.0 / 120);
                    scenery.placeAttachments(course);
                    for (unsigned i = 0; i < scenery.attachments.size(); ++i) {
                        const auto &a = scenery.attachments[i];
                        const auto expected =
                            a.follows ? trackEffectTargetTransform(course, a.target) : initial[i].placement;
                        for (unsigned n = 0; n < 16; ++n)
                            require(a.placement.m[n] == expected.m[n], "Authored attachment drift");
                    }
                }
                for (unsigned i = 0; i < scenery.attachments.size(); ++i) {
                    bool changed = false;
                    for (unsigned n = 0; n < 16; ++n)
                        changed |= scenery.attachments[i].placement.m[n] != initial[i].placement.m[n];
                    moving += changed;
                }
                // Root placement/visibility and clocks are shared with breakable effects.
                const unsigned slot = initial[0].slot;
                if (slot == 0) {
                    TrackTrigger impact;
                    impact.type = 102;
                    impact.source = 9000;
                    impact.center = {11, 22, 33};
                    scenery.start(impact, {nullptr, {}, {}, 0x80});
                    require(scenery.slots[0].placement.m[0] == 8, "Shared asteroid root scale lost");
                    stopTrackEffect(scenery.assets[0]);
                    scenery.tick(0);
                    require(!scenery.slots[0].visible, "Shared root still visible after expiry");
                }
                state.reset(course);
                scenery.reset();
                scenery.placeAttachments(course);
                for (unsigned i = 0; i < initial.size(); ++i) {
                    const auto &a = scenery.attachments[i];
                    require(scenery.slots[a.slot].visible, "Restart failed to restore attached root");
                    for (unsigned n = 0; n < 16; ++n)
                        require(a.placement.m[n] == initial[i].placement.m[n],
                                "Restart retained attachment motion");
                }
                instances += unsigned(initial.size());
            }
        }
        require(instances == 36 && followers == 24 && moving > 0, "Incomplete authored attachment coverage");
        std::cout
            << "PASS " << count << " retail attachment states; " << instances
            << " normal/mirrored instances, " << followers << " followers, " << moving
            << " moving after one second; direct animation start, static placement, shared roots and reset\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
