// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "sun_flare.hpp"
#include "overlay_visibility.hpp"
#include <GLES3/gl3.h>
namespace rq {
struct SunProjection {float x=0,y=0;bool visible=false;};
SunProjection projectCourseSun(Vec3 direction,const Mat4 &camera,const Mat4 &projection,bool mirror);
GLuint createSunDepthTexture(int width,int height);
class SunGpuRenderer {
    GLuint program=0,vao=0,art=0,staging=0,empty=0;
  public:
    SunGpuRenderer()=default;
    ~SunGpuRenderer(){clear();}
    SunGpuRenderer(const SunGpuRenderer &)=delete;
    SunGpuRenderer &operator=(const SunGpuRenderer &)=delete;
    void init(); // Before creating the OpenXR session,not during track uploads.
    void stage(const SunFlareArtwork &);
    bool staged() const {return staging!=0;}
    bool ready() const {return art!=0;}
    void publish();
    void discard();
    void clear();
    // The bound draw framebuffer must have this single-sample depth texture.
    // Depth is detached only while sampling,and reattached before returning.
    unsigned draw(GLuint depth,int width,int height,const Mat4 &camera,const Mat4 &projection,
        const SunFlareRules &,const std::vector<CourseSun> &,bool mirror,bool paused,
        bool flaresEnabled,float brightness=1,OverlayVisibility *counted=nullptr);
    // With counted, the previous frame's counts replace the depth texture, this
    // frame's marks are added, and the current pass and its depth carry on.
};
}
