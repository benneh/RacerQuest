// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_mixer.hpp"
#include "tracks.hpp"
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "course_audio_integration_tests executable sound-directory");
        std::array<float, 800> output{};
        unsigned courses = 0, musicCourses = 0, ambientRequests = 0;
        for (const auto &entry : trackCatalog) {
            auto info = readCourseRaceInfo(argv[1], entry.model, entry.spline);
            auto course = readCourseAudioConfig(argv[1], info.planet, info.track);
            auto bank = loadEngineSoundBank(argv[2], &course);
            AudioMixer mixer(bank, 48000);
            EngineAudioState engine;
            AmbientAudioState ambient;
            MusicState music;
            OriginalRandom random;
            selectOriginalTrackMusic(music, course);
            startOriginalPlanetIntro(music, course);
            double energy = 0, finalMusicEnergy = 0;
            unsigned mainMusic = 0;
            for (unsigned tick = 0; tick < 1800; ++tick) {
                unsigned lap = tick / 600;
                float progress = float(tick % 600) / 600;
                EngineAudioInput input;
                input.speed = 300 * progress;
                input.throttle = progress < .8f ? 1 : 0;
                auto ambience = updateOriginalAmbience(ambient, course, progress, 1. / 120, random);
                ambientRequests += ambience.count;
                auto events = updateOriginalEngineAudio(engine, input, 1. / 120, random);
                events.append(ambience);
                RaceMusicInput race;
                race.completedLaps[0] = int(lap);
                prepareOriginalRaceMusic(music, course, race);
                auto score = updateOriginalMusic(music, 0, 1. / 120);
                for (unsigned i = 0; i < score.count; ++i)
                    if (score.sounds[i].sound == course.music && score.sounds[i].loop) {
                        require(lap == 2, "Race music started before the original final-lap trigger");
                        ++mainMusic;
                    }
                events.append(score);
                for (unsigned i = 0; i < events.count; ++i) {
                    int id = events.sounds[i].sound;
                    require(id < 0 || (size_t(id) < bank.sounds.size() && bank.sounds[id]),
                            "Course requested an unloaded sound");
                }
                // Solo music on the final lap also tests independent effects mute.
                mixer.submit({events, lap == 2 ? 0.f : .7f, true, 1});
                mixer.render(output.data(), 400);
                for (float sample : output) {
                    require(std::isfinite(sample) && std::abs(sample) <= 1, "Course audio mix out of range");
                    energy += double(sample) * sample;
                    if (tick > 1320)
                        finalMusicEnergy += double(sample) * sample;
                }
            }
            require(energy > 1, "Course mix is silent");
            if (course.music >= 0) {
                require(mainMusic == 600 && finalMusicEnergy > 1,
                        "Final-lap music absent or muted with effects");
                ++musicCourses;
            }
            mixer.submit({});
            for (int i = 0; i < 30; ++i)
                mixer.render(output.data(), 400);
            require(mixer.activeVoices() == 0, "Course sound remained after leaving the race");
            std::cout << entry.name << ": music=" << course.music << " cues=" << course.cues.size()
                      << " energy=" << energy << '\n';
            ++courses;
        }
        require(courses == 25 && musicCourses == 25 && ambientRequests > 1000, "Incomplete course coverage");
        std::cout << "PASS all 25 course banks, 375 seconds of mixed PCM, original final-lap timing and "
                     "separate music/effects volume\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
