// SPDX-License-Identifier: AGPL-3.0-or-later
#include "light_streak.hpp"
#include "original_audio_tables.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
LightStreakRules readLightStreakRules(const std::string &exe){
    AudioTables t(exe);return {t.f32(0x4b9578),t.f32(0x4ac5ec),t.f32(0x4ac5f0),t.f32(0x4ac5f4),t.f32(0x4ac5b0),t.f32(0x4ac5f8),t.f32(0x4ac5fc),
        // An immediate in original code, which Steam encrypts; value from SW_RACER_RE (AGPL-3.0).
        10000.f};
}
LightStreakRules lightStreakCourseRules(LightStreakRules r,unsigned planet,unsigned course){
    if(planet>=8||course>=4)throw std::invalid_argument("Invalid light-streak course");
    if(planet==3&&course==1)r.range=r.farRange;return r;
}
bool originalLightStreakSprites(unsigned planet,unsigned course,unsigned players){
    if(planet>=8||course>=4)throw std::invalid_argument("Invalid light-streak course");
    return players<2&&(planet!=1||course==3);
}

void LightStreakState::setup(LightStreakPoints p,bool sprites){
    points=p;sampledDepth.fill(-1000);sampleX.fill(-1000);sampleY.fill(-1000);draws={};
    for(unsigned slot=0;slot<10;++slot){draws[slot*2].sprite=sprites?141+int(slot):-1;draws[slot*2+1].sprite=sprites?151+int(slot):-1;}
}
unsigned LightStreakState::update(const LightStreakRules &rules,Vec3 camera,int width,int height,bool paused,
    const std::function<LightStreakProjection(unsigned,Vec3)> &project){
    if(width<=0||height<=0)throw std::invalid_argument("Invalid light-streak viewport");
    for(auto &draw:draws)draw.visible=false;
    unsigned selected=0;
    for(unsigned index=0;index<points.size();++index){sampleX[index]=sampleY[index]=-1000;const auto &point=points[index];
        const double dx=double(point.position.x)-camera.x,dy=double(point.position.y)-camera.y,dz=double(point.position.z)-camera.z;
        if(!point.valid||std::sqrt(dx*dx+dy*dy+dz*dz)>=rules.range)continue;
        const auto q=project(index,point.position);
        float scale=rules.initialSize;if(q.distance>rules.nearDistance)scale=float(double(rules.sizeNumerator)/q.distance);scale=std::min(scale,rules.maxSize);
        if(!(q.x>0&&q.x<width&&q.y>0&&q.y<height))continue;
        sampleX[index]=int(q.x);sampleY[index]=int(q.y);
        if(sampledDepth[index]==-1000||!(q.depth<0||q.depth<sampledDepth[index])||selected>=10)continue;
        const float rotation=float((double(rules.pivot)-q.x)*rules.rotationScale);
        for(unsigned layer=0;layer<2;++layer){auto &draw=draws[selected*2+layer];if(draw.sprite<0)continue;
            draw.visible=true;draw.x=int(q.x);draw.y=int(q.y);draw.rotation=rotation;
            draw.scaleX=draw.scaleY=layer?scale:1;draw.colour={255,255,255,uint8_t(paused?128:255)};
        }++selected;
    }return selected;
}
}
