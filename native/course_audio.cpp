// SPDX-License-Identifier: AGPL-3.0-or-later
#include "course_audio.hpp"
#include "original_audio_tables.hpp"
#pragma clang fp contract(off)
namespace rq {
namespace {
void emit(EngineAudioEvents &out, int id, int priority, float volume, bool loop) {
    out.sounds[out.count++] = {id, priority, .25f, volume, loop};
}
} // namespace
CourseAudioConfig readCourseAudioConfig(const std::string &path, unsigned planet, unsigned track) {
    if (planet >= 8 || track >= 4 || (track == 3 && planet != 1 && planet != 4))
        throw std::runtime_error("Invalid original course audio index");
    AudioTables tables(path);
    CourseAudioConfig out;
    out.planet = planet;
    out.track = track;
    out.music = track != 3 ? tables.i16(0x4b8750 + 2 * (planet * 3 + track)) : (planet == 1 ? 146 : 150);
    out.intro = tables.i16(0x4b8780 + 2 * planet);
    if (out.music < -1 || out.music >= 182 || out.intro < -1 || out.intro >= 182)
        throw std::runtime_error("Invalid original music ID");
    uint32_t at =
        track != 3 ? tables.u32(0x4b8fa8 + 4 * (planet * 3 + track)) : (planet == 1 ? 0x4b8928 : 0x4b8cc8);
    if (!at)
        return out;
    for (unsigned count = 0; count < 256; ++count, at += 12) {
        float begin = tables.f32(at);
        if (begin < 0)
            return out;
        AmbientCue cue{begin, tables.f32(at + 4), tables.i16(at + 8),
                       unsigned(uint16_t(tables.i16(at + 10)))};
        if (cue.begin > 1 || cue.end < 0 || cue.end > 1 || cue.sound < -1 || cue.sound >= 182)
            throw std::runtime_error("Invalid original ambient cue");
        out.cues.push_back(cue);
    }
    throw std::runtime_error("Unterminated original ambient table");
}
EngineAudioEvents updateOriginalAmbience(AmbientAudioState &s, const CourseAudioConfig &course,
                                         float progress, double dt, OriginalRandom &random) {
    EngineAudioEvents out;
    if (course.planet == 4 && course.track < 3) {
        double timer = double(s.planetTimer) - dt;
        s.planetTimer = float(timer);
        if (timer <= 0) {
            s.planetTimer = float(double(random.next()) * double(4.656612873077393e-10f) * 20 + 10);
            emit(out, 36, 6, 1, false);
        }
    }
    for (const auto &cue : course.cues) {
        double begin = cue.begin, end = cue.end, at = progress;
        if (end < begin) {
            end += 1;
            if (at < begin)
                at += 1;
        }
        if (begin >= end)
            continue;
        float fraction = float((at - begin) / (end - begin));
        if (fraction <= 0 || fraction >= 1)
            continue;
        if (cue.flags & 1) {
            double timer = double(s.cueTimer) - dt;
            s.cueTimer = float(timer);
            if (timer <= 0) {
                s.cueTimer = float(double(random.next()) * double(4.656612873077393e-10f) * 10 + 5);
                emit(out, cue.sound, 6, 1, false);
            }
        } else {
            double volume = fraction < .25f   ? double(fraction) * 4
                            : fraction > .75f ? (1 - double(fraction)) * 4
                                              : 1;
            if (cue.sound == 5)
                volume *= double(.8f);
            if (volume > 0)
                emit(out, cue.sound, 6, float(volume), true);
        }
        break; // Retail selects the first matching cue, even when silent.
    }
    return out;
}
void selectOriginalTrackMusic(MusicState &s, const CourseAudioConfig &course, bool restore) {
    if (!restore)
        s.saved = course.music;
    s.queued = s.saved;
}
void setOriginalMusicFade(MusicState &s, int mode, bool hasRacers) {
    switch (mode) {
    case 0:
        s.mode = 0;
        s.queued = -1;
        break;
    case 1:
        s.mode = 1;
        if (!hasRacers)
            s.queued = 143;
        break;
    case 2:
        s.mode = 2;
        s.fadeRate = -.2f;
        break;
    case 3:
        s.mode = 3;
        s.fadeRate = -2;
        break;
    }
}
void startOriginalPlanetIntro(MusicState &s, const CourseAudioConfig &course, bool hasRacers,
                              int localPlayers) {
    if (hasRacers && localPlayers == 0)
        return;
    s.elapsed = 0;
    s.delay = .1f;
    s.current = course.intro;
}
void prepareOriginalRaceMusic(MusicState &s, const CourseAudioConfig &course, const RaceMusicInput &in) {
    unsigned state = in.raceFlags & 15;
    if ((state != 1 && state != 2) || !in.enabled)
        return;
    bool finalLap = in.laps > 1 && ((in.completedLaps[0] >= 0 && in.completedLaps[0] + 1 >= in.laps) ||
                                    (in.completedLaps[1] >= 0 && in.completedLaps[1] + 1 >= in.laps));
    if (in.pause > 0) {
        setOriginalMusicFade(s, 0, in.hasRacers);
        s.fadedForPause = true;
    } else {
        if (s.fadedForPause) {
            s.fadedForPause = false;
            selectOriginalTrackMusic(s, course);
        }
        if (finalLap || in.localPlayers <= 0)
            setOriginalMusicFade(s, 1, in.hasRacers);
        else if (in.postRace) {
            selectOriginalTrackMusic(s, course, true);
            setOriginalMusicFade(s, 1, in.hasRacers);
        }
    }
}
EngineAudioEvents updateOriginalMusic(MusicState &s, float pause, double dt) {
    EngineAudioEvents out;
    float volume = float(1 - double(pause) * double(.9f));
    if (pause > 0)
        volume = .1f;
    volume *= s.gain;
    s.ticks = int(double(s.ticks) + dt);
    s.elapsed = float(double(s.elapsed) + dt);
    bool loopIntro = s.current == 34;
    if (s.delay > 0) {
        double remaining = double(s.delay) - dt;
        s.delay = float(remaining);
        if (remaining <= 0 && !loopIntro) {
            volume = 1;
            s.delay = 0;
            emit(out, s.current, 7, 1, false);
        }
    }
    if (loopIntro && s.delay <= 0 && pause == 0) {
        if (s.elapsed >= 9)
            s.current = -1;
        else {
            double fade = (9 - double(s.elapsed)) * .5;
            volume = fade > 1 ? 1 : float(fade);
            emit(out, s.current, 7, volume, true);
        }
    }
    if (s.mode == 1) {
        s.gain = 1;
        if (s.queued >= 0)
            emit(out, s.queued, 7, volume, true);
        setOriginalMusicFade(s, 3);
    } else if (s.mode > 1 && s.mode < 4) {
        double gain = double(s.fadeRate) * dt + s.gain;
        s.gain = float(gain);
        if (gain <= 0)
            setOriginalMusicFade(s, 0);
        else if (s.queued >= 0)
            emit(out, s.queued, 7, volume, true);
    }
    return out;
}
EngineAudioEvents updateOriginalFrontendMusic(MusicState &state,bool renew,double dt) {
    if(renew)setOriginalMusicFade(state,1,false);
    return updateOriginalMusic(state,0,dt);
}
} // namespace rq
