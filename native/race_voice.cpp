// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_voice.hpp"
#include <unordered_map>
namespace rq {
std::shared_ptr<const RaceVoiceAssets> loadRaceVoiceAssets(const std::string &executable,
                                                           const std::string &directory) {
    auto out = std::make_shared<RaceVoiceAssets>();
    const auto map = readOriginalSoundMap(directory);
    out->catalog = readVoiceCatalog(executable, map);
    out->durationMilliseconds.resize(map.size());
    std::unordered_map<std::string, std::shared_ptr<const PcmSound>> decoded;
    auto load = [&](int id) {
        if (id < 0)
            return;
        if (size_t(id) >= out->bank.sounds.size() || size_t(id) >= map.size())
            throw std::runtime_error("Unsupported or missing race sound ID");
        auto &sound = decoded[map[id].filename];
        if (!sound)
            sound = std::make_shared<PcmSound>(loadOriginalSound(directory, map[id]));
        out->bank.sounds[id] = sound;
        out->durationMilliseconds[id] = uint32_t(sound->frames() * 1000 / sound->sampleRate);
    };
    for (const auto &pilot : out->catalog.sounds[1])
        for (int id : pilot)
            load(id);
    for(int pilot=0;pilot<23;++pilot)
        for(int line:{1,2,3,5,6,8,9,14,18})load(out->catalog.resolve(0,pilot,line));
    for(int id:out->catalog.sounds[2][0])load(id);
    for(int id:out->catalog.sounds[3][0])load(id);
    load(89);
    load(out->catalog.resolve(6, 0, 39));
    load(out->catalog.resolve(5, 0, 1));
    for (unsigned i = 0; i < out->catalog.gridIntro.direct.size(); ++i) {
        const int line = out->catalog.gridIntro.direct[i];
        load(out->catalog.resolve(line < 0 ? 7 : 5, 0, std::abs(line)));
        load(out->catalog.resolve(5, 0, out->catalog.gridIntro.reply[i]));
    }
    return out;
}
RaceVoiceController::RaceVoiceController(std::shared_ptr<const RaceVoiceAssets> resources)
    : assets(std::move(resources)) {
    if (!assets)
        throw std::invalid_argument("Race voices need loaded assets");
    playback.durationMilliseconds = assets->durationMilliseconds;
}
void RaceVoiceController::reset() {
    state = {};
    playback.live = {};
}
OriginalSoundRequest RaceVoiceController::advance(double dt, const std::array<int, 16> &playing) {
    updateLive({assets->catalog.resolve(state.delayedCategory, state.delayedVariant, state.delayedId), -1, -1,
                -1, -1},
               playing);
    auto event = updateOriginalDelayedVoice(state, assets->catalog, playback, 0, dt);
    return event ? event->request : OriginalSoundRequest{-1};
}
OriginalSoundRequest RaceVoiceController::playCue(const RaceVoiceCue &cue,
                                                  const std::array<int, 16> &playing) {
    if (cue.category < 0)
        return {-1};
    updateLive({assets->catalog.resolve(cue.category, cue.variant, cue.id), -1, -1, -1, -1}, playing);
    auto event = playOriginalVoice(state, assets->catalog, playback, cue.category, cue.variant, cue.id);
    // 0x4277b0 saves the reply even if the immediate line was suppressed.
    if (cue.delayedCategory >= 0) {
        state.delayedCategory = cue.delayedCategory;
        state.delayedVariant = cue.delayedVariant;
        state.delayedId = cue.delayedId;
    }
    return event ? event->request : OriginalSoundRequest{-1};
}
SoundEvents RaceVoiceController::ceremony(CeremonySpeech &sequence,int winner,int announcer,int reply,
        double dt,bool active,const std::array<int,16> &playing) {
    if(winner<0||winner>=23||announcer<1||announcer>4||reply<1||reply>168||sequence.phase>3||!std::isfinite(dt)||dt<0)
        throw std::invalid_argument("Invalid ceremony speech request");
    SoundEvents events;if(!active)return events;
    auto emit=[&](OriginalSoundRequest request){if(request.sound>=0)events.emit(request);};
    if(!sequence.phase) {
        cancelReply();emit(playCue({3,0,announcer},playing));sequence.phase=1;
    }else emit(advance(dt,playing));
    if(sequence.phase==1&&state.categoryCooldown[3]<=0) {
        emit(playCue({5,0,reply},playing));sequence.phase=2;
    }
    if(sequence.phase==2&&state.categoryCooldown[3]<=0&&state.categoryCooldown[5]<=0) {
        emit(playCue({1,winner,15},playing));sequence.phase=3;
    }
    const float volume=state.categoryCooldown[3]>0||state.categoryCooldown[5]>0?.75f:1.f;
    events.emit({5,6,.25f,volume,true});return events;
}
OriginalSoundRequest RaceVoiceController::lapRecord(int completedLaps, float currentLapTime,
                                                    float lastLap, float bestLap, uint32_t &speechFlags,
                                                    const std::array<int, 16> &playing) {
    return playCue(originalLapRecordVoice(completedLaps, currentLapTime, lastLap, bestLap,
                                         state.categoryCooldown[6], speechFlags), playing);
}
OriginalSoundRequest RaceVoiceController::gridIntro(GridIntroduction &intro, unsigned favorite,
                                                   bool favoriteLocal, int racerCount, double dt,
                                                   uint32_t &speechFlags, OriginalRandom &random,
                                                   const std::array<int, 16> &playing) {
    if (!intro.active)
        return {-1};
    return playCue(originalGridIntroVoice(assets->catalog.gridIntro, favorite, favoriteLocal, racerCount,
                                         1, intro.voiceDelay, dt, speechFlags, random), playing);
}
void RaceVoiceController::updateLive(const std::array<int, 5> &ids, const std::array<int, 16> &playing) {
    playback.live = {};
    unsigned slot = 0;
    for (int id : ids)
        if (id >= 0 && std::find(playing.begin(), playing.end(), id) != playing.end())
            playback.live[slot++] = {id, 1};
}
OriginalSoundRequest RaceVoiceController::speak(int pilot, const std::array<int, 5> &candidates,
                                                OriginalRandom &random, Vec3 position,
                                                const std::array<int, 16> &playing) {
    // At most five possible sound IDs need playback-status queries. This lets
    // the original eight-entry duplicate gate inspect our 16-voice mixer.
    std::array<int, 5> ids;
    std::transform(candidates.begin(), candidates.end(), ids.begin(),
                   [&](int cue) { return assets->catalog.resolve(1, pilot, cue); });
    updateLive(ids, playing);
    std::optional<VoiceEvent> event;
    randomOriginalVoice(state, assets->catalog, playback, 1, pilot, candidates, random, event, &position);
    return event ? event->request : OriginalSoundRequest{-1};
}
} // namespace rq
