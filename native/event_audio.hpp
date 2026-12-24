// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "recovery.hpp"
namespace rq {
inline SoundEvents originalBoostSounds(const BoostChargeEvent &event) {
    SoundEvents result;
    if (event.fired)
        result.sounds[result.count++] = {114, 7, event.soundPitch, 1, false, true, 10, 500};
    return result;
}
inline SoundEvents originalExplosionSounds(const ExplosionEvent &event) {
    SoundEvents result;
    if (event.started && event.side)
        for (unsigned i = 0; i < event.sounds.size(); ++i)
            result.sounds[result.count++] = {
                int(event.sounds[i]), 7, event.pitches[i], 1, false, false, 10, 500};
    return result;
}
} // namespace rq
