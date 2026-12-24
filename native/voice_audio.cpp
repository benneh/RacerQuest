// SPDX-License-Identifier: AGPL-3.0-or-later
#include "voice_audio.hpp"
#include "original_audio_tables.hpp"
#include <cstdio>
#include <unordered_map>
#pragma clang fp contract(off)
namespace rq {
int VoiceCatalog::resolve(int category, int variant, int id) const {
    if (category < 0 || category >= int(sounds.size()))
        return -1;
    if (category >= 2)
        variant = 0;
    const auto &variants = sounds[category];
    if (variant < 0 || variant >= int(variants.size()) || id < 1 || id >= int(variants[variant].size()))
        return -1;
    return variants[variant][id];
}
VoiceCatalog readVoiceCatalog(const std::string &path, const std::vector<SoundMapEntry> &map) {
    AudioTables tables(path);
    VoiceCatalog out;
    constexpr unsigned address[] = {0x4b7fb0, 0x4b8018, 0x4b8068, 0x4b80e0,
                                    0x4b80f0, 0x4b81c0, 0x4b8318, 0x4b83f0};
    constexpr int limits[] = {50, 37, 56, 4, 103, 168, 104, 167};
    if (map.size() > 8192)
        throw std::runtime_error("Voice sound map exceeds limit");
    std::unordered_map<std::string, int> names;
    for (unsigned i = 0; i < map.size(); ++i)
        names.emplace(map[i].filename, int(i));
    for (int category = 0; category < 8; ++category) {
        const std::string prefix = tables.text(tables.u32(0x4b86c8 + category * 4));
        out.sounds[category].resize(category < 2 ? 23 : 1);
        for (unsigned variant = 0; variant < out.sounds[category].size(); ++variant) {
            std::string fullPrefix = category < 2 ? tables.text(tables.u32(0x4b86e8 + variant * 4)) : "";
            fullPrefix += prefix;
            auto &ids = out.sounds[category][variant];
            ids.assign(limits[category] + 1, -1);
            for (int id = 1; id <= limits[category]; ++id) {
                if (tables.i16(address[category] + 2 * id) < 0)
                    continue;
                char number[8];
                std::snprintf(number, sizeof(number), "%03d", id);
                const std::string stem = fullPrefix + number;
                auto found = names.find(stem + ".wav");
                if (found == names.end())
                    found = names.find(stem + "a.wav");
                if (found != names.end())
                    ids[id] = found->second;
            }
        }
    }
    for (unsigned i = 1; i < out.shopCooldown.size(); ++i)
        out.shopCooldown[i] = tables.f32(0x4b85e4 + 4 * i);
    for (unsigned i = 0; i < out.racePreload.size(); ++i)
        out.racePreload[i] = int(tables.u32(0x4b9098 + 4 * i));
    for (unsigned i = 0; i < out.gridIntro.direct.size(); ++i) {
        out.gridIntro.direct[i] = tables.i16(0x4c4a98 + 2 * i);
        out.gridIntro.reply[i] = tables.i16(0x4c4a68 + 2 * i);
    }
    return out;
}
std::optional<VoiceEvent> playOriginalVoice(VoiceState &s, const VoiceCatalog &catalog,
                                            const VoicePlayback &playback, int category, int variant, int id,
                                            const Vec3 *position) {
    if (playback.hasRacers && (!playback.localPlayers || !playback.enabled))
        return {};
    const int sound = playback.initialized ? catalog.resolve(category, variant, id) : -1;
    if (sound < 0)
        return {};
    float &cooldown = category < 2 ? s.pilotCooldown[variant] : s.categoryCooldown[category];
    if (cooldown > 0)
        return {};
    if (!(category == 6 && id == 39) && std::find(s.recent.begin(), s.recent.end(), sound) != s.recent.end())
        return {};
    for (const auto &live : playback.live)
        if (live.sound == sound && live.status == 1)
            return {};
    s.recent[s.recentWrite % s.recent.size()] = sound;
    s.recentWrite = (s.recentWrite + 1) % s.recent.size();
    // Retail truncates milliseconds to whole seconds before adding its one-second gap.
    cooldown = float(size_t(sound) < playback.durationMilliseconds.size()
                         ? playback.durationMilliseconds[sound] / 1000u
                         : 0u) +
               1.f;
    if (category < 2)
        s.pilotLastCategory[variant] = category;
    else if (category == 2)
        cooldown = catalog.shopCooldown[id] + .25f;
    VoiceEvent event;
    event.request = {
        sound, 7, .25f, 1, false, position != nullptr, position ? 15.f : 0.f, position ? 20000.f : 0.f};
    if (position) {
        event.position = *position;
        event.spatial = true;
    }
    return event;
}
int randomOriginalVoice(VoiceState &s, const VoiceCatalog &catalog, const VoicePlayback &playback,
                        int category, int variant, const std::array<int, 5> &candidates,
                        OriginalRandom &random, std::optional<VoiceEvent> &event, const Vec3 *position) {
    event.reset();
    std::array<int, 5> valid;
    unsigned count = 0;
    for (int id : candidates)
        if (playback.initialized && catalog.resolve(category, variant, id) != -1)
            valid[count++] = id;
    if (!count)
        return -1;
    const int index = int(double(random.next()) * double(4.656612873077393e-10f) * (count + 1));
    const int chosen = valid[unsigned(std::max(0, index)) % count];
    event = playOriginalVoice(s, catalog, playback, category, variant, chosen, position);
    return chosen;
}
std::optional<VoiceEvent> updateOriginalDelayedVoice(VoiceState &s, const VoiceCatalog &catalog,
                                                     const VoicePlayback &playback, float pause, double dt) {
    if (pause > 0)
        s.delayedId = -1;
    std::optional<VoiceEvent> event;
    auto update = [&](auto &timers) {
        for (float &timer : timers) {
            if (timer < 0)
                continue;
            // The x87 routine subtracts the full double frame interval and tests
            // that result before storing back to its float timer.
            const double remaining = double(timer) - dt;
            timer = float(remaining);
            if (remaining <= 0 && s.delayedId != -1) {
                event =
                    playOriginalVoice(s, catalog, playback, s.delayedCategory, s.delayedVariant, s.delayedId);
                s.delayedId = -1;
            }
        }
    };
    update(s.categoryCooldown);
    update(s.pilotCooldown);
    return event;
}
} // namespace rq
