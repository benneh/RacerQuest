// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend.hpp"
#include "physics.hpp"
namespace rq {
#pragma clang fp contract(off)
PilotIdleFrame originalPilotIdleFrame(const ShopPilotState &s,unsigned slot,float elapsed,float delay,
                                      float clipTime,float clipEnd,float dt,OriginalRandom &random) {
    if(!std::isfinite(dt)||dt<0||(s.state!=17&&s.state!=18))throw std::runtime_error("Invalid pilot idle frame");
    PilotIdleFrame result{elapsed,delay,s.position};
    if(s.state==17) {
        const double time=double(elapsed)+dt;result.elapsed=float(time);
        if(time>=delay){result.nextState=18;result.checkWaypoint=true;}
        else if(int(double(random.next())*0x1p-31*101)==0&&slot==28) {
            const auto p=s.position,t=s.target;
            result.position={float(double(p.x)*.95f+double(t.x)*.05f),float(double(p.y)*.95f+double(t.y)*.05f),float(double(p.z)*.95f+double(t.z)*.05f)};
        }
    }else if(clipTime>=clipEnd) {
        result.elapsed=0;result.delay=float(double(random.next())*0x1p-31*2+3);result.nextState=17;
    }
    return result;
}
}
