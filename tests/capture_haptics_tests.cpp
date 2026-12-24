// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../native/capture_haptics.hpp"
#include <cassert>
#include <cstdio>
int main() {
    rq::CaptureHaptics h;
    assert(!h.poll(100,false,false,false));
    h.begin();
    assert(!h.poll(110,true,false,false));
    assert(h.poll(200,true,true,false)==360);
    assert(h.busy(550));
    assert(!h.poll(900,true,true,false));
    assert(!h.busy(900));
    assert(h.poll(1000,false,true,true)==170);
    assert(h.busy(1250));
    assert(!h.poll(1329,false,true,true));
    assert(h.poll(1330,false,true,true)==170);
    assert(!h.poll(1800,false,true,true));
    assert(!h.busy(1800));
    h.begin();
    assert(h.poll(2000,false,false,false)==90);
    assert(h.poll(2300,false,false,false)==90);
    assert(!h.poll(2301,false,false,false));
    assert(h.poll(2480,false,false,false)==90);
    assert(!h.poll(2700,false,false,false));
    h.begin();
    assert(h.poll(3000,true,true,false)==360);
    assert(h.poll(3100,false,true,false)==90);
    h={};
    assert(!h.poll(3600,false,true,false));
    puts("Capture start, save, error, interruption and pulse spacing checks passed");
}
