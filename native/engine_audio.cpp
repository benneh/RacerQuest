// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine_audio.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
EngineAudioEvents updateOriginalEngineAudio(EngineAudioState &s, const EngineAudioInput &in, double dt,
                                            OriginalRandom &random) {
    EngineAudioEvents out;
    int player = in.localPlayers == 0 ? 0 : in.localIndex;
    if (player < 0)
        return out;
    if (player >= 2 || s.gear[player] < 0 || s.gear[player] > 3 || in.maximumSpeed <= 0)
        throw std::invalid_argument("Invalid engine-audio state");
    float basePitch =
        float((1 - (double(in.bumpMass) - 50) * double(.043478261679410934f)) * .5 - double(-.75f));
    bool audible = !(in.flags0 & 0x5800);
    auto emit = [&](int id, int priority, float pitch, float volume, bool loop, bool follows, float range) {
        if (audible)
            out.sounds[out.count++] = {id, priority, pitch, volume, loop, follows, range, 500};
    };
    double relativeSpeed = double(in.speed) / in.maximumSpeed;
    if ((in.flags0 & 15) != 2) {
        s.gear[player] = 0;
        s.brakeBlend[player] = 1;
        s.launchPlayed = false;
    }
    int oldGear = s.gear[player];
    constexpr float boundaries[]{0, .25f, .5f, .75f, 1};
    double lower = std::max(double(boundaries[oldGear]) - .1f, 0.);
    double upper = double(boundaries[oldGear + 1]) - -.1f;
    if (relativeSpeed < lower)
        --s.gear[player];
    if (relativeSpeed > upper)
        ++s.gear[player];
    s.gear[player] = std::clamp(s.gear[player], 0, 3);
    int gear = s.gear[player];
    constexpr float pitchRanges[4][2]{{.08f, .12f}, {.18f, .18f}, {.2f, .3f}, {.2f, .3f}};
    float gearPitch = float((double(pitchRanges[gear][0]) + pitchRanges[gear][1]) * .5);
    if (double(random.next()) * double(4.656612873077393e-10f) < .05f)
        random.next();
    float pitch = basePitch * gearPitch;
    int id = (player ? 0xb0 : 0xaa) + gear;
    if (in.flags1 & 0x4000)
        pitch *= 1.5f;
    else if (in.flags1 & 0x200) {
        pitch = .25f;
        id = player ? 0xb5 : 0xaf;
    }
    emit(id, 6, pitch, in.volume, true, false, 20);
    if ((in.flags1 & 0x2000) && !s.launchPlayed) {
        s.launchPlayed = true;
        random.next();
        emit(0x72, 7, .25f, in.volume, false, true, 10);
    }
    if (in.throttle > .5f && in.localPlayers == 1) {
        float volume = std::min(in.volume * 1.3f, 1.f);
        if (in.flags1 & 0x200)
            volume *= .3f;
        emit(player ? 0xb4 : 0xae, 6, basePitch * .2f, volume, true, false, 10);
    }
    if (in.flags0 & 0x200) {
        if (s.brakeBlend[player] == 1)
            emit(0x80, 6, basePitch * .25f, in.volume, false, true, 10);
        s.brakeBlend[player] = std::max(s.brakeBlend[player] - float(dt), 0.f);
    } else {
        if (s.brakeBlend[player] == 0)
            emit(0x7f, 6, basePitch * .25f, in.volume, false, true, 10);
        s.brakeBlend[player] = std::min(s.brakeBlend[player] + float(dt), 1.f);
    }
    if (oldGear > gear) {
        random.next();
        random.next();
    } else if (oldGear < gear) {
        float shiftPitch =
            float(double(basePitch) * (double(random.next()) * 4.656612873077393e-10f * .1 + .15));
        float shiftVolume =
            float((double(random.next()) * 4.656612873077393e-10f * .30000000000000004 + .5) * in.volume);
        emit(0x7a, 6, shiftPitch, shiftVolume, false, true, 10);
    }
    return out;
}
} // namespace rq
