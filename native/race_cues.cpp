// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_cues.hpp"
namespace rq {
RaceVoiceCue originalGridIntroVoice(const GridIntroLines &lines, unsigned favorite, bool favoriteLocal,
                                   int racerCount, int localPlayers, float &delay, double dt,
                                   uint32_t &speechFlags, OriginalRandom &random) {
    if (delay > 0)
        delay = float(double(delay) - dt);
    if (delay > 0 || localPlayers >= 2 || racerCount <= 1 || (speechFlags & 0x200000) ||
        favorite >= lines.direct.size())
        return {};
    const int line = lines.direct[favorite];
    RaceVoiceCue cue{5, 0, 1, 5, 0, lines.reply[favorite]};
    // Retail consumes the chance draw before testing whether a local pilot is the favorite.
    if (line && double(random.next()) * 0x1p-31 >= .5 && favoriteLocal)
        cue = {line < 0 ? 7 : 5, 0, std::abs(line)};
    speechFlags |= 0x200000;
    return cue;
}
RaceVoiceCue originalLapRecordVoice(int completedLaps, float currentLapTime, float lastLap,
                                   float bestLap, float recordCooldown, uint32_t &speechFlags) {
    if (completedLaps <= 0)
        return {};
    const float fade = float(1. - double(currentLapTime) * .25);
    if (fade <= 0 || fade >= 1) {
        if (recordCooldown <= 0)
            speechFlags &= ~0x100000u;
    } else if (lastLap <= bestLap && (int(double(fade) * 16.) & 1) &&
               !(speechFlags & 0x100000)) {
        speechFlags |= 0x100000;
        return {6, 0, 39};
    }
    return {};
}
OriginalSoundRequest updateOriginalCountdownSound(uint32_t &flags, float time) {
    uint32_t bit = 0;
    if ((flags & 15) == 0) {
        if (time > 2 && time < 3)
            bit = 0x100;
        else if (time > 1 && time < 2)
            bit = 0x200;
        else if (time > 0 && time < 1)
            bit = 0x400;
    }
    if (!(flags & bit))
        return {-1};
    flags &= ~bit;
    return {89, 7, .25f, 1, false};
}
RaceVoiceCue originalFinishVoice(int16_t rank, int pilot, float lastLap, float bestLap,
                                 uint32_t &speechFlags) {
    RaceVoiceCue cue;
    const int pilotLine = rank == 1 ? 15 : 16;
    if (bestLap < lastLap) {
        if (rank == 1 || rank >= 5)
            cue = {1, pilot, pilotLine};
    } else if (!(speechFlags & 0x100000)) {
        if (rank == 1 || rank >= 5)
            cue = {1, pilot, pilotLine, 6, 0, 39};
        else
            cue = {6, 0, 39};
        speechFlags |= 0x100000;
    }
    return cue;
}
} // namespace rq
