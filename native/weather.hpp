// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include <array>
namespace rq {
struct WeatherConfig {
    bool enabled=false;
    int cap=0;
    float velocityX=0,velocityY=0,stretch=1;
    std::array<uint8_t,4> colour{};
    unsigned allocated=0;
};
struct WeatherRules {
    WeatherConfig defaults;
    float randomScale=0,spawnThreshold=0,rightSpan=0,rightOffset=0;
    float forwardSpan=0,forwardOffset=0,upSpan=0;
    float sizeNumerator=0,sizeMinimum=0,sizeScale=0,fastVelocity=0,mediumVelocity=0;
    float fastSize=0,mediumSize=0,slowSize=0,pauseScale=0;
};
WeatherRules readWeatherRules(const std::string &executable);
// Fresh HUD setup; a second local player bypasses overlay setup altogether.
WeatherConfig originalCourseWeather(const WeatherRules &,unsigned planet,unsigned course,unsigned players=1);
struct WeatherProjection {
    float x=0,y=0,depth=0,distance=0;
    bool blocked=false;
};
struct WeatherParticle {
    int sprite=-1;
    uint8_t state=0;
    Vec3 position{};
    std::array<float,2> screen{};
    bool visible=false,streak=false;
    int x=0,y=0,endX=0,endY=0;
    float size=0;
    std::array<uint8_t,4> colour{};
};
struct WeatherView {
    Vec3 position{},right{1,0,0},forward{0,1,0},up{0,0,1};
    int width=640,height=480;
};
struct WeatherPool {
    WeatherConfig config;
    std::array<WeatherParticle,80> particles;
    void setup(WeatherConfig);
    void hide();
    void enable(){config.enabled=true;}
    void disable(){config.enabled=false;hide();}
    void setCap(int cap){config.cap=std::min(cap,80);hide();}
    // Original camera behavior bit0x800 suppresses weather independently of sky.
    void region(uint32_t behaviorFlags){if(behaviorFlags&0x800)disable();else enable();}
    // Screen projection/depth is a caller boundary: VR can use a shared head
    // simulation and actual per-eye drawing without running simulation twice.
    void advance(const WeatherRules &,double dt,const WeatherView &,OriginalRandom &,bool paused,
                 const std::function<WeatherProjection(unsigned,Vec3)> &project);
};
}
