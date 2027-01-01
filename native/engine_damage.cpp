// SPDX-License-Identifier: AGPL-3.0-or-later
// Original functions 0x474cd0, 0x46aa30, 0x46ab10. Audio/haptic dispatch is external.
#include "physics.hpp"
namespace rq {
void takeOriginalEngineDamage(SpeedState &s, HeatState &h, EngineDamageState &d, const PodStats &stats,
                              unsigned part, float amount, bool invincible) {
    if (part >= 6 || invincible || (s.flags0 & 0x6000) || (s.flags1 & 0x2000000))
        return;
    s.flags0 &= ~0x800000u;
    d.damage[part] = std::min(1.f, float(double(stats.damageMultiplier) * amount + d.damage[part]));
    h.engineStatus[part] |= 1;
    d.worstDamage[part] = std::max(d.worstDamage[part], d.damage[part]);
    d.totalDamage += amount;
}
void applyOriginalEngineFireDamage(SpeedState &s, HeatState &h, EngineDamageState &d, const PodStats &stats,
                                   double dt, OriginalRandom &random) {
    for (unsigned part = 0; part < 6; ++part)
        if (h.engineStatus[part] & 8) {
            float amount = float((double(random.next()) * 4.656612873077393e-10f * .1f + .1f) * dt);
            takeOriginalEngineDamage(s, h, d, stats, part, amount);
        }
}
RepairEvent repairOriginalEngines(SpeedState &s, HeatState &h, EngineDamageState &d, const PodStats &stats,
                                  double dt, OriginalRandom &random, const OriginalSpeechDispatch &speech,
                                  bool *repairSpeechActive, float referenceRate) {
    RepairEvent event;
    d.repairTimer = float(d.repairTimer - dt);
    if (s.flags0 & 0x400)
        d.repairTimer = .1f;
    int selected = -1;
    for (int part = 0; part < 6; ++part) {
        if (h.engineStatus[part] & 4)
            selected = part;
        h.engineStatus[part] &= ~0x14u;
    }
    if (d.repairTimer > 0) {
        if (selected < 0) {
            float worst = 0;
            for (int part = 0; part < 6; ++part)
                if (d.damage[part] > worst && d.damage[part] > .5f) {
                    worst = d.damage[part];
                    selected = part;
                }
        }
        if (selected >= 0 && d.damage[selected] > double(d.worstDamage[selected]) * .5)
            h.engineStatus[selected] |= 4;
        if (!(s.flags1 & 0x40000))
            for (auto &status : h.engineStatus)
                if (status & 8)
                    status |= 0x10;
    }
    for (int part = 0; part < 6; ++part) {
        if (h.engineStatus[part] & 4) {
            event.repairing = true;
            d.damage[part] = float(dt * (double(d.worstDamage[part]) * .5f - d.worstDamage[part]) *
                                       stats.repairRate * .5f +
                                   d.damage[part]);
        }
        const double extinguish = referenceRate > 0 ? 1 - std::pow(.97, dt * referenceRate) : .03;
        if ((h.engineStatus[part] & 0x10) && double(random.next()) * 4.656612873077393e-10f < extinguish)
            h.engineStatus[part] &= ~8u;
    }
    if (s.flags0 & 0x20) {
        if (event.repairing) {
            const bool speak = double(random.next()) * 4.656612873077393e-10f < .15f;
            if (speak && speech && repairSpeechActive && !*repairSpeechActive) {
                speech({10, 10, 10, 10, 10}, random);
                *repairSpeechActive = true;
            }
        } else if (speech && repairSpeechActive && *repairSpeechActive) {
            speech({11, 11, 11, 11, 11}, random);
            *repairSpeechActive = false;
        }
    }
    bool left = false, right = false;
    for (int part = 0; part < 6; ++part)
        if (d.damage[part] >= 1.f)
            (part < 3 ? left : right) = true;
    if (left || right) {
        d.warningTimer = float(d.warningTimer - dt);
        if (s.flags0 & 0x40000000)
            d.warningTimer = 0;
    } else
        d.warningTimer = float(double(random.next()) * 4.656612873077393e-10f * 4.f + 6.f);
    if (d.warningTimer <= 0) {
        event.explodeSide = left && right ? (double(random.next()) * 4.656612873077393e-10f < .5f ? 1 : 2)
                            : left        ? 1
                            : right       ? 2
                                          : 0;
    }
    return event;
}
} // namespace rq
