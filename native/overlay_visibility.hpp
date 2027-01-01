// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "overlay_gpu_state.hpp"
#include <GLES3/gl31.h>
#include <algorithm>
#include <array>
#include <cmath>
namespace rq {
// Counts how much of each sun and light the finished scene leaves uncovered.
// Reading the eye's depth would end its antialiased pass and make the GPU store
// and reload the whole picture. Here small depth-tested marks count their own
// visible pixels inside that pass, and the next frame's effects use the counts.
class OverlayVisibility {
  public:
    static constexpr unsigned sunSlots=8,lightSlots=40,slots=sunSlots+lightSlots;
    OverlayVisibility()=default;
    ~OverlayVisibility(){clear();}
    OverlayVisibility(const OverlayVisibility &)=delete;
    OverlayVisibility &operator=(const OverlayVisibility &)=delete;
    bool ready() const {return program!=0;}
    void init() {
        GLint major=0,minor=0,blocks=0;glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        if(program||major*10+minor<31)return;
        glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS,&blocks);if(blocks<1)return;
        const char *vs=R"(#version 310 es
precision highp float;uniform vec4 rects[48];uniform float depths[48];flat out highp int slot;
void main(){vec2 corners[6]=vec2[6](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1));
 slot=gl_InstanceID;vec4 r=rects[slot];
 gl_Position=r.z>r.x?vec4(mix(r.xy,r.zw,corners[gl_VertexID]),depths[slot],1.):vec4(2.,2.,2.,1.);})";
        const char *fs=R"(#version 310 es
precision highp float;precision highp int;layout(early_fragment_tests) in;
flat in highp int slot;layout(std430,binding=0) buffer Seen {uint seen[48];};
void main(){atomicAdd(seen[slot],1u);})";
        const auto compile=[](GLenum type,const char *text){const auto s=glCreateShader(type);glShaderSource(s,1,&text,nullptr);glCompileShader(s);return s;};
        const auto vertex=compile(GL_VERTEX_SHADER,vs),fragment=compile(GL_FRAGMENT_SHADER,fs);
        program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);glDeleteShader(vertex);glDeleteShader(fragment);
        GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);if(!ok){clear();return;}
        rectLocation=glGetUniformLocation(program,"rects");depthLocation=glGetUniformLocation(program,"depths");
        glGenVertexArrays(1,&vao);glGenBuffers(4,&buffers[0][0]);
        for(auto &eye:buffers)for(auto buffer:eye)reset(buffer);
    }
    void clear() {
        if(program)glDeleteProgram(program);if(vao)glDeleteVertexArrays(1,&vao);if(buffers[0][0])glDeleteBuffers(4,&buffers[0][0]);
        program=vao=0;buffers={};
    }
    // Call between frames, outside any pass.
    void nextFrame() {if(program){glMemoryBarrier(GL_UNIFORM_BARRIER_BIT|GL_BUFFER_UPDATE_BARRIER_BIT);current^=1;}}
    // Start an eye, before its marks are added.
    void begin(unsigned whichEye) {eye=whichEye;rects={};depths={};areas[eye][current]={};}
    // Counts from the previous frame, as uvec4[12], and the pixels each mark covered.
    GLuint earlier() const {return buffers[eye][current^1];}
    float earlierArea(unsigned slot) const {return areas[eye][current^1][slot];}
    // Eight by eight original 640x480 pixels, whose outer border always counts as covered.
    void markSun(unsigned slot,int x,int y,int width,int height) {
        const auto px=[&](int v){return int(std::floor(double(v)*width/640));};
        const auto py=[&](int v){return int(std::floor(double(v)*height/480));};
        const float area=float((px(x+4)-px(x-4))*(py(y+4)-py(y-4)));
        const auto cx=[](int v){return std::clamp(v,8,632);};const auto cy=[](int v){return std::clamp(v,8,472);};
        mark(slot,px(cx(x-4)),height-py(cy(y+4)),px(cx(x+4)),height-py(cy(y-4)),.9999998f,width,height,area); // Just inside the empty sky's depth.
    }
    void markLight(unsigned light,float x,float y,float depth,int width,int height) {
        const int px=std::clamp(int(std::floor((x+1)*.5f*width)),0,width-1),py=std::clamp(int(std::floor((y+1)*.5f*height)),0,height-1);
        mark(sunSlots+light,px,py,px+1,py+1,depth*2-1,width,height,1);
    }
    // Draw the marks into the current pass, against its own depth.
    void submit() {
        if(!program)return;
        const bool any=std::any_of(areas[eye][current].begin(),areas[eye][current].end(),[](float a){return a>0;});
        if(!any)return;
        detail::OverlayGpuState saved;GLint compare=GL_LESS;glGetIntegerv(GL_DEPTH_FUNC,&compare);
        const auto buffer=buffers[eye][current];reset(buffer);
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        glUseProgram(program);glBindVertexArray(vao);glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,buffer);
        glUniform4fv(rectLocation,slots,rects[0].data());glUniform1fv(depthLocation,slots,depths.data());
        glDrawArraysInstanced(GL_TRIANGLES,0,6,slots);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,0,0);glDepthFunc(GLenum(compare));
    }
  private:
    void mark(unsigned slot,int x0,int y0,int x1,int y1,float depth,int width,int height,float area) {
        if(slot>=slots)return;
        rects[slot]={x0*2.f/width-1,y0*2.f/height-1,x1*2.f/width-1,y1*2.f/height-1};depths[slot]=depth;areas[eye][current][slot]=area;
    }
    static void reset(GLuint buffer) {
        const std::array<GLuint,slots> none{};glBindBuffer(GL_SHADER_STORAGE_BUFFER,buffer);
        glBufferData(GL_SHADER_STORAGE_BUFFER,sizeof(none),none.data(),GL_DYNAMIC_DRAW);glBindBuffer(GL_SHADER_STORAGE_BUFFER,0);
    }
    GLuint program=0,vao=0;GLint rectLocation=-1,depthLocation=-1;
    std::array<std::array<GLuint,2>,2> buffers{};
    std::array<std::array<std::array<float,slots>,2>,2> areas{};
    std::array<std::array<float,4>,slots> rects{};std::array<float,slots> depths{};
    unsigned eye=0,current=0;
};
}