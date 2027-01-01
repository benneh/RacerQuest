// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "light_streak.hpp"
#include "racer_data.hpp"
#include "overlay_visibility.hpp"
#include <GLES3/gl3.h>
namespace rq {
struct LightStreakArtwork {std::array<Texture,2> textures;}; //128,127
LightStreakArtwork loadLightStreakArtwork(const std::string &spriteBlock);
struct LightEyeProjection {float x=0,y=0,depth=0,distance=0;bool visible=false;};
LightEyeProjection projectLightStreak(Vec3,const Mat4 &camera,const Mat4 &projection,float sceneScale);
class LightStreakGpuRenderer {
    GLuint program=0,vao=0,art=0,staging=0,empty=0;
    GLint counting=-1,slotList=-1,image=-1,depthImage=-1,extent=-1,lights=-1,angles=-1,count=-1,pass=-1,axis=-1,alpha=-1,brightness=-1;
  public:
    LightStreakGpuRenderer()=default;
    ~LightStreakGpuRenderer(){clear();}
    LightStreakGpuRenderer(const LightStreakGpuRenderer &)=delete;
    LightStreakGpuRenderer &operator=(const LightStreakGpuRenderer &)=delete;
    void init();
    void stage(const LightStreakArtwork &);
    bool staged()const{return staging!=0;}
    bool ready()const{return art!=0;}
    void publish();void discard();void clear();
    // Returns submitted candidates,not visible lights/fragments. The GPU keeps
    // the first ten depth-visible candidates in authored order independently
    // for each eye. The depth attachment is restored before this call returns.
    unsigned draw(GLuint depth,int width,int height,const Mat4 &camera,const Mat4 &projection,float sceneScale,
                  const LightStreakRules &,const LightStreakPoints &,bool paused,float sceneBrightness=1,
                  OverlayVisibility *counted=nullptr); // As in SunGpuRenderer::draw.
};
}
