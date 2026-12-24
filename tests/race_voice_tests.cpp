// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include "race_voice.hpp"
#include "spatial_audio.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
} // namespace
int main(int argc, char **argv) {
    try {
        require(argc == 4, "race_voice_tests executable voice-fixture track-data");
        auto assets = loadRaceVoiceAssets(argv[1], argv[2]);
        unsigned loaded = 0;
        for (const auto &sound : assets->bank.sounds)
            loaded += sound != nullptr;
        require(loaded > 300, "Incomplete pilot voice bank");
        RaceVoiceController voices(assets);
        std::array<int, 16> playing;
        playing.fill(-1);
        OriginalRandom random;
        {
            const int recordSound = assets->catalog.resolve(6, 0, 39);
            require(recordSound >= 0 && assets->bank.sounds[recordSound],
                    "Lap record voice was not preloaded");
            for (int rate : {72, 90, 120}) {
                voices.reset();
                playing.fill(-1);
                uint32_t flags = 0;
                AudioMixer mixer(assets->bank, 48000);
                std::array<float, 2048> pcm;
                unsigned rendered = 0;
                double energy = 0;
                for (int lap = 0; lap < 3; ++lap) {
                    unsigned calls = 0;
                    const float time = lap == 1 ? 65.f : 60.f; // Faster, slower, tied best.
                    for (int tick = 0; tick < rate * 12; ++tick) {
                        const double dt = 1. / rate;
                        playing = mixer.activeSoundIds();
                        voices.advance(dt, playing);
                        auto cue = voices.lapRecord(lap + 1, float(tick * dt), time, 60, flags, playing);
                        AudioFrame frame;
                        frame.active = true;
                        if (cue.sound >= 0) {
                            require(cue.sound == recordSound && !cue.followsSource,
                                    "Lap record selected wrong or spatial voice");
                            ++calls;
                            frame.events.emit(cue);
                        }
                        mixer.submit(frame);
                        const unsigned frames = 48000 / unsigned(rate);
                        mixer.render(pcm.data(), frames);
                        for (unsigned i = 0; i < frames * 2; ++i) {
                            require(std::isfinite(pcm[i]), "Nonfinite lap-record audio");
                            energy += pcm[i] * pcm[i];
                        }
                        rendered += frames;
                    }
                    require(calls == (lap == 1 ? 0u : 1u), "Lap record repeated or omitted");
                    require(!(flags & 0x100000), "Record flag did not clear for the next lap");
                    require(mixer.activeVoices() == 0, "Lap voice did not finish");
                }
                require(rendered > 0 && energy > 0, "Lap record produced silence");
                auto finishCue = originalFinishVoice(3, 0, 59, 59, flags);
                require(voices.playCue(finishCue, playing).sound == recordSound,
                        "Intermediate record suppressed a later finish record");
            }
            voices.reset();
            playing.fill(-1);
            uint32_t flags = 0;
            require(voices.playCue({6, 0, 39}, playing).sound == recordSound, "Busy cue setup");
            require(voices.lapRecord(1, .01f, 60, 60, flags, playing).sound == -1 &&
                    (flags & 0x100000), "Busy category did not preserve original suppression flag");
            require(voices.lapRecord(1, 5, 60, 60, flags, playing).sound == -1 &&
                    (flags & 0x100000), "Record flag cleared before cooldown expired");
            voices.advance(20, playing);
            require(voices.lapRecord(1, 5, 60, 60, flags, playing).sound == -1 &&
                    !(flags & 0x100000), "Record flag failed to release after cooldown");
            voices.reset();
            playing.fill(-1);
            std::cout << "PASS lap-record playback at 72/90/120 Hz: faster/slower/tied laps, "
                         "one-shot delivery, cooldown release, later finish record and nonzero PCM\n";
        }
        auto first = voices.speak(0, {9, 9, 9, 9, 9}, random, {}, playing);
        require(first.sound == assets->catalog.resolve(1, 0, 9), "Pilot voice not resolved");
        require(voices.speak(0, {10, 10, 10, 10, 10}, random, {}, playing).sound == -1,
                "Pilot cooldown did not prevent overlapping speech");
        voices.reset();
        playing[15] = first.sound;
        require(voices.speak(0, {9, 9, 9, 9, 9}, random, {}, playing).sound == -1,
                "Live sound in last mixer slot replayed after controller reset");
        playing.fill(-1);
        require(voices.speak(0, {9, 9, 9, 9, 9}, random, {}, playing).sound == first.sound,
                "Finished sound remained blocked by stale playback state");
        for (unsigned i = 0; i < 2400; ++i)
            voices.advance(1. / 120);
        require(voices.speak(0, {9, 9, 9, 9, 9}, random, {}, playing).sound == -1,
                "Recent speech repeated after cooldown");
        require(voices.speak(0, {10, 10, 10, 10, 10}, random, {}, playing).sound >= 0,
                "Cooldown did not expire");
        auto bank = loadEngineSoundBank(argv[2]);
        for (unsigned i = 0; i < bank.sounds.size(); ++i)
            if (assets->bank.sounds[i])
                bank.sounds[i] = assets->bank.sounds[i];
        require(bank.sounds[89] && bank.sounds[assets->catalog.resolve(6, 0, 39)],
                "Countdown or finish fanfare was not preloaded");
        {
            unsigned sequences=0;
            for(int hz:{72,90,120})for(int announcer:{2,3,4,1})for(int winner:{0,14,19}) {
                voices.reset();playing.fill(-1);RaceVoiceController::CeremonySpeech sequence;
                const int reply=assets->catalog.gridIntro.reply[winner];
                const std::array<int,3> expected{assets->catalog.resolve(3,0,announcer),
                    assets->catalog.resolve(5,0,reply),assets->catalog.resolve(1,winner,15)};
                for(int id:expected)require(id>=0&&bank.sounds[id]&&bank.sounds[id]->frames()>0,"Missing original ceremony speech PCM");
                AudioMixer mixer(bank,48000);std::array<float,2048> pcm;std::vector<int> received;
                std::vector<unsigned> at;double energy=0;bool ducked=false,full=false;
                for(unsigned tick=0;tick<unsigned(hz*36);++tick) {
                    const auto phase=sequence.phase;
                    require(voices.ceremony(sequence,winner,announcer,reply,1,false,playing).count==0&&sequence.phase==phase,
                            "Hidden ceremony consumed a speech phase");
                    playing=mixer.activeSoundIds();const auto cues=voices.ceremony(sequence,winner,announcer,reply,1./hz,true,playing);
                    for(unsigned i=0;i<cues.count;++i) {
                        const auto &cue=cues.sounds[i];
                        if(cue.loop) {
                            require(cue.sound==5&&cue.priority==6&&cue.pitch==.25f&&(cue.volume==.75f||cue.volume==1),"Ceremony backing sound differs");
                            ducked|=cue.volume==.75f;full|=cue.volume==1;
                        }else {
                            require(received.size()<expected.size()&&cue.sound==expected[received.size()]&&cue.priority==7&&!cue.followsSource,
                                    "Ceremony speech missing, repeated or out of order");
                            received.push_back(cue.sound);at.push_back(tick);
                        }
                    }
                    AudioFrame packet;packet.active=packet.menuContext=packet.ceremonyContext=true;packet.events=cues;mixer.submit(packet);
                    const unsigned frames=48000/unsigned(hz);mixer.render(pcm.data(),frames);
                    for(unsigned i=0;i<frames*2;++i){require(std::isfinite(pcm[i]),"Nonfinite podium PCM");energy+=pcm[i]*pcm[i];}
                }
                require(received.size()==3&&sequence.phase==3&&ducked&&full&&energy>0,"Incomplete ceremony speech sequence");
                for(unsigned i=1;i<3;++i) {
                    const double gap=double(at[i]-at[i-1])/hz;
                    const double expectedGap=assets->durationMilliseconds[expected[i-1]]/1000u+1;
                    require(std::abs(gap-expectedGap)<2./hz,"Ceremony did not retain original whole-second speech cooldown");
                }
                ++sequences;
            }
            voices.reset();playing.fill(-1);
            std::cout<<"PASS "<<sequences<<" podium speech sequences at72/90/120Hz: four circuit announcements, three winners, ordered replies/reactions, hidden pause, ducking and nonzero PCM\n";
        }
        {
            TimedRace countdown;
            uint32_t f0 = 0x20, f1 = 0, cueFlags = 0xf00;
            unsigned tones = 0;
            for (unsigned tick = 0; tick < 500; ++tick) {
                countdown.beforeStep(f0, f1, 0, false, 0, 1. / 120);
                cueFlags = (cueFlags & ~15u) | (countdown.clock.flags & 15);
                auto tone = updateOriginalCountdownSound(cueFlags, countdown.clock.time);
                tones += tone.sound == 89;
            }
            require(tones == 3, "Countdown did not emit exactly three tones");
            for (int rank : {1, 3, 8}) {
                voices.reset();
                voices.advance(20, playing);
                uint32_t flags = 0;
                auto cue = originalFinishVoice(int16_t(rank), 0, 60, 60, flags);
                auto immediate = voices.playCue(cue, playing);
                require(immediate.sound >= 0 && !immediate.followsSource,
                        "Finish audio missing or incorrectly positional");
                AudioMixer resultsMixer(bank, 48000);
                AudioFrame resultFrame;
                resultFrame.active = true;
                resultFrame.events.emit({114, 6, .25f, 1, true});
                resultsMixer.submit(resultFrame);
                std::array<float, 800> pcm;
                resultsMixer.render(pcm.data(), 400);
                resultFrame.events = {};
                resultFrame.events.emit(immediate);
                resultsMixer.submit(resultFrame);
                unsigned replies = 0;
                double resultEnergy = 0;
                for (unsigned tick = 0; tick < 2400; ++tick) {
                    resultsMixer.render(pcm.data(), 400);
                    playing = resultsMixer.activeSoundIds();
                    auto reply = voices.advance(1. / 120, playing);
                    resultFrame.events = {};
                    if (reply.sound >= 0) {
                        require(reply.sound == assets->catalog.resolve(6, 0, 39), "Wrong finish reply");
                        ++replies;
                        resultFrame.events.emit(reply);
                    }
                    resultsMixer.submit(resultFrame);
                    if (tick == 120)
                        require(std::find(playing.begin(), playing.end(), 114) == playing.end(),
                                "Engine loop remained audible on results");
                    for (float sample : pcm) {
                        require(std::isfinite(sample) && std::abs(sample) <= 1, "Invalid finish PCM");
                        resultEnergy += sample * sample;
                    }
                }
                require(replies == (rank == 3 ? 0u : 1u) && resultEnergy > 0 &&
                            resultsMixer.activeVoices() == 0,
                        "Finish/reply playback did not complete");
                voices.reset();
                voices.advance(20, playing);
                flags = 0;
                cue = originalFinishVoice(1, 0, 60, 60, flags);
                voices.playCue(cue, playing);
                // Reopening the menu cancels the pending reply, without
                // resetting all speech cooldowns or replaying it on resume.
                voices.cancelReply();
                for (unsigned tick = 0; tick < 2400; ++tick)
                    require(voices.advance(1. / 120, playing).sound == -1, "Menu left a stale finish reply");
            }
            playing.fill(-1);
            voices.reset();
            voices.advance(20, playing);
            uint32_t flags = 0;
            auto cue = originalFinishVoice(1, 0, 60, 60, flags);
            playing[15] = assets->catalog.resolve(1, 0, 15);
            require(voices.playCue(cue, playing).sound == -1, "Live finish line was not suppressed");
            playing.fill(-1);
            unsigned replies = 0;
            for (unsigned tick = 0; tick < 2400; ++tick)
                replies += voices.advance(1. / 120, playing).sound >= 0;
            // Original wrapper still queues the reply if immediate voice is blocked;
            // with all cooldowns negative, no expiry exists to release it yet.
            require(replies == 0, "Delayed reply ignored original cooldown expiry semantics");
            voices.reset();
            require(voices.advance(1. / 120, playing).sound == -1, "Restart retained a finish reply");
            std::cout << "PASS three countdown tones; winning/midfield/losing finish audio, queued "
                         "fanfare, results engine fade, menu cancellation and restart\n";
        }
        CollisionTriangle floor{gameToVR({-100000, -100000, 0}), gameToVR({100000, -100000, 0}),
                                gameToVR({0, 100000, 0}), 0, 3};
        CollisionWorld ground({floor});
        TrackQueries road(ground);
        PracticeVehicle car(readPodStats(argv[1], 0), readPodVisualOffsets(argv[1], 0));
        unsigned emitted = 0;
        car.setSpeechHandler([&](const std::array<int, 5> &candidates, OriginalRandom &rng, Vec3 source) {
            auto request = voices.speak(0, candidates, rng, source, playing);
            emitted += request.sound >= 0;
            return request;
        });
        require(car.reset(road, {0, 0, 20}, {0, 1, 0}), "Vehicle setup failed");
        voices.reset();
        random = {};
        car.speed = 400;
        const Vec3 source = car.position;
        car.applyPodImpact(800, 500, random);
        require(car.exploding() && emitted == 1, "Integrated explosion did not request pilot speech");
        car.position = car.position + Vec3{1000, 2000, 3000};
        auto events = car.takeSoundEvents();
        require(events.count == 3 && events.sounds[0].request.sound >= 52 &&
                    events.sounds[0].request.sound <= 54 && events.sounds[1].request.sound >= 52 &&
                    events.sounds[1].request.sound <= 54 && events.sounds[2].request.sound == first.sound &&
                    length(events.sounds[2].source - source) < .0001f,
                "Pilot speech reordered explosion effects or followed a recovery teleport");
        require(car.takeSoundEvents().count == 0, "Speech delivered twice");
        AudioMixer mixer(bank, 48000);
        AudioFrame frame;
        frame.active = true;
        appendVehicleSounds(frame.events, events, {source, {0, 1, 0}, {0, 0, 1}});
        mixer.submit(frame);
        auto active = mixer.activeSoundIds();
        require(std::find(active.begin(), active.end(), first.sound) != active.end(),
                "Mixer did not expose playing voice ID");
        frame.events = {};
        double energy = 0;
        std::array<float, 800> output;
        for (unsigned i = 0; i < 2400; ++i) {
            mixer.render(output.data(), 400);
            mixer.submit(frame);
            for (float sample : output) {
                require(std::isfinite(sample) && std::abs(sample) <= 1, "Invalid combined voice PCM");
                energy += sample * sample;
            }
        }
        require(energy > 0 && mixer.activeVoices() == 0, "Combined explosion/voice did not finish");
        for (int id : mixer.activeSoundIds())
            require(id == -1, "Mixer retained a finished voice ID");
        car.reset(road, {0, 0, 20}, {0, 1, 0});
        require(car.takeSoundEvents().count == 0, "Restart retained pending speech");
        // A complete field with speech selection enabled must still traverse
        // real geometry; no callback is rebound during recovery or lap changes.
        auto track = loadTrack(argv[3], 115, 74);
        auto course = readCourseRaceInfo(argv[1], 115, 74);
        CollisionWorld geometry(std::move(track.collision), originalCourseCollisionMask(course.track));
        TrackQueries world(geometry);
        auto route = std::make_shared<TrackRoute>(track.route, geometry);
        RaceFieldConfig config;
        config.rosterMode = 1;
        RaceField field(argv[1], route, course, config);
        require(field.reset(world), "Race setup failed");
        voices.reset();
        unsigned fieldSpeech = 0;
        for (size_t slot = 0; slot < field.size(); ++slot) {
            int pilot = int(field.roster()[slot].pilot);
            field.setSpeechHandler(
                slot, [&, pilot](const std::array<int, 5> &candidates, OriginalRandom &rng, Vec3 position) {
                    auto request = voices.speak(pilot, candidates, rng, position, playing);
                    fieldSpeech += request.sound >= 0;
                    return request;
                });
        }
        unsigned tick = 0;
        for (; tick < 900 * 120 && !field.allFinished(); ++tick) {
            require(field.step(world, {}, 1. / 120), "Race failed with speech enabled");
            voices.advance(1. / 120);
            for (size_t slot = 0; slot < field.size(); ++slot)
                require(field.takeSoundEvents(slot).dropped == 0, "Race speech/event overflow");
        }
        require(field.allFinished(), "Race did not finish with speech enabled");
        for (size_t slot = 0; slot < field.size(); ++slot)
            require(field.vehicle(slot).routeFailures == 0, "Speech-enabled race had route failures");
        // Overtake reactions require a local racer. Exercise the actual field
        // dispatch, live mixer feedback and camera-distance gate, then restart
        // to verify that rank history, speech state and RNG replay together.
        config.rosterMode = 0;
        RaceField mixed(argv[1], route, course, config);
        std::vector<int> firstPass, replay;
        std::vector<Vec3> firstPositions(mixed.size());
        unsigned overtakes = 0;
        auto bind = [&](std::vector<int> &sequence) {
            for (size_t slot = 0; slot < mixed.size(); ++slot) {
                int pilot = int(mixed.roster()[slot].pilot);
                mixed.setSpeechHandler(slot, [&, pilot, slot](const std::array<int, 5> &candidates,
                                                              OriginalRandom &rng, Vec3 position) {
                    auto request = voices.speak(pilot, candidates, rng, position, playing);
                    const bool overtake = candidates[0] == 21 || candidates[0] == 23 || candidates[0] == 17 ||
                                          candidates[0] == 18;
                    if (overtake && request.sound >= 0) {
                        require(int(slot) != mixed.localIndex(), "Local pod spoke a rival reaction");
                        require(mixed.vehicle(slot).motionState().lodDistance < 500,
                                "Distant rival spoke an overtake reaction");
                        ++overtakes;
                    }
                    sequence.push_back(request.sound);
                    sequence.push_back(int(rng.state));
                    return request;
                });
            }
        };
        auto stepMixed = [&](unsigned tick) {
            auto *player = mixed.localVehicle();
            if (player->needsReset)
                require(player->beginRecovery(world), "Local voice-test recovery failed");
            const Vec3 camera = player->position;
            require(mixed.step(world, tick < 1200 ? DrivingInput{1, 0} : DrivingInput{0, 0, true}, 1. / 120,
                               {camera}),
                    "Mixed speech race failed");
            voices.advance(1. / 120);
            frame.events = {};
            for (size_t slot = 0; slot < mixed.size(); ++slot) {
                auto pending = mixed.takeSoundEvents(slot);
                require(pending.dropped == 0, "Mixed race speech/event overflow");
                appendVehicleSounds(frame.events, pending, {camera, {0, 1, 0}, {0, 0, 1}});
            }
            mixer.submit(frame);
            mixer.render(output.data(), 400);
            playing = mixer.activeSoundIds();
        };
        for (unsigned run = 0; run < 2; ++run) {
            require(mixed.reset(world), "Mixed speech race setup failed");
            voices.reset();
            AudioFrame silence;
            mixer.submit(silence);
            playing.fill(-1);
            bind(run ? replay : firstPass);
            for (unsigned step = 0; step < 1200; ++step)
                stepMixed(step);
            for (size_t slot = 0; slot < mixed.size(); ++slot) {
                if (!run)
                    firstPositions[slot] = mixed.vehicle(slot).position;
                else
                    require(length(firstPositions[slot] - mixed.vehicle(slot).position) == 0,
                            "Speech changed restart simulation determinism");
            }
        }
        require(firstPass == replay && !replay.empty(), "Speech did not replay after race restart");
        unsigned mixedTick = 1200;
        for (; mixedTick < 144000; ++mixedTick) {
            stepMixed(mixedTick);
            bool done = true;
            for (size_t slot = 1; slot < mixed.size(); ++slot)
                done &= mixed.vehicle(slot).race().finished();
            if (done)
                break;
        }
        require(mixedTick < 144000 && overtakes > 0, "Mixed field did not finish with rival speech");
        for (size_t slot = 0; slot < mixed.size(); ++slot)
            require(mixed.vehicle(slot).routeFailures == 0, "Mixed speech race lost its route");
        std::cout << "PASS mixed field: 11/11 rivals finished in " << (mixedTick + 1) / 120. << "s, "
                  << overtakes
                  << " accepted overtake reactions; deterministic restart, "
                     "live playback feedback, distance gate, zero route failures\n";
        std::cout
            << "PASS " << loaded
            << " preloaded pilot/race sounds; cooldown/recent/live gates, ordered "
               "explosion speech, event-time position, one-time delivery, restart and combined PCM; energy="
            << energy << "; 12/12 Boonta racers finished in " << tick / 120.
            << "s with zero route failures, field voices=" << fieldSpeech << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
