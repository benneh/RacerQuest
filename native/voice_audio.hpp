// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "audio_assets.hpp"
#include "physics.hpp"
#include "race_cues.hpp"
#include <optional>
namespace rq {
struct VoiceCatalog {
    // Categories 0/1 have 23 pilot variants; remaining categories ignore variant.
    std::array<std::vector<std::vector<int>>, 8> sounds;
    std::array<float, 57> shopCooldown{};
    std::array<int, 22> racePreload{};
    GridIntroLines gridIntro;
    int resolve(int category, int variant, int id) const;
};
VoiceCatalog readVoiceCatalog(const std::string &executable, const std::vector<SoundMapEntry> &map);
struct VoiceState {
    std::array<float, 8> categoryCooldown{};
    std::array<float, 23> pilotCooldown{};
    std::array<int, 23> pilotLastCategory{};
    std::array<int, 3> recent{-1, -1, -1};
    unsigned recentWrite = 0;
    int delayedCategory = 0, delayedVariant = 0, delayedId = -1;
};
struct VoicePlayback {
    bool initialized = true, hasRacers = true, enabled = true;
    int localPlayers = 1;
    std::vector<uint32_t> durationMilliseconds;
    struct Live {
        int sound = -1, status = 0;
    };
    std::array<Live, 8> live;
};
struct VoiceEvent {
    OriginalSoundRequest request;
    Vec3 position;
    bool spatial = false;
};
std::optional<VoiceEvent> playOriginalVoice(VoiceState &state, const VoiceCatalog &catalog,
                                            const VoicePlayback &playback, int category, int variant, int id,
                                            const Vec3 *position = nullptr);
int randomOriginalVoice(VoiceState &state, const VoiceCatalog &catalog, const VoicePlayback &playback,
                        int category, int variant, const std::array<int, 5> &candidates,
                        OriginalRandom &random, std::optional<VoiceEvent> &event,
                        const Vec3 *position = nullptr);
std::optional<VoiceEvent> updateOriginalDelayedVoice(VoiceState &state, const VoiceCatalog &catalog,
                                                     const VoicePlayback &playback, float pause, double dt);
} // namespace rq
