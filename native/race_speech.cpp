// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_speech.hpp"
#include <stdexcept>
namespace rq {
void updateOriginalOvertakeSpeech(const std::vector<OvertakeSpeechRacer> &racers,
                                  std::array<int16_t, 20> &previousRanks, bool multiplayer,
                                  OriginalRandom &random, const OvertakeSpeechDispatch &dispatch) {
    if (racers.size() > previousRanks.size())
        throw std::invalid_argument("Too many racers for original speech history");
    auto chance = [&](double threshold) {
        return double(random.next()) * 4.656612873077393e-10f < threshold;
    };
    for (size_t slot = 0; slot < racers.size(); ++slot) {
        const auto &local = racers[slot];
        const bool lost = previousRanks[slot] < local.rank;
        const bool gained = local.rank < previousRanks[slot];
        if ((local.flags0 & 0x20) && local.rank > 0 && (lost || gained) &&
            ((lost ? local.rank == 2 : local.rank == 1) || chance(.25))) {
            const int adjacentRank = local.rank + (lost ? -1 : 1);
            for (size_t other = 0; other < racers.size(); ++other) {
                const auto &rival = racers[other];
                if (other == slot || rival.rank <= 0 || rival.rank != adjacentRank)
                    continue;
                if (rival.pilot != -1 && !(rival.flags0 & 0x20) && !(rival.flags1 & 0x4000000) &&
                    rival.lodDistance < 500 && !multiplayer) {
                    std::array<int, 5> candidates{21, 1, 23, 3, 20};
                    if (lost) {
                        if (chance(.5))
                            candidates = {rival.pilot == 14 ? 18 : 17, 18, 19, 20, 21};
                        else
                            candidates = {23, 23, 24, 25, 3};
                    }
                    if (dispatch)
                        dispatch(other, candidates, random);
                }
                break;
            }
        }
        previousRanks[slot] = local.rank;
    }
}
} // namespace rq
