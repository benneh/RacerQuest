// SPDX-License-Identifier: AGPL-3.0-or-later
#include "weather.hpp"
#include "original_audio_tables.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
float component(Vec3 v,unsigned axis){return axis==0?v.x:axis==1?v.y:v.z;}
float &coordinate(Vec3 &v,unsigned axis){return axis==0?v.x:axis==1?v.y:v.z;}
}
WeatherRules readWeatherRules(const std::string &executable) {
    AudioTables t(executable);WeatherRules r;
    r.defaults.enabled=t.u32(0x4b9520)!=0;const auto c=t.u32(0x4b9524);
    for(unsigned i=0;i<4;++i)r.defaults.colour[i]=uint8_t(c>>(i*8));
    r.defaults.velocityX=t.f32(0x4b9528);r.defaults.velocityY=t.f32(0x4b952c);
    r.defaults.stretch=t.f32(0x4b9530);r.defaults.cap=int32_t(t.u32(0x4b9534));
    r.randomScale=t.f32(0x4ac600);r.spawnThreshold=t.f32(0x4ac58c);
    r.rightSpan=t.f32(0x4ac604);r.rightOffset=t.f32(0x4ac5d0);
    r.forwardSpan=t.f32(0x4ac608);r.forwardOffset=t.f32(0x4ac60c);r.upSpan=t.f32(0x4ac610);
    r.sizeNumerator=t.f32(0x4ac5f4);r.sizeMinimum=t.f32(0x4ac614);r.sizeScale=t.f32(0x4ac618);
    r.fastVelocity=t.f32(0x4ac5f4);r.mediumVelocity=t.f32(0x4ac620);
    r.fastSize=t.f32(0x4ac61c);r.mediumSize=t.f32(0x4ac5ec);r.slowSize=t.f32(0x4ac618);
    r.pauseScale=t.f32(0x4ac568);return r;
}
WeatherConfig originalCourseWeather(const WeatherRules &r,unsigned planet,unsigned course,unsigned players) {
    if(planet>=8||course>=4)throw std::invalid_argument("Invalid weather course");
    auto c=r.defaults;if(players>1)return c;
    c.enabled=(planet==1||planet==4)&&course!=3;
    if(!c.enabled)return c;
    c.stretch=1;c.cap=0;c.allocated=planet==1?80:60;
    if(planet==1){c.colour={230,230,255,200};if(course==1){c.velocityX=25;c.velocityY=45;c.cap=20;}else if(course==2){c.velocityX=20;c.velocityY=60;c.cap=40;}}
    else{c.colour={255,255,255,40};c.stretch=7;if(course==0){c.velocityX=10;c.velocityY=300;c.cap=20;}else{c.velocityX=50;c.velocityY=1000;c.cap=60;}}
    return c;
}
void WeatherPool::setup(WeatherConfig c) {
    if(c.allocated>80||c.cap>80)throw std::invalid_argument("Invalid weather pool capacity");
    config=c;particles={};for(unsigned i=0;i<80;++i)particles[i].sprite=i<c.allocated?81+int(i):-1;
}
void WeatherPool::hide(){for(auto &p:particles){p.state=0;p.visible=false;}}
void WeatherPool::advance(const WeatherRules &r,double dt,const WeatherView &view,OriginalRandom &random,bool paused,
    const std::function<WeatherProjection(unsigned,Vec3)> &project) {
    if(!std::isfinite(dt)||dt<0||view.width<1||view.height<1||config.cap>80)throw std::invalid_argument("Invalid weather frame");
    if(!config.enabled)return;
    for(int i=0;i<config.cap;++i){auto &p=particles[i];if(p.sprite<0)continue;
        if(!p.state){p.visible=false;if(double(random.next())*r.randomScale>r.spawnThreshold){
            p.state=1;p.position=view.position;
            for(unsigned axis=0;axis<3;++axis){auto &value=coordinate(p.position,axis);value=float((double(random.next())*r.randomScale*r.rightSpan-r.rightOffset)*component(view.right,axis)+value);}
            const double along=double(random.next())*r.randomScale*r.forwardSpan-r.forwardOffset;
            for(unsigned axis=0;axis<3;++axis){auto &value=coordinate(p.position,axis);value=float(along*component(view.forward,axis)+value);}
            for(unsigned axis=0;axis<3;++axis){auto &value=coordinate(p.position,axis);value=float((double(random.next())*r.randomScale*r.upSpan-r.forwardOffset)*component(view.up,axis)+value);}
            p.screen={-1,-1};
        }}else{p.position.x=float(p.position.x-double(config.velocityX)*dt);p.position.z=float(p.position.z-double(config.velocityY)*dt);}
        if(!p.state)continue;if(p.state==2)p.state=0;
        const auto q=project(unsigned(i),p.position);
        if(q.x<=0||q.y<=0||q.x>=view.width||q.y>=view.height){if(q.x<-view.width||q.x>view.width*2||q.y>view.height*2)p.state=0;}
        else if(q.depth>0&&q.blocked)p.state=2;
        double size=r.sizeNumerator;if(q.distance>r.sizeMinimum)size/=q.distance;size=std::max(size,double(r.sizeMinimum))*r.sizeScale;
        if(config.velocityY>r.fastVelocity){if(size>r.fastSize)size=.04f;}
        else if(config.velocityY>r.mediumVelocity){if(size>r.mediumSize)size=.1f;}
        else if(size>r.slowSize)size=.15f;
        p.size=float(size);p.visible=true;p.x=int(q.x);p.y=int(q.y);
        if(p.screen[0]>=0){const int ex=int((1.-config.stretch)*q.x+double(config.stretch)*p.screen[0]);const int ey=int((1.-config.stretch)*q.y+double(config.stretch)*p.screen[1]);
            p.streak=int(std::abs(ex-double(q.x)))>=3||int(std::abs(ey-double(q.y)))>=3;
            if(p.streak){p.endX=ex;p.endY=ey;}
        }else p.visible=false;
        p.colour=config.colour;const int alpha=int8_t(config.colour[3]);p.colour[3]=uint8_t(paused?int(alpha*double(r.pauseScale)):alpha);p.screen={q.x,q.y};
    }
}
}
