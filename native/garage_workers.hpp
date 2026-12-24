// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
namespace rq {
// Original Elmo garage work cycles. Surface attachments and model clocks are
// supplied separately; a requested state runs its entry action after dispatch.
struct GarageWorkerBehavior {int state=14;float elapsed=0,delay=0;};
// Hangar's kind-zero worker controls one engine's display exhaust. Its stored
// power survives frames without a worker; only the displayed pair returns idle.
struct GarageEngineResponse {
    int worker=-1;
    unsigned targetHeader=0;
    float power=.1f;
    std::array<float,2> displayed{{.1f,.1f}};
    void advance(int state,float dt,OriginalRandom &);
};
// Initial chirps survive CPU/GPU staging. Once presented, hidden-frame events
// are discarded; leaving cannot replay them when a cached garage returns.
class GarageWorkerSounds {
    SoundEvents pending;
    OriginalSoundRequest loop{-1};
    bool presented=false;
  public:
    void beginFrame(){loop={-1};}
    void record(OriginalSoundRequest request) {
        if(request.sound<0)return;
        if(request.loop)loop=request;
        else pending.emit(request);
    }
    SoundEvents take(bool visible,bool audible) {
        SoundEvents result;
        if(!visible){if(presented)pending={};return result;}
        presented=true;
        if(audible){result=pending;if(loop.sound>=0)result.emit(loop);}
        pending={};return result;
    }
    void leave(){pending={};loop={-1};presented=true;}
};
OriginalSoundRequest originalGarageWorkerEntry(int state,float &delay,OriginalRandom &);
OriginalSoundRequest advanceGarageWorkerBehavior(GarageWorkerBehavior &,float clipTime,float clipEnd,
                                                 float dt,OriginalRandom &);
}
