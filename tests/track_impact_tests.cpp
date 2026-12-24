#include "mirror_track.hpp"
#include "track_events.hpp"
#include "track_impact.hpp"
#include "tracks.hpp"
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 4, "track_impact_tests exe oracle assets");
        std::ifstream input(argv[2]);
        unsigned pod, type, seed, count = 0;
        double dt;
        while (input >> pod >> type >> dt >> seed) {
            float thrust, force, total, pitch;
            uint32_t flags, finalSeed;
            std::array<float, 6> expectedDamage;
            input >> thrust >> force >> flags >> finalSeed >> total;
            for (auto &v : expectedDamage)
                input >> v;
            input >> pitch;
            require(bool(input), "Truncated track impact oracle");
            auto stats = readPodStats(argv[1], pod);
            SpeedState speed;
            speed.flags0 = 0x20;
            speed.flags1 = 0;
            speed.accelThrust = .8f;
            HeatState heat;
            EngineDamageState damage;
            OriginalRandom random{seed};
            float actualForce = 0;
            const auto sound = applyOriginalTrackImpact(speed.accelThrust, type, dt, random, [&](float f) {
                actualForce = f;
                applyOriginalHitDamage(speed, heat, damage, stats, {0x54323031, f}, random, 0, true, false,
                                       nullptr, 200, true);
            });
            auto near = [](float a, float b) { return std::abs(a - b) < .00005f; };
            require(near(speed.accelThrust, thrust) && actualForce == force && speed.flags0 == flags &&
                        random.state == finalSeed && near(damage.totalDamage, total) &&
                        near(sound.pitch, pitch) && sound.sound == 57 && sound.priority == 6 &&
                        sound.minDistance == 10 && sound.maxDistance == 500,
                    "Retail track impact damage/thrust/audio mismatch");
            for (unsigned i = 0; i < 6; ++i)
                require(near(damage.damage[i], expectedDamage[i]), "Retail obstacle part damage mismatch");
            ++count;
        }
        require(count == 40, "Missing track impact cases");
        for (unsigned kind : {100u, 102u, 201u, 202u, 212u}) {
            Track track;
            track.nodeFlags[9] = {7, 0x116, 53349};
            TrackTrigger trigger;
            trigger.source = 1;
            trigger.target = 9;
            trigger.type = uint16_t(kind);
            trigger.width = trigger.height = 20;
            trigger.direction = {1, 0, 0};
            track.triggers[1] = trigger;
            track.meshTriggerHeads[77] = 1;
            track.triggerInitializationHeads = {1};
            TrackEvents events;
            events.prepare(track);
            const bool gated = kind == 100 || kind == 202 || kind == 212;
            const uint32_t expected = kind == 201 ? 0x114 : kind == 202 || kind == 212 ? 0x112 : 0x116;
            const auto found = events.flags->collision.find(9);
            require((found == events.flags->collision.end() ? 0x116 : found->second) == expected,
                    "Obstacle startup collision mask incorrect");
            unsigned hits = 0;
            const Vec3 previous{1, 0, 0}, current{-1, 0, 0};
            events.process(track, 77, current, previous, 149.99f, true, 0, [&](unsigned) { ++hits; });
            require(hits == unsigned(!gated), "Obstacle speed gate incorrect");
            events.process(track, 77, current, previous, 150, true, 0, [&](unsigned) { ++hits; });
            events.process(track, 77, current, previous, 200, false, 0, [&](unsigned) { ++hits; });
            require(hits == 1 && events.flags->visual.at(9) == 4 &&
                        events.flags->collision.at(9) == (expected & ~2u),
                    "Broken obstacle repeated or retained visibility/collision");
            events.reset(track);
            require(events.disabled.empty() && events.flags->visual.empty(), "Obstacle failed to reset");
        }
        unsigned authored = 0;
        for (const auto &course : trackCatalog) {
            auto track = loadTrack(argv[3], course.model, course.spline);
            for (unsigned mirror = 0; mirror < 2; ++mirror) {
                if (mirror)
                    mirrorTrack(track);
                TrackEvents events;
                events.prepare(track);
                for (const auto &[source, trigger] : track.triggers) {
                    if (!breakableTrackTrigger(trigger.type))
                        continue;
                    events.reset(track);
                    Vec3 previous = trigger.center, current = trigger.center;
                    if (trigger.type == 102) {
                        const auto normal = normalize(Vec3{trigger.direction.x, trigger.direction.y, 0});
                        const auto offset = normal * std::min(1.f, trigger.width * .1f);
                        previous = previous - offset;
                        current = current + offset;
                    }
                    require(triggerInRange(trigger, current, previous),
                            "Authored obstacle range setup failed");
                    for (const auto &[mesh, head] : track.meshTriggerHeads) {
                        bool bound = false;
                        for (auto at = head; at; at = track.triggers.at(at).next)
                            bound |= at == source;
                        if (bound)
                            events.process(track, mesh, current, previous, 200, true, 0);
                    }
                    require(events.disabled.count(source),
                            "Authored obstacle did not break through surface binding");
                    if (trigger.target) {
                        require(track.nodeFlags.count(trigger.target), "Missing authored obstacle target");
                        require(!(events.flags->visual.at(trigger.target) & 3) &&
                                    !(events.flags->collision.at(trigger.target) & 2),
                                "Authored obstacle retained visual/collision flags");
                    }
                    ++authored;
                }
                events.reset(track);
            }
        }
        require(authored == 270, "Incomplete authored obstacle coverage");
        std::cout
            << "PASS 40 retail obstacle impacts: damage parts, thrust, RNG/audio order; startup masks, "
               "speed gates, swept break, shared one-shot and reset; 135 authored obstacles plus mirrors\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
