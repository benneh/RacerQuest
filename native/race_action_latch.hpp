// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
namespace rq {
// Deliver an input edge once, even when display and fixed-step rates differ.
// Pausing or losing focus requires a release before another press is accepted.
class RaceActionLatch {
    bool armed=false, held=false, pending=false;
  public:
    void suppress(){armed=false;held=false;pending=false;}
    void sample(bool down,bool enabled){
        if(!enabled){suppress();return;}
        if(!down)armed=true;
        if(armed&&down&&!held)pending=true;
        held=down;
    }
    bool take(){const bool result=pending;pending=false;return result;}
};
} // namespace rq
