// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
#include <vector>
namespace rq {
constexpr unsigned headphoneMaxTaps = 640;
using HeadphoneFilters = std::array<std::array<float, headphoneMaxTaps>, 2>;
// Measured generic MIT KEMAR filtering, independent of the original A3D backend.
// Construction resamples immutable measurements off the audio callback.
class HeadphoneBank {
    unsigned rate_, taps_;
    std::vector<float> responses;
  public:
    explicit HeadphoneBank(unsigned rate);
    unsigned rate() const { return rate_; }
    unsigned taps() const { return taps_; }
    // Head coordinates: +X right, +Y up, +Z forward. Below -40deg clamps
    // to the lowest measured ring; no near-field or personalized HRTF claim.
    bool filters(Vec3 direction, HeadphoneFilters &out) const;
};
class HeadphoneVoice {
    HeadphoneFilters current{}, target{};
    std::array<float,2048> history{}; // Mirrored 1024-sample ring, contiguous FIR reads.
    Vec3 targetDirection{};
    unsigned cursor=0, taps=0, remaining=0;
    double wet=0, targetWet=0, blend=0;
    bool ready=false;
  public:
    void aim(const HeadphoneBank &,Vec3 direction,bool enabled);
    bool active() const { return ready&&(targetWet!=0||wet>=1e-5); }
    std::array<float,2> process(float left,float right,std::array<float,2> pan);
};
} // namespace rq
