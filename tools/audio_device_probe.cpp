// SPDX-License-Identifier: AGPL-3.0-or-later
#include "android_audio.hpp"
#include "event_audio.hpp"
#include "race_voice.hpp"
#include "spatial_audio.hpp"
#include "tracks.hpp"
#include <chrono>
#include <iostream>
#include <thread>
using namespace rq;
int main(int argc, char **argv) {
    try {
        const bool headphones=argc>2&&std::string(argv[argc-1])=="--headphones";
        if(headphones)--argc;
        if (argc < 2 || argc > 4)
            throw std::runtime_error("audio_device_probe data-directory [original-executable [voice-data]] [--headphones]");
        auto voiceAssets = argc == 4 ? loadRaceVoiceAssets(argv[2], argv[3]) : nullptr;
        for (int pass = 0; pass < 3; ++pass) {
            CourseAudioConfig course;
            if (argc >= 3) {
                const auto &entry = trackCatalog[pass == 0 ? 0 : pass == 1 ? 8 : 15];
                auto info = readCourseRaceInfo(argv[2], entry.model, entry.spline);
                course = readCourseAudioConfig(argv[2], info.planet, info.track);
            }
            AndroidAudio audio(argv[1], argc >= 3 ? &course : nullptr,
                               voiceAssets ? &voiceAssets->bank : nullptr);
            auto voices = voiceAssets ? std::make_unique<RaceVoiceController>(voiceAssets) : nullptr;
            unsigned voiceRequests = 0;
            unsigned finishRequests = 0, replyRequests = 0;
            int initialUnderruns = audio.underruns();
            EngineAudioState engine;
            AmbientAudioState ambient;
            MusicState music;
            selectOriginalTrackMusic(music, course);
            startOriginalPlanetIntro(music, course);
            EngineAudioInput input;
            OriginalRandom random;
            auto deadline = std::chrono::steady_clock::now();
            int warmUnderruns = -1;
            for (int tick = 0; tick < 1080; ++tick) {
                int cycle = tick % 240;
                input.speed = float(cycle) * 1.25f;
                input.throttle = cycle < 180 ? 1 : 0;
                input.flags0 = 0x22 | (cycle > 180 ? 0x200 : 0);
                SoundEvents events;
                if (tick < 410)
                    events = updateOriginalEngineAudio(engine, input, 1. / 120, random);
                if (argc >= 3) {
                    if (tick < 410)
                        events.append(
                            updateOriginalAmbience(ambient, course, float(cycle) / 240, 1. / 120, random));
                    RaceMusicInput race;
                    race.raceFlags = tick < 410 ? 1 : 2;
                    race.completedLaps[0] = tick >= 120 ? 2 : 0;
                    prepareOriginalRaceMusic(music, course, race);
                    events.append(updateOriginalMusic(music, 0, 1. / 120));
                    for (unsigned pilot = 0; tick < 410 && pilot < 2; ++pilot) {
                        auto dispatch = originalEngineSoundDispatch(0x82, 0, 100, pilot);
                        auto request = dispatch.events.sounds[0];
                        float side = std::sin(float(tick) * .02f + float(pilot) * 3.14159265f);
                        auto spatial = originalStereoPlacement({side * 60, 50, 0}, {}, request.volume,
                                                               request.minDistance, request.maxDistance);
                        request.volume = spatial.volume;
                        request.pan = float(spatial.pan - 64) / 64;
                        applyRivalHeadphones(request,{side*60,50,0},{},headphones);
                        events.sounds[events.count++] = request;
                    }
                }
                if (tick == 100)
                    events.append(originalBoostSounds({true, .25f}));
                if (tick == 200)
                    events.emit({55, 6, .25f, 1, false, true, 10, 200});
                if (tick == 300)
                    events.append(originalExplosionSounds({true, 2, {52, 54}, {.25f, .2f}}));
                if (voices) {
                    if (tick == 30 || tick == 150 || tick == 270)
                        events.emit({89, 7, .25f, 1, false});
                    if (tick == 50 || tick == 220 || tick == 380) {
                        auto request = voices->speak(tick == 50    ? 0
                                                     : tick == 220 ? 1
                                                                   : 2,
                                                     {9, 9, 9, 9, 9}, random, {}, audio.activeSoundIds());
                        if (request.sound >= 0) {
                            events.emit(request);
                            ++voiceRequests;
                        }
                    }
                    auto reply = voices->advance(1. / 120, audio.activeSoundIds());
                    if (reply.sound >= 0) {
                        events.emit(reply);
                        ++replyRequests;
                    }
                    if (tick == 410) {
                        uint32_t flags = 0;
                        auto cue = originalFinishVoice(pass == 0 ? 1 : pass == 1 ? 3 : 8, 0, 60, 60, flags);
                        auto request = voices->playCue(cue, audio.activeSoundIds());
                        if (request.sound >= 0) {
                            events.emit(request);
                            ++finishRequests;
                        }
                    }
                }
                AudioFrame packet{events, .5f, tick < 1050, .5f};
                packet.listenerValid=true;packet.headphoneMode=headphones;
                audio.publish(packet);
                if (tick == 120)
                    warmUnderruns = audio.underruns();
                deadline += std::chrono::microseconds(8333);
                std::this_thread::sleep_until(deadline);
            }
            audio.silence();
            if (audio.lastError() || audio.callbackCount() < 100 || audio.droppedFrames())
                throw std::runtime_error("Audio stream error, stalled callback or queue overflow");
            std::cout << "stream " << pass << ": callbacks=" << audio.callbackCount()
                      << " silent_startup_underruns=" << initialUnderruns
                      << " first_second_underruns=" << warmUnderruns - initialUnderruns
                      << " steady_underruns=" << audio.underruns() - warmUnderruns
                      << " dropped=" << audio.droppedFrames() << " pilot_voices=" << voiceRequests
                      << " finish=" << finishRequests << " replies=" << replyRequests << '\n';
            if(headphones)std::cout<<"Measured rival headphone filtering enabled during output callbacks\n";
            if (voices && voiceRequests != 3)
                throw std::runtime_error("Pilot voice requests failed during device playback");
            if (voices && (finishRequests != 1 || replyRequests != (pass == 1 ? 0u : 1u)))
                throw std::runtime_error("Finish/reply requests failed during device playback");
            if (audio.underruns() > initialUnderruns)
                throw std::runtime_error("Output underruns during audible playback");
        }
        std::cout << "PASS three primed output streams: no audible-playback underruns or dropped updates\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
