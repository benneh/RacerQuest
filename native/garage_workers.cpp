// SPDX-License-Identifier: AGPL-3.0-or-later
#include "garage_workers.hpp"
#include <stdexcept>
namespace rq {
#pragma clang fp contract(off)
void GarageEngineResponse::advance(int state,float dt,OriginalRandom &random) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid garage engine frame time");
    displayed={.1f,.1f};
    if(worker<0)return;
    if(state==13||state==15)power-=dt;
    else if(state==14)power=float(double(random.next())*0x1p-31*.4-.2+double(power));
    if(double(power)<.1)power=.1f;
    if(double(power)>1.5)power=1.5f;
    displayed[targetHeader==2?0:1]=power;
}
OriginalSoundRequest originalGarageWorkerEntry(int state,float &delay,OriginalRandom &random) {
    if(state==8)return {double(random.next())*0x1p-31>=double(.3f)?50:49,6,.25f,.5f,false};
    if(state==14)delay=float(double(random.next())*0x1p-31*4+8);
    else if(state!=7&&state!=9&&state!=13&&state!=15)throw std::runtime_error("Invalid garage worker state");
    return {-1};
}
OriginalSoundRequest advanceGarageWorkerBehavior(GarageWorkerBehavior &s,float time,float end,float dt,OriginalRandom &random) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid garage worker frame time");
    s.elapsed+=dt;
    switch(s.state) {
    case 7:if(time>=end)s.state=8;break;
    case 8: {
        const auto chance=int(double(random.next())*0x1p-31*3);
        if(chance==0&&double(time)>=double(end)-.1)s.state=9;
        return {51,6,.25f,.5f,true};
    }
    case 9:if(time>=end)s.state=7;break;
    case 13:if(time>=end)s.state=14;break;
    case 14:if(double(time)>=double(end)-.1&&s.delay<s.elapsed)s.state=15;break;
    case 15:if(time>=end)s.state=13;break;
    default:throw std::runtime_error("Invalid garage worker state");
    }
    return {-1};
}
}
