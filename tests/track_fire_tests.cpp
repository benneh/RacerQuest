#include "audio_mixer.hpp"
#include "track_events.hpp"
#include "track_fire.hpp"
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
        require(argc == 5, "track_fire_tests executable assets oracle sound-fixture");
        std::ifstream in(argv[3]);
        require(bool(in), "Missing fire oracle");
        unsigned count = 0;
        char op;
        uint32_t seed;
        while (in >> op >> seed) {
            if (op == 'C') {
                float elapsed, expectedElapsed;
                unsigned active, calls, flags;
                in >> elapsed >> active >> expectedElapsed >> calls >> flags;
                Track track;
                TrackTrigger t;
                t.source = 1;
                t.type = 203;
                t.width = t.height = 20;
                t.direction = {1, 0, 0};
                track.triggers[1] = t;
                track.meshTriggerHeads[77] = 1;
                TrackEvents events;
                events.prepare(track);
                events.fireTriggers[1] = {elapsed, bool(seed)};
                unsigned heard = 0, scheduled = 0;
                events.sound = [&](OriginalSoundRequest s) {
                    require(s.sound == 48 && s.priority == 7 && s.pitch == .25f && s.volume == 1,
                            "Fire trigger warning differs");
                    ++heard;
                };
                events.process(track, 77, {}, {}, 200, true, 0, [&](unsigned type) {
                    require(type == 106 && heard == scheduled + 1, "Fire trigger dispatch order");
                    ++scheduled;
                });
                const auto state = events.fireTriggers.at(1);
                require(bool(in) && state.active == bool(active & 1) && state.elapsed == expectedElapsed &&
                            heard == calls && scheduled == calls && flags == 32 && events.disabled.empty(),
                        "Fire cooldown differs from retail");
                ++count;
                continue;
            }
            TrackFirePool pool;
            for (unsigned i = 0; i < 8; ++i)
                pool.locations[i] = {float(i * 10), -float(i * 20), 50};
            OriginalRandom random{seed};
            SoundEvents warnings;
            VehicleSoundEvents bursts;
            SmokePool smoke;
            if (op == 'S') {
                float speed;
                unsigned mask;
                in >> speed >> mask;
                for (unsigned i = 0; i < 8; ++i)
                    pool.timers[i] = mask & (1 << i) ? 3 : -1;
                pool.schedule(speed, random,
                              [](float offset) { return Vec3{offset * 100, offset * 25, 200}; });
            } else {
                require(op == 'T', "Bad fixture operation");
                unsigned planet;
                double dt;
                in >> planet >> dt;
                pool.timers = {-1, 0, .0001f, .8f, std::nextafter(.8f, 1.f), 1, 4, 8};
                pool.tick(
                    planet, dt, random, [&](OriginalSoundRequest sound) { warnings.emit(sound); },
                    [&](OriginalSoundRequest sound, Vec3 at) {
                        bursts.emit(sound, at);
                        smoke.spawn(2, 0, 5, at, 5);
                    });
            }
            uint32_t rng;
            in >> rng;
            require(random.state == rng, "Fire RNG differs from retail");
            auto near = [&](float value) {
                float expected;
                in >> expected;
                if (!in || std::abs(value - expected) > .0001f)
                    throw std::runtime_error("Fire state differs, row=" + std::to_string(count));
            };
            for (float timer : pool.timers)
                near(timer);
            for (Vec3 p : pool.locations) {
                near(p.x);
                near(p.y);
                near(p.z);
            }
            if (op == 'T') {
                unsigned n;
                in >> n;
                require(n == warnings.count, "Wrong warning count");
                auto request = [&](const OriginalSoundRequest &s) {
                    unsigned sound, priority;
                    in >> sound >> priority;
                    require(s.sound == int(sound) && s.priority == int(priority), "Wrong fire sound");
                    near(s.pitch);
                    near(s.volume);
                };
                for (unsigned i = 0; i < n; ++i)
                    request(warnings.sounds[i]);
                in >> n;
                require(n == bursts.count, "Wrong burst count");
                for (unsigned i = 0; i < n; ++i) {
                    const auto &b = bursts.sounds[i];
                    request(b.request);
                    near(b.source.x);
                    near(b.source.y);
                    near(b.source.z);
                    require(smoke.states[i].active && smoke.states[i].type == 2 &&
                                smoke.states[i].lifetime == 5,
                            "Burst did not enter original smoke pool");
                }
                pool.tick(4, 1, random, [](OriginalSoundRequest) {}, [](OriginalSoundRequest, Vec3) {});
            }
            ++count;
        }
        require(count == 29, "Incomplete fire reference cases");
        unsigned volumes = 0, limited = 0;
        for (const auto &entry : trackCatalog) {
            auto track = loadTrack(argv[2], entry.model, entry.spline);
            TrackEvents events;
            events.prepare(track);
            for (const auto &[source, t] : track.triggers) {
                if (t.type != 106 && t.type != 203)
                    continue;
                uint32_t mesh = 0;
                for (const auto &[id, head] : track.meshTriggerHeads)
                    for (auto p = head; p; p = track.triggers.at(p).next)
                        if (p == source)
                            mesh = id;
                require(mesh, "Unbound fire trigger");
                if (t.type == 203) {
                    // Isolate the authored volume from other descriptions on its surface.
                    Track isolated;
                    auto copy = t;
                    copy.next = 0;
                    isolated.triggers[source] = copy;
                    isolated.meshTriggerHeads[mesh] = source;
                    TrackEvents timed;
                    timed.prepare(isolated);
                    unsigned heard = 0, scheduled = 0;
                    timed.sound = [&](OriginalSoundRequest s) { heard += s.sound == 48; };
                    auto enter = [&](bool local, Vec3 at) {
                        timed.process(isolated, mesh, at, at, 200, local, 0,
                                      [&](unsigned type) { scheduled += type == 106; });
                    };
                    enter(false, t.center);
                    require(!scheduled && timed.fireTriggers.empty(), "AI activated local fire");
                    enter(true, t.center);
                    enter(true, t.center);
                    require(scheduled == 1 && heard == 1, "First fire entry/repeated contact");
                    timed.tick(3);
                    enter(true, t.center);
                    require(scheduled == 1, "Fire cooldown accepted exact three-second boundary");
                    timed.tick(1.0 / 120);
                    enter(true, {t.center.x, t.center.y, t.center.z + t.height + 1});
                    require(scheduled == 1, "Fire triggered outside volume");
                    enter(true, t.center);
                    require(scheduled == 2 && heard == 2 && timed.disabled.empty(), "Fire did not rearm");
                    timed.reset(isolated);
                    enter(true, t.center);
                    require(scheduled == 3, "New race retained fire cooldown");
                    ++limited;
                    continue;
                }
                unsigned calls = 0;
                for (unsigned pass = 0; pass < 2; ++pass)
                    events.process(track, mesh, t.center, t.center, 200, true, 0,
                                   [&](unsigned type) { calls += type == 106; });
                require(calls == 2 && !events.disabled.count(source), "Fire volume did not remain armed");
                ++volumes;
            }
        }
        require(volumes == 3, "Missing authored fire volumes");
        require(limited > 0, "Missing authored cooldown fire volumes");
        CollisionTriangle floor{gameToVR({-1000, -1000, 0}), gameToVR({1000, -1000, 0}),
                                gameToVR({0, 1000, 0})};
        CollisionWorld world({floor});
        world.globalTriggers = true;
        PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
        require(car.reset(TrackQueries(world), {0, 0, 20}, {0, 1, 0}), "Vehicle setup");
        TrackFirePool effects;
        unsigned calls = 0;
        car.setTrackFireHandler([&](const RouteCursor &, float speed, OriginalRandom &rng) {
            ++calls;
            effects.schedule(speed, rng, [](float offset) { return Vec3{offset, 0, 0}; });
        });
        world.trigger = [&](uint32_t token, Vec3, Vec3, float, bool, unsigned,
                            const TrackImpactCallback &react, const TrackTriggerActor &) {
            if (token == globalTrackTriggerToken)
                react(106);
        };
        car.step(TrackQueries(world), {}, 1.0 / 120);
        require(calls == 1 && effects.timers[0] > 0 && !car.exploding(),
                "Vehicle fire scheduling changed damage");
        effects.reset();
        for (float timer : effects.timers)
            require(timer == -1, "Countdown/reset retained fire");
        const auto bank = loadEngineSoundBank(argv[4]);
        for (int id : {48, 57, 67, 110}) {
            require(bool(bank.sounds[id]), "Hazard sound missing from production bank");
            AudioMixer mixer(bank, 48000);
            AudioFrame frame;
            frame.active = true;
            frame.volume = 1;
            frame.events.emit({id, 6, .25f, 1});
            mixer.submit(frame);
            std::array<float, 960> output{};
            double energy = 0;
            for (unsigned block = 0; block < 200; ++block) {
                mixer.render(output.data(), 480);
                for (float v : output) {
                    require(std::isfinite(v) && std::abs(v) <= 1, "Invalid hazard PCM");
                    energy += v * v;
                }
            }
            require(energy > .01, "Owned hazard sound rendered silence");
        }
        std::cout << "PASS " << count << " retail fire scheduler states; timer thresholds, RNG, audio/Smok; "
                  << volumes << " repeatable authored volumes; " << limited
                  << " player-only cooldown volumes; actual vehicle dispatch/reset; four owned hazard sounds "
                     "mixed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
