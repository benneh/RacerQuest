// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "cinematic_playback.hpp"
#include "gl_scene.hpp"
namespace rq {
// One world-anchored flat screen, never per-eye centered or attached to gaze.
inline Mat4 cinematicScreenPose(const Mat4 &head){
    const float yaw=std::atan2(head.m[8],head.m[10]);
    return Mat4::translation(head.point({}))*Mat4::yaw(yaw)*Mat4::translation({0,0,-3});
}
class CinematicScreen {
    GLuint programId=0,texture=0,vao=0,vbo=0;
    GLint mvp=-1;
    unsigned width=0,height=0,textureWidth=0,textureHeight=0;
    void init(){
        if(programId)return;
        const char *vs="#version 300 es\nlayout(location=0) in vec2 p;uniform mat4 mvp;"
            "out vec2 uv;void main(){uv=vec2(p.x+.5,.5-p.y);gl_Position=mvp*vec4(p,0,1);}";
        const char *fs="#version 300 es\nprecision mediump float;in vec2 uv;uniform sampler2D image;"
            "out vec4 colour;void main(){colour=vec4(texture(image,uv).rgb,1);}";
        GLuint v=shader(GL_VERTEX_SHADER,vs),f=shader(GL_FRAGMENT_SHADER,fs);
        programId=glCreateProgram();glAttachShader(programId,v);glAttachShader(programId,f);
        glLinkProgram(programId);glDeleteShader(v);glDeleteShader(f);
        GLint ok=0;glGetProgramiv(programId,GL_LINK_STATUS,&ok);
        if(!ok)throw std::runtime_error("Cinematic screen shader failed");
        mvp=glGetUniformLocation(programId,"mvp");
        const float vertices[]={-.5f,-.5f,.5f,-.5f,.5f,.5f,-.5f,-.5f,.5f,.5f,-.5f,.5f};
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);
        glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,nullptr);
        glBindVertexArray(0);
        glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB565,640,272,0,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,nullptr);
        textureWidth=640;textureHeight=272;
    }
public:
    void prepare(){init();} // Compile/allocate during GL startup, before XR frames.
    void reset(){width=height=0;}
    void uploadPicture(const CinematicPicture &picture,unsigned w,unsigned h){
        if(!w || !h || w>2048 || h>2048 || picture.pixels.size()!=size_t(w)*h)
            throw std::runtime_error("Invalid cinematic screen picture");
        init();glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT,2);
        if(textureWidth!=w || textureHeight!=h){
            textureWidth=w;textureHeight=h;
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGB565,w,h,0,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,picture.pixels.data());
        }else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,picture.pixels.data());
        width=w;height=h;
        glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    }
    void draw(const Mat4 &pv,const Mat4 &anchor){
        const GLboolean blend=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE),depth=glIsEnabled(GL_DEPTH_TEST);
        init();glUseProgram(programId);glBindVertexArray(vao);
        glActiveTexture(GL_TEXTURE0);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_DEPTH_TEST);
        auto quad=[&](GLuint tex,Mat4 transform,float w,float h){
            Mat4 size;size.m[0]=w;size.m[5]=h;
            const Mat4 matrix=pv*transform*size;
            glUniformMatrix4fv(mvp,1,GL_FALSE,matrix.m);glBindTexture(GL_TEXTURE_2D,tex);
            glDrawArrays(GL_TRIANGLES,0,6);
        };
        const float screenHeight=width?3.2f*height/width:1.36f;
        if(width)quad(texture,anchor,3.2f,screenHeight);
        glBindVertexArray(0);
        if(blend)glEnable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);if(depth)glEnable(GL_DEPTH_TEST);
    }
    void destroy(){
        if(texture)glDeleteTextures(1,&texture);
        if(vbo)glDeleteBuffers(1,&vbo);
        if(vao)glDeleteVertexArrays(1,&vao);
        if(programId)glDeleteProgram(programId);
        texture=vbo=vao=programId=0;width=height=textureWidth=textureHeight=0;
    }
};
}
