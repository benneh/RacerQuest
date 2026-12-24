// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "engine_audio.hpp"
#include <vector>
namespace rq {
struct AmbientCue {
    float begin = 0, end = 0;
    int sound = -1;
    unsigned flags = 0;
};
struct CourseAudioConfig {
    unsigned planet = 0, track = 0;
    int music = -1, intro = -1;
    std::vector<AmbientCue> cues;
};
CourseAudioConfig readCourseAudioConfig(const std::string &executable, unsigned planet, unsigned track);
struct AmbientAudioState {
    float planetTimer = 10, cueTimer = 5;
};
EngineAudioEvents updateOriginalAmbience(AmbientAudioState &state, const CourseAudioConfig &course,
                                         float progress, double dt, OriginalRandom &random);
struct MusicState {
    int queued = -1, current = -1, saved = -1, mode = 0, ticks = 0;
    float gain = 0, fadeRate = 0, delay = 0, elapsed = 0;
    bool fadedForPause = false;
};
void selectOriginalTrackMusic(MusicState &state, const CourseAudioConfig &course, bool restore = false);
void setOriginalMusicFade(MusicState &state, int mode, bool hasRacers = true);
void startOriginalPlanetIntro(MusicState &state, const CourseAudioConfig &course, bool hasRacers = true,
                              int localPlayers = 1);
struct RaceMusicInput {
    unsigned raceFlags = 1;
    int laps = 3, completedLaps[2]{0, -1}, localPlayers = 1;
    bool enabled = true, postRace = false, hasRacers = true;
    float pause = 0;
};
// Music portion of the original Judge F3. A completed-lap value of -1 means
// that local score pointer is absent. Demo/credits are separate presentation.
void prepareOriginalRaceMusic(MusicState &state, const CourseAudioConfig &course,
                              const RaceMusicInput &input);
EngineAudioEvents updateOriginalMusic(MusicState &state, float pause, double dt);
// Splash renews the menu cue while fully visible; other front-end frames let
// the existing source fade expire. Does not alter race music state.
EngineAudioEvents updateOriginalFrontendMusic(MusicState &,bool renew,double dt);
} // namespace rq
