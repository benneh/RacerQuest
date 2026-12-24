// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_cues.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 2) throw std::runtime_error("lap_voice_tests oracle");
        std::ifstream input(argv[1]);
        unsigned count = 0;
        int laps, paused, expectedCall;
        float elapsed, last, best, cooldown;
        uint32_t flags, expectedFlags;
        while (input >> laps >> elapsed >> last >> best >> flags >> cooldown >> paused >>
               expectedFlags >> expectedCall) {
            const auto cue = originalLapRecordVoice(laps, elapsed, last, best, cooldown, flags);
            if (flags != expectedFlags ||
                (expectedCall ? (cue.category != 6 || cue.variant != 0 || cue.id != 39)
                              : cue.category != -1))
                throw std::runtime_error("Original lap announcement mismatch at " + std::to_string(count));
            ++count;
        }
        if (count != 2400 || !input.eof())
            throw std::runtime_error("Incomplete lap announcement oracle");
        std::cout << "PASS " << count << " original lap record timing/blink/cooldown/flag cases\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
