// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
namespace rq {
// Audio callback is the only producer; output-monitor worker is the consumer.
// Each callback advances the film for a prefix, then may output paused/starved
// silence. Retain that mapping until the speaker reaches it.
class CinematicOutputTimeline {
public:
    bool push(uint64_t streamStart,uint64_t movieStart,unsigned frames,unsigned advanced){
        if(!frames || advanced>frames)return false;
        const auto w=write.load(std::memory_order_relaxed);
        if(w-read.load(std::memory_order_acquire)>=capacity)return false;
        segments[w%capacity]={streamStart,movieStart,frames,advanced};
        write.store(w+1,std::memory_order_release);
        return true;
    }
    uint64_t position(uint64_t speakerFrame){
        auto r=read.load(std::memory_order_relaxed);
        const auto w=write.load(std::memory_order_acquire);
        while(r<w){
            const auto &s=segments[r%capacity];
            if(speakerFrame<s.streamStart)break;
            const auto offset=std::min<uint64_t>(speakerFrame-s.streamStart,s.advanced);
            last=std::max(last,s.movieStart+offset);
            if(speakerFrame<s.streamStart+s.frames)break;
            ++r;
        }
        read.store(r,std::memory_order_release);
        return last;
    }
private:
    static constexpr uint64_t capacity=1024;
    struct Segment {uint64_t streamStart,movieStart;unsigned frames,advanced;};
    std::array<Segment,capacity> segments{};
    std::atomic<uint64_t> read{0},write{0};
    uint64_t last=0; // Consumer only. Device timestamp corrections cannot rewind video.
};
}
