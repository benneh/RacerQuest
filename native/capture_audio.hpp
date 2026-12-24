// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <atomic>
#include <algorithm>
#include <cstdint>

namespace rq {
// Single AAudio producer, encoder thread consumer. Static storage keeps the tap
// alive across audio stream replacement and shutdown.
struct CaptureAudio {
    static constexpr unsigned capacity = 262144;
    int16_t samples[capacity];
    std::atomic<unsigned> written{0}, read{0}, rate{0};
    std::atomic<bool> lost{false};
    void push(const float *src, unsigned count, unsigned hz) {
        unsigned expected = rate.load();
        if (!expected) return;
        unsigned w = written.load();
        if (expected != hz || count > capacity - (w - read.load())) {
            lost = true;
            return;
        }
        for (unsigned i=0; i<count; ++i)
            samples[(w+i)%capacity] = int16_t(std::clamp(src[i],-1.f,1.f)*32767.f);
        written = w+count;
    }
};
inline CaptureAudio captureAudio;
}
