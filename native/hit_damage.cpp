// SPDX-License-Identifier: AGPL-3.0-or-later
#include "physics.hpp"
namespace rq {
uint32_t applyOriginalHitDamage(SpeedState &s, HeatState &heat, EngineDamageState &damage,
                                const PodStats &stats, WallHitEvent hit, OriginalRandom &random,
                                int lodDistance, bool hasScore, bool invincible,
                                OriginalSoundRequest *impactAudio, float currentSpeed,
                                bool spatialLocalImpact, const OriginalSpeechDispatch &speech) {
    if (impactAudio)
        *impactAudio = {-1};
    if (!hasScore)
        return 0;
    float force = hit.force;
    if (s.flags0 & 0x40000000)
        force *= 4.f;
    force *= .0005000000237487257f;
    std::array<unsigned, 6> parts{};
    unsigned count = 0;
    bool impactSound = false;
    auto chance = [&](double probability) {
        return double(random.next()) * 4.656612873077393e-10f < probability;
    };
    switch (hit.type) {
    case 0x426f746d: // Botm: spread landing damage, allowing repeated parts.
        count = unsigned(std::clamp(int(force), 1, 6));
        for (unsigned i = 0; i < count; ++i)
            parts[i] = random.next() % 6;
        impactSound = true;
        break;
    case 0x4b506f77: // KPow
        parts[count++] = 3;
        if (chance(.5))
            parts[count++] = 0;
        if (chance(.25))
            parts[count++] = 4;
        if (chance(.25))
            parts[count++] = 1;
        impactSound = true;
        break;
    case 0x52744674:   // RtFt
    case 0x4c744674:   // LtFt
    case 0x52745364:   // RtSd
    case 0x4c745364: { // LtSd
        bool right = hit.type == 0x52744674 || hit.type == 0x52745364;
        bool front = hit.type == 0x52744674 || hit.type == 0x4c744674;
        unsigned side = right ? 3 : 0;
        parts[count++] = side;
        if (chance(.5))
            parts[count++] = front ? 3 - side : side + 1;
        if (chance(.25))
            parts[count++] = side + (front ? 1 : 2);
        break;
    }
    case 0x56684c74: // VhLt: vehicle bump
        count = 4;
        for (unsigned i = 0; i < count; ++i)
            parts[i] = random.next() % 6;
        damage.vehicleBumpTimer = float(double(random.next()) * 4.656612873077393e-10f * 6.f + 2.f);
        break;
    case 0x54323031: // T201: destructible trigger
        count = 3;
        for (unsigned i = 0; i < count; ++i)
            parts[i] = random.next() % 6;
        impactSound = true;
        break;
    default:
        return 0;
    }
    damage.hitFlashTimer = 1;
    float amount = hit.type == 0x54323031 ? force * .3333333432674408f : force / float(count);
    uint32_t selected = 0;
    for (unsigned i = 0; i < count; ++i) {
        selected |= 1u << parts[i];
        takeOriginalEngineDamage(s, heat, damage, stats, parts[i], amount, invincible);
    }
    // Capture the original pitch draw rather than drawing again in presentation.
    if (lodDistance < 500) {
        if (impactSound) {
            float pitch = float(double(random.next()) * 4.656612873077393e-10f * .3f + .1f);
            float volume = std::min(float(double(currentSpeed) * .002f + .75f), 1.f);
            if (impactAudio)
                *impactAudio = {55, 6,  pitch, volume, false, bool(s.flags0 & 0x20) && spatialLocalImpact,
                                10, 200};
        }
        if ((s.flags0 & 0x20) && chance(.15f) && speech) {
            if (hit.type == 0x426f746d)
                speech({7, 7, 7, 8, 8}, random);
            else if (hit.type == 0x56684c74)
                speech({1, 6, 5, 6, 5}, random);
            else
                speech({5, 6, 5, 6, 7}, random);
        }
    }
    return selected;
}
} // namespace rq
