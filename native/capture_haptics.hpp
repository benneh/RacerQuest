// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
namespace rq {
// Poll once per frame. Gaps are measured from the actual pulse dispatch so a
// slow frame cannot bunch the remaining pulses together.
class CaptureHaptics {
    bool pending=false, announced=false;
    int remaining=0, duration=0, gap=0;
    int64_t next=0;
    void pattern(int count,int lengthMs,int gapMs) {
        remaining=count;
        duration=lengthMs;
        gap=gapMs;
        next=0;
    }
public:
    void begin() { pending=true; announced=false; }
    bool busy(int64_t now) const { return remaining || now<next; }
    int poll(int64_t now,bool active,bool written,bool saved) {
        if (pending && !active) {
            pending=false;
            if (saved) pattern(2,170,160);
            else pattern(3,90,90);
        } else if (pending && written && !announced) {
            announced=true;
            pattern(1,360,0);
        }
        if (!remaining || now<next) return 0;
        --remaining;
        next=now+duration+(remaining ? gap : 60);
        return duration;
    }
};
}
