// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
namespace rq {
struct PodReflectionState {
    bool visible=false;
    Vec3 translation{};
    Mat4 transform() const {
        auto m=Mat4::translation(translation);m.m[10]=-1;return m;
    }
};
struct PodReflectionDebug {
    uint32_t flags=0,input=0;
    int level=0;
};
// Owned VA0x4709a0. A missing node is untouched; hiding retains translation.
// SpawnRacer0x465980 gives this shared detailed-pod root a negative Z basis.
inline void updateOriginalPodReflection(PodReflectionState &state,bool nodePresent,
        uint32_t flags0,uint32_t flags1,float groundZ,PodReflectionDebug debug={}) {
    if(!nodePresent)return;
    state.visible=(flags1&0x40)&&!(flags0&0x84000)&&
        !((debug.flags&0x100)&&debug.level&&(debug.input&0x1000));
    if(state.visible)state.translation={0,0,float(double(groundZ)*2-3)};
}
} // namespace rq
