// SPDX-License-Identifier: AGPL-3.0-or-later
#include "watto_behavior.hpp"
#pragma clang fp contract(off)
namespace rq {
float originalWattoEntry(int state,unsigned pilot,OriginalRandom &random,const OriginalSpeechDispatch &say) {
    auto unit=[&](){return float(random.next())*4.656612873077393e-10f;};
    if(state==0x1d) {
        std::array<int,5> lines;
        if(unit()<.5f)lines={48,49,50,34,43};
        else if(unit()<.5f)lines={35,36,37,38,39};
        else if(unit()<.8f||pilot==2)lines={24,46,19,41,43};
        else lines={25,32,44,25,32};
        if(say)say(lines,random);
    }else if(state==0x27&&unit()<.25f) {
        const auto lines=(unit()<.8f||pilot==2)?std::array<int,5>{42,50,49,51,19}:std::array<int,5>{44,25,32,44,25};
        if(say)say(lines,random);
    }
    return state==0x1d||state==0x20?float(double(random.next())*4.656612873077393e-10*2+3):0;
}
void advanceWattoBehavior(WattoBehavior &s,const WattoRoute &route,float time,float end,float dt,OriginalRandom &random,Vec3 player) {
    if(!std::isfinite(dt)||dt<0)throw std::runtime_error("Invalid Watto frame time");
    s.elapsed+=dt;
    auto arrived=[&](){return s.reached=length(s.target-s.position)<=10;};
    auto same=[](Vec3 a,Vec3 b){return a.x==b.x&&a.y==b.y&&a.z==b.z;};
    auto wrap=[](float v){if(v<-180)v+=360;if(v>180)v-=360;return v;};
    switch(s.state) {
    case 0x1d:
        if(double(time)>=double(end)-.1&&s.elapsed>s.delay) {
            if(s.target.x==route[1].x&&s.target.y==route[1].y) {
                if(int(double(random.next())*4.656612873077393e-10*6)==0){s.target=route[0];s.state=0x22;break;}
            }else if(s.target.x!=route[2].x||s.target.y!=route[2].y)break;
            s.state=0x27;
        }
        break;
    case 0x1e:
        if(!arrived()) {
            const auto delta=normalize(s.target-s.position);const float distance=dt*130;
            s.position={float(double(s.position.x)+double(delta.x)*distance),float(double(s.position.y)+double(delta.y)*distance),float(double(s.position.z)+double(delta.z)*distance)};
        }else {
            s.targetHeading=frontendDroidHeading(s.position.x-12,-116-s.position.y);
            if(same(s.target,route[2]))s.targetHeading=frontendDroidHeading(s.position.x-player.x,player.y-s.position.y);
            s.state=0x22;
        }
        break;
    case 0x1f:case 0x25:case 0x26:if(time>=end)s.state=0x20;break;
    case 0x20:if(double(time)>=double(end)-.1&&s.elapsed>s.delay)s.state=0x21;break;
    case 0x21:if(time>=end){s.target=route[1];s.state=0x22;}break;
    case 0x22: {
        const auto delta=s.target-s.position;
        if(length(delta)<=35&&s.position.z==-145)s.reached=true;
        float aim=s.targetHeading;
        if(!s.reached){aim=frontendDroidHeading(-delta.x,delta.y);arrived();}
        const float difference=wrap(aim-s.heading);
        if(difference>5||difference<-5) {
            const float duration=std::abs((s.position.z==-60?2.f:1.f)*difference*.011111111380159855f);
            if(duration>0)s.heading=wrap(float(double(std::min(dt,duration))/duration*difference+s.heading));
        }else {
            s.heading=aim;
            s.state=!s.reached?0x1e:s.target.x==route[0].x?0x1f:0x1d;
        }
        break;
    }
    case 0x23:case 0x24:case 0x27:if(time>=end)s.state=0x1d;break;
    default:throw std::runtime_error("Unsupported Watto state");
    }
}
}
