// SPDX-License-Identifier: AGPL-3.0-or-later
#include "course_audio.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void readState(std::istream &in, MusicState &s) {
    in >> s.queued >> s.current >> s.saved >> s.mode >> s.ticks >> s.gain >> s.fadeRate >> s.delay >>
        s.elapsed >> s.fadedForPause;
}
void compareState(std::istream &in, const MusicState &s) {
    MusicState expected;
    readState(in, expected);
    require(s.queued == expected.queued && s.current == expected.current && s.saved == expected.saved &&
                s.mode == expected.mode && s.ticks == expected.ticks &&
                s.fadedForPause == expected.fadedForPause,
            "Original music discrete state mismatch");
    require(std::abs(s.gain - expected.gain) < 2e-6 && std::abs(s.fadeRate - expected.fadeRate) < 2e-6 &&
                std::abs(s.delay - expected.delay) < 2e-6 && std::abs(s.elapsed - expected.elapsed) < 2e-6,
            "Original music float state mismatch");
}
void compareEvents(std::istream &in, const EngineAudioEvents &events) {
    unsigned count;
    in >> count;
    require(count == events.count, "Original audio request count mismatch");
    for (unsigned i = 0; i < count; ++i) {
        int sound, priority;
        float pitch, volume;
        bool loop;
        in >> sound >> priority >> pitch >> volume >> loop;
        const auto &got = events.sounds[i];
        require(got.sound == sound && got.priority == priority && got.pitch == pitch &&
                    std::abs(got.volume - volume) < 2e-6 && got.loop == loop,
                "Original audio request mismatch");
    }
}
int main(int argc, char **argv) {
    unsigned row = 0;
    try {
        require(argc == 3, "course_audio_tests executable fixture");
        std::ifstream input(argv[2]);
        std::array<std::array<CourseAudioConfig, 4>, 8> tables;
        for (unsigned p = 0; p < 8; ++p)
            for (unsigned t = 0; t < (p == 1 || p == 4 ? 4u : 3u); ++t)
                tables[p][t] = readCourseAudioConfig(argv[1], p, t);
        char kind;
        std::array<unsigned, 256> counts{};
        while (input >> kind) {
            ++row;
            ++counts[unsigned(kind)];
            if (kind == 'M') {
                MusicState state;
                readState(input, state);
                float pause;
                double dt;
                input >> pause >> dt;
                auto events = updateOriginalMusic(state, pause, dt);
                compareState(input, state);
                compareEvents(input, events);
            } else {
                unsigned p, t;
                input >> p >> t;
                const auto &course = tables.at(p).at(t);
                if (kind == 'T') {
                    int music, intro;
                    unsigned cues;
                    input >> music >> intro >> cues;
                    require(music == course.music && intro == course.intro && cues == course.cues.size(),
                            "Original course table mismatch");
                    for (const auto &cue : course.cues) {
                        float begin, end;
                        int sound;
                        unsigned flags;
                        input >> begin >> end >> sound >> flags;
                        require(begin == cue.begin && end == cue.end && sound == cue.sound &&
                                    flags == cue.flags,
                                "Original ambient cue mismatch");
                    }
                } else if (kind == 'A') {
                    float progress;
                    double dt;
                    AmbientAudioState state;
                    OriginalRandom random;
                    input >> progress >> dt >> state.planetTimer >> state.cueTimer >> random.state;
                    auto events = updateOriginalAmbience(state, course, progress, dt, random);
                    float planetTimer, cueTimer;
                    uint32_t seed;
                    input >> planetTimer >> cueTimer >> seed;
                    require(std::abs(state.planetTimer - planetTimer) < 2e-6 &&
                                std::abs(state.cueTimer - cueTimer) < 2e-6 && random.state == seed,
                            "Original ambient timer or random state mismatch");
                    compareEvents(input, events);
                } else if (kind == 'J') {
                    MusicState state;
                    readState(input, state);
                    RaceMusicInput in;
                    input >> in.raceFlags >> in.laps >> in.completedLaps[0] >> in.completedLaps[1] >>
                        in.localPlayers >> in.enabled >> in.postRace >> in.hasRacers >> in.pause;
                    prepareOriginalRaceMusic(state, course, in);
                    compareState(input, state);
                } else if (kind == 'S') {
                    MusicState state;
                    readState(input, state);
                    bool hasRacers, restore;
                    int players, fade;
                    input >> hasRacers >> players >> restore >> fade;
                    selectOriginalTrackMusic(state, course, restore);
                    setOriginalMusicFade(state, fade, hasRacers);
                    startOriginalPlanetIntro(state, course, hasRacers, players);
                    compareState(input, state);
                } else
                    throw std::runtime_error("Unknown course audio fixture row");
            }
            require(bool(input), "Truncated course audio fixture");
        }
        require(counts['T'] == 26 && counts['A'] == 8000 && counts['M'] == 6000 && counts['J'] == 4000 &&
                    counts['S'] == 1000,
                "Incomplete course audio fixture");
        std::cout << "PASS: 26 original course-audio tables and 19000 ambience/music/Judge/selection cases\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "row " << row << ": " << e.what() << '\n';
        return 1;
    }
}
