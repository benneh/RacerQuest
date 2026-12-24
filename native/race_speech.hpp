// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include <vector>
namespace rq {
struct OvertakeSpeechRacer {
    int16_t rank = 0;
    int pilot = 0;
    uint32_t flags0 = 0, flags1 = 0;
    int lodDistance = 0;
};
using OvertakeSpeechDispatch = std::function<void(size_t, const std::array<int, 5> &, OriginalRandom &)>;
// Judge F2 calls this after updating standings. Its callback runs speech
// selection immediately, before the next racer's chance/choice RNG draws.
void updateOriginalOvertakeSpeech(const std::vector<OvertakeSpeechRacer> &racers,
                                  std::array<int16_t, 20> &previousRanks, bool multiplayer,
                                  OriginalRandom &random, const OvertakeSpeechDispatch &dispatch);
} // namespace rq
