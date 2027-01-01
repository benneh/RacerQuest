// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_hud.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
namespace rq {
namespace {
using Colour=std::array<uint8_t,4>;
constexpr uint32_t boosting=0x800000,boostReady=0x200000,repairingFlag=0x400;
constexpr double unit=4.656612873077393e-10;
int whole(double v) {return int(v);}
uint8_t byte(int v) {return uint8_t(v);}
int limit(int v) {return std::max(0,std::min(255,v));}
struct Writer {
    RaceHudState &state;const RaceHudInput &in;const RaceHudLabels &labels;RaceHudFrame out;
    double random() {return double(state.random.next())*unit;}
    // `rand * 127 + 128`, or the fixed value the original uses while paused.
    double shimmer() {return in.paused?223.25:random()*127+128;}
    void sprite(int slot,int x,int y,float sx,float sy,Colour c) {out.sprites.push_back({slot,x,y,sx,sy,c});}
    void text(int x,int y,Colour c,std::string s) {out.texts.push_back({x,y,false,0,c,std::move(s)});}
    void time(int x,int y,float seconds,Colour c,std::string s) {out.texts.push_back({x,y,true,seconds,c,std::move(s)});}
    void frame();
    void timer();
    void dial();
    void engines();
};
void Writer::frame() {
    const Colour green{89,140,54,254},blue{0,110,143,254};
    sprite(0,18,34,1,1,green);sprite(1,254,34,1,1,green);
    sprite(2,243,180,6,1,blue);sprite(3,229,180,1,1,blue);
    sprite(4,109,35,1,1,green);
    sprite(7,275,164,1,0,green);sprite(9,275,160,1,1,green);sprite(10,267,180,1,1,blue);
    sprite(11,66,35,21.5f,1,green);sprite(12,211,35,21.5f,1,green);
    sprite(13,0,23,80,1,blue);
}
void Writer::timer() {
    if(!in.paused)state.hitFlash=std::max(0.f,float(double(state.hitFlash)-in.dt));
    frame();
    char value[64];
    std::snprintf(value,sizeof(value),"~f2~c~s%.0f",double(std::max(0.f,in.speed)));
    text(254,190,{0,195,254,254},value);
    const Colour white{255,255,255,190};
    const double left=1-double(in.currentLap)*.25;
    if(in.completed>0&&left>0&&left<1) {
        const double glow=shimmer();
        const Colour c{byte(whole(glow)),byte(whole(glow*.5)),64,byte(std::min(255,whole(left*255)*8))};
        time(160,23,in.lastLap,c,"~f3~c~s");
        text(160,40,c,labels.lapTime);
        if(in.lastLap<=in.bestLap&&(whole(left*16)&1))text(160,48,{200,255,0,c[3]},labels.newRecord);
        RaceHudText message;
        if(originalFinalLapMessage(in,labels,state.random,message))out.texts.push_back(std::move(message));
    } else {
        time(160,23,in.totalTime,white,"~f3~c~s");
        text(160,40,white,labels.time);
    }
    std::snprintf(value,sizeof(value),"~f3~c~s%d/%d",std::min(in.completed+1,in.laps),in.laps);
    text(42,23,white,value);text(42,40,white,labels.lap);
    if(in.position>0) {
        std::snprintf(value,sizeof(value),"~f3~c~s%d/%d",in.position,in.racers);text(278,23,white,value);
    }
    text(278,40,white,labels.position);
}
void Writer::dial() {
    if(!in.paused) {
        const double next=double(state.dialLight)+((in.flags0&boostReady)?4.:-4.)*in.dt;
        state.dialLight=float(std::max(0.,std::min(1.,next)));
    }
    const double light=state.dialLight,low=light*.699999988079071;
    const float glow=float((in.paused?(light-low*-3)*.25:random()*(low-light)+light)*255);
    const auto alpha=byte(whole(glow));
    Colour lamp{0,255,0,alpha},gauge{255,255,255,100};
    if(in.flags0&boosting) {
        lamp={255,0,0,alpha};gauge={0,255,0,230};state.dial=1;
    } else if(in.boostStage==1) {
        gauge={255,128,0,200};state.dial=in.boostCharge;
    } else if(in.boostStage==2) {
        lamp={255,255,0,alpha};gauge={255,128,0,200};state.dial=1;
    } else if(in.boostStage==0) {
        state.dial=std::min(1.f,float(double(in.speed)/(double(in.maxSpeed)*.75)));
    } else state.dial=0;
    sprite(15,259,170,1,1,gauge);
    if(in.flags0&boosting) {
        state.heatDial=float(1-double(in.temperature)*.009999999776482582);
        sprite(16,259,170,1,1,{255,255,255,255});
    }
    sprite(17,225,164,1,1,{89,140,54,254});
    sprite(18,249,157,1,1,lamp);
    if(in.boostHint&&!(in.flags0&boosting)&&in.boostStage==2&&!in.paused) {
        if(in.blink)++state.hintFrames;
        if(state.hintFrames&1)text(244,162,{255,255,byte(whole(random()*255)),alpha},"~f4~c"+labels.boost);
    }
}
void Writer::engines() {
    auto &s=state;const double dt=in.dt;
    if(in.flags0&0x1000){s.slide=1;s.velocity=0;}
    else if(in.flags0&0x4000)s.velocity=-1;
    else {
        bool alert=(in.flags0&(0x2000|repairingFlag))||(in.flags1&0x4000)||s.hitFlash>0||in.temperature<50;
        for(unsigned i=0;i<6;++i)alert|=double(in.damage[i])>.6||(s.status[i]&0x1c);
        if(alert){s.velocity=4;s.hold=5;}
    }
    if(!in.paused) {
        const float pulse=float(double(s.pulse)-dt*1.5);
        s.pulse=pulse<=0?pulse+1:pulse;
        s.hitFlash=std::max(0.f,float(double(s.hitFlash)-dt));
        s.slide=float(double(s.velocity)*dt+s.slide);
        if(s.slide>1){s.slide=1;s.velocity=0;}
        if(s.slide>0) {
            const double hold=double(s.hold)-dt;s.hold=float(hold);if(hold<=0)s.velocity=-4;
        }
    }
    if(s.slide<=0){s.slide=s.velocity=0;return;}
    if(!in.paused&&in.blink)for(auto &v:s.status)v^=2;
    const double pulse=s.pulse;
    // Colours for the two centre pieces, then the six engine parts.
    std::array<Colour,2> core{{{0,255,255,0},{0,255,255,0}}};std::array<int,2> glow{};
    for(auto &v:glow)v=whole(in.paused?112:random()*64+64);
    std::array<std::array<int,4>,6> part{};
    if(in.flags0&0x2000) {
        for(unsigned i=0;i<6;++i) {
            if(s.status[i]&2)part[i]={100,100,whole(shimmer()),255};else part[i]={200,200,200,255};
        }
    } else if((in.flags0&0x5000)||(in.flags1&0x4000)) {
        for(auto &p:part) {
            const int g=whole(in.paused?150:random()*200),b=whole(in.paused?96:random()*128);
            p={255,g,std::min(g,b),255};
        }
    } else {
        std::array<bool,2> fixing{};bool blocked=false,wrecked=false,burning=false;
        for(unsigned i=0;i<6;++i) {
            if(s.status[i]&4)fixing[i/3]=true;
            blocked|=(s.status[i]&0x10)!=0;burning|=(s.status[i]&8)!=0;wrecked|=in.damage[i]>=1;
        }
        for(unsigned side=0;side<2;++side)if(fixing[side]) {
            core[side]={255,255,0,0};glow[side]=whole(shimmer());
        }
        const bool anyFixing=fixing[0]||fixing[1];
        for(unsigned i=0;i<6;++i) {
            const double damage=std::max(0.f,std::min(1.f,in.damage[i]));
            int r=whole(damage*510),g=whole((1-damage)*2*255),b=0,a=100;
            if(damage>.8&&random()>.5){r=128;g=b=0;}
            if(damage>=1){r=a=whole(pulse*127+128);g=b=whole(pulse*127);}
            auto &status=s.status[i];
            if(!(status&8)) {
                if(s.hitFlash>0&&(status&1)) {if(status&2){r=g=a=255;b=150;}}
                else status&=~1u;
            }
            const bool blinking=(status&2)!=0;
            if((status&4)&&blinking){r=g=128;b=255;a=200;}
            if(status&8) {
                if(anyFixing&&blinking){r=g=128;b=255;a=200;}
                else {
                    r=whole((255-r)*pulse+r);g=whole((128-g)*pulse+g);b=whole(-b*pulse+b);a=whole((200-a)*pulse+a);
                }
            }
            part[i]={limit(r),limit(g),limit(b),limit(a)};
        }
        const auto pulsing=byte(whole(pulse*255));
        if(burning)text(54,193,{255,128,0,pulsing},labels.fire);
        if(in.temperature<20) {
            if(!burning&&(in.flags0&boosting))text(54,193,{255,128,0,pulsing},labels.overheat);
            for(auto &c:core)c={255,128,0,0};glow[0]=glow[1]=pulsing;
        } else if(in.temperature<50) {
            const double heat=std::max(0.,std::min(1.,(double(in.temperature)-50)*double(-1.f/30)));
            const double cool=1-heat;
            const Colour c{byte(whole(heat*255)),byte(whole(cool*127+128)),byte(whole(cool*255)),pulsing};
            if(in.flags0&boosting)text(54,193,c,labels.temperature);
            glow[0]=glow[1]=whole(shimmer());for(auto &v:core)v=c;
        }
        int repairLine=178;
        if(wrecked) {
            const auto hot=byte(whole(pulse*127+128)),dim=byte(whole(pulse*127));
            text(54,178,{hot,dim,dim,hot},labels.warning);repairLine=166;
        }
        if(!(in.flags0&repairingFlag))s.repairTime=0;
        else if(anyFixing||blocked) {
            s.repairTime=0;text(54,repairLine,{128,128,255,byte(whole(shimmer()))},labels.repairing);
        } else {
            const double elapsed=double(s.repairTime)+dt;s.repairTime=float(elapsed);
            if(elapsed<.8f)text(54,repairLine,{64,128,64,byte(whole(shimmer()))},labels.repair);
        }
    }
    const double away=(1-double(s.slide))*15;
    for(int side=0;side<2;++side)for(int row=0;row<3;++row) {
        const float x=float(34+24*side+(row==1?1.5:1.)*(side?away:-away));
        const float y=float(177+14*row+(row==0?-float(away):row==2?float(away):0));
        const auto &c=part[side*3+row];
        sprite(27+side*3+row,whole(x),whole(y),.75f,.75f,
               {byte(c[0]),byte(c[1]),byte(c[2]),byte(whole(double(c[3])*s.slide))});
    }
    for(int side=0;side<2;++side) {
        auto c=core[side];c[3]=byte(whole(double(glow[side])*s.slide*s.slide));sprite(33+side,side?54:30,175,.75f,.75f,c);
    }
}
} // namespace
bool originalFinalLapMessage(const RaceHudInput &in,const RaceHudLabels &labels,OriginalRandom &random,RaceHudText &out) {
    const double left=1-double(in.currentLap)*.25,final=(left-.5)*2;
    if(in.completed<=0||in.completed+1!=in.laps||left>=1||final<=0)return false;
    Colour lamp{0,0,0,byte(std::min(255,whole(final*255)*4))};
    for(unsigned i=0;i<3;++i)lamp[i]=byte(whole(in.paused?191.25:double(random.next())*unit*255));
    out={160,70,false,0,lamp,labels.finalLap};return true;
}
RaceHudFrame advanceRaceHud(RaceHudState &state,const RaceHudInput &in,const RaceHudLabels &labels) {
    // While the blink is held, replay the same random sequence so colours stay still.
    if(in.blink)state.held=state.random;else state.random=state.held;
    Writer w{state,in,labels,{}};
    w.timer();w.dial();w.engines();
    return std::move(w.out);
}
// The offset keeps 120 Hz steps away from the rounding edge, so each colour lasts two of them.
int originalCountdownFrame(float time) {return int(std::floor(double(time)*60+.25));}
RaceCountdownSymbol originalCountdownSymbol(uint32_t clockFlags,float time,bool paused,OriginalRandom &random) {
    RaceCountdownSymbol out;if(clockFlags&15)return out;
    for(int n=3;n>0;--n)if(time>n-1&&time<n)out.number=n;
    if(!out.number)return out;
    const float left=float(double(time)-(out.number-1));
    for(unsigned i=0;i<3;++i)out.colour[i]=byte(whole(paused?191.25:double(random.next())*unit*255));
    out.colour[3]=byte(whole(double(left)*254));out.size=left+left;
    return out;
}
} // namespace rq
