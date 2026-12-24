// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include "spatial_audio.hpp"
namespace rq {
// Retail local gear/thrust loops are aggregate layers, not one sample per
// engine. Anchor their existing voices to the displayed engine group's centre.
struct LocalEngineEmitter {
    std::array<Vec3,4> centres{};
    std::array<bool,4> present{};
    unsigned count=0;
    bool position(const std::array<Mat4,5> &parts,Vec3 &out) const;
};
LocalEngineEmitter prepareLocalEngineEmitter(const PodModel &pod);
void applyLocalEngineHeadphones(SoundEvents &,Vec3 source,const AudioListener &,bool enabled);
} // namespace rq
