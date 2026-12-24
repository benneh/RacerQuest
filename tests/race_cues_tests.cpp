// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_cues.hpp"
#include "race_rules.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("race_cues_tests oracle");
        std::ifstream in(argv[1]);
        unsigned countdown = 0, finish = 0;
        char kind;
        while (in >> kind) {
            bool ok = false;
            if (kind == 'C') {
                uint32_t flags, expected;
                float time, pitch, volume;
                int sound, priority, loop;
                in >> flags >> time >> expected >> sound >> priority >> pitch >> volume >> loop;
                auto cue = updateOriginalCountdownSound(flags, time);
                ok = flags == expected && cue.sound == sound &&
                     (sound == -1 || (cue.priority == priority && cue.pitch == pitch &&
                                      cue.volume == volume && cue.loop == bool(loop)));
                ++countdown;
            } else if (kind == 'F') {
                RaceScore score;
                uint32_t f0, f1 = 0, flags, expected;
                int count, rank, pilot, crossed;
                float lapTime, split, best;
                RaceVoiceCue want;
                in >> score.flags >> f0 >> count >> score.completedLaps >> rank >> pilot >> flags >>
                    lapTime >> split >> best >> crossed >> expected >> want.category >> want.variant >>
                    want.id >> want.delayedCategory >> want.delayedVariant >> want.delayedId;
                score.lapTimes.fill(lapTime);
                bool local = f0 & 0x20;
                bool awarded = updateOriginalRaceScore(score, f0, f1, best, count, crossed, split, 1. / 120);
                RaceVoiceCue cue;
                if (local && awarded && (score.flags & 2))
                    cue = originalFinishVoice(int16_t(rank), pilot, score.lapTimes[count - 1], best, flags);
                ok = flags == expected && cue.category == want.category && cue.variant == want.variant &&
                     cue.id == want.id && cue.delayedCategory == want.delayedCategory &&
                     cue.delayedVariant == want.delayedVariant && cue.delayedId == want.delayedId;
                ++finish;
            }
            if (!in || !ok)
                throw std::runtime_error("Race cue mismatch at " + std::to_string(countdown + finish));
        }
        if (countdown != 3000 || finish != 4000)
            throw std::runtime_error("Incomplete race cue oracle");
        std::cout << "PASS " << countdown << " original countdown and " << finish
                  << " original finish voice/record-flag/delayed-dispatch cases\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
