// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "audio_mixer.hpp"
#include "race_cues.hpp"
#include "voice_audio.hpp"
namespace rq {
struct RaceVoiceAssets {
    VoiceCatalog catalog;
    EngineSoundBank bank;
    std::vector<uint32_t> durationMilliseconds;
};
// Worker-only owned asset loading. Loads pilot race dialogue, countdown/finish
// cues, starting-grid introductions, podium speech and the lap-record announcer;
// other flyover dialogue is separate. Also preloads Watto and pilot shop/idle replies
// for the independent shop speech controller, without loading on the render thread.
std::shared_ptr<const RaceVoiceAssets> loadRaceVoiceAssets(const std::string &executable,
                                                           const std::string &dataDirectory);
class RaceVoiceController {
    std::shared_ptr<const RaceVoiceAssets> assets;
    VoiceState state;
    VoicePlayback playback;
    void updateLive(const std::array<int, 5> &ids, const std::array<int, 16> &playing);

  public:
    struct CeremonySpeech {unsigned phase=0;};
    explicit RaceVoiceController(std::shared_ptr<const RaceVoiceAssets> assets);
    void reset();
    OriginalSoundRequest advance(double dt, const std::array<int, 16> &playing = {});
    OriginalSoundRequest playCue(const RaceVoiceCue &cue, const std::array<int, 16> &playing);
    SoundEvents ceremony(CeremonySpeech &,int winner,int announcer,int reply,double dt,bool active,
                         const std::array<int,16> &playing);
    OriginalSoundRequest lapRecord(int completedLaps, float currentLapTime, float lastLap,
                                  float bestLap, uint32_t &speechFlags,
                                  const std::array<int, 16> &playing);
    OriginalSoundRequest gridIntro(GridIntroduction &intro, unsigned favorite, bool favoriteLocal,
                                  int racerCount, double dt, uint32_t &speechFlags, OriginalRandom &random,
                                  const std::array<int, 16> &playing);
    void cancelReply() {
        state.delayedId = -1;
    }
    OriginalSoundRequest speak(int pilot, const std::array<int, 5> &candidates, OriginalRandom &random,
                               Vec3 position, const std::array<int, 16> &playing);
};
} // namespace rq
