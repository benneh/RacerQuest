// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "spatial_velocity.hpp"
#include "sound_events.hpp"
#include <cstdint>
namespace rq {
// Original device uses 3.28 game units/metre. The acoustic ratio follows
// OpenAL1.1 section3.5.2, not a claim of bit-identical proprietary A3D DSP:
// https://www.openal.org/documentation/openal-1.1-specification.pdf
constexpr float audioUnitsPerMetre=3.28f,audioSoundSpeed=343.3f*audioUnitsPerMetre;
float nativeDopplerRatio(Vec3 source,Vec3 listener,Vec3 sourceBackendVelocity,Vec3 listenerBackendVelocity);
void applyRivalDoppler(OriginalSoundRequest &request,float ratio);
class RivalDopplerScene {
    struct History {
        bool valid=false;uint64_t generation=0;Vec3 position;
        bool advance(Vec3 current,double dt,uint64_t identity,bool discontinuity);
    };
    History listener;
    std::array<History,12> sources{};
    Vec3 listenerPosition,listenerVelocity;
    bool listenerReady=false;
  public:
    void reset(){listener={};sources={};listenerReady=false;listenerVelocity={};}
    bool begin(Vec3 position,double dt,uint64_t generation,bool discontinuity=false);
    float source(unsigned slot,Vec3 position,double dt,uint64_t generation,bool audible,bool discontinuity=false);
    void forget(unsigned slot){if(slot<sources.size())sources[slot]={};}
};
}
