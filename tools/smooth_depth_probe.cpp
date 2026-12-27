// SPDX-License-Identifier: AGPL-3.0-or-later
// Does eye depth survive the return from four samples per pixel to one?
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static GLuint compile(GLenum type,const char *text) {
    const auto s=glCreateShader(type);glShaderSource(s,1,&text,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[1024];glGetShaderInfoLog(s,sizeof(log),nullptr,log);throw std::runtime_error(log);}return s;
}
static GLuint linked(const char *vs,const char *fs) {
    const auto p=glCreateProgram();glAttachShader(p,compile(GL_VERTEX_SHADER,vs));glAttachShader(p,compile(GL_FRAGMENT_SHADER,fs));glLinkProgram(p);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);require(ok,"Link failed");return p;
}
static GLuint texture(GLenum internal,GLenum format,GLenum type,int size) {
    GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexImage2D(GL_TEXTURE_2D,0,internal,size,size,0,format,type,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);return t;
}
int main() {
    try {
        const auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(eglInitialize(display,nullptr,nullptr),"EGL failed");
        const EGLint attrs[]{EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_NONE};EGLConfig config;EGLint n=0;
        require(eglChooseConfig(display,attrs,&config,1,&n)&&n,"No config");
        const EGLint dims[]{EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE},version[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        const auto surface=eglCreatePbufferSurface(display,config,dims);const auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        require(eglMakeCurrent(display,surface,surface,context),"Context failed");
        const char *extensions=reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
        std::cout<<"GPU "<<glGetString(GL_RENDERER)<<" | "<<glGetString(GL_VERSION)<<'\n';
        for(const char *name:{"GL_EXT_multisampled_render_to_texture","GL_EXT_multisampled_render_to_texture2","GL_EXT_shader_framebuffer_fetch","GL_ARM_shader_framebuffer_fetch_depth_stencil","GL_EXT_shader_pixel_local_storage","GL_OES_texture_storage_multisample_2d_array","GL_EXT_draw_buffers_indexed"})
            std::cout<<"EXT "<<name<<' '<<(std::strstr(extensions,name)!=nullptr)<<'\n';
        const auto attach=reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
        const auto world=linked("#version 300 es\nuniform vec4 box;uniform float z;void main(){vec2 c[4]=vec2[4](box.xy,box.zy,box.xw,box.zw);gl_Position=vec4(c[gl_VertexID],z,1.);}",
            "#version 300 es\nprecision highp float;uniform vec4 tint;out vec4 p;void main(){p=tint;}");
        const auto show=linked("#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}",
            "#version 300 es\nprecision highp float;uniform highp sampler2D depth;out vec4 p;void main(){p=vec4(texelFetch(depth,ivec2(gl_FragCoord.xy),0).r,0.,0.,1.);}");
        GLuint vao;glGenVertexArrays(1,&vao);glBindVertexArray(vao);
        const auto extStorage=reinterpret_cast<PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
        using MultisampleStorage=void (*)(GLenum,GLsizei,GLenum,GLsizei,GLsizei,GLboolean);
        const auto textureStorage=reinterpret_cast<MultisampleStorage>(eglGetProcAddress("glTexStorage2DMultisample"));
        constexpr int size=1536;constexpr GLenum multisampleTexture=0x9100;
        const char *names[]{"single","implicit colour+depth textures","implicit, depth blitted before return","implicit colour+EXT depth buffer","implicit colour+core depth buffer","explicit buffers","implicit colour+multisample depth texture"};
        for(int kind=0;kind<7;++kind)for(int load=0;load<4;++load) {
            while(glGetError()!=GL_NO_ERROR){}
            const auto colour=texture(GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,size),depth=texture(GL_DEPTH_COMPONENT24,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,size),copy=texture(GL_DEPTH_COMPONENT24,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,size),out=texture(GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,size);
            GLuint fbo,plain,copied,buffers[2],real=0;glGenFramebuffers(1,&fbo);glGenFramebuffers(1,&plain);glGenFramebuffers(1,&copied);glGenRenderbuffers(2,buffers);
            glBindFramebuffer(GL_FRAMEBUFFER,copied);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,copy,0);
            glBindFramebuffer(GL_FRAMEBUFFER,plain);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
            glBindFramebuffer(GL_FRAMEBUFFER,fbo);
            if(kind==0){glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);}
            else if(kind==5){glBindRenderbuffer(GL_RENDERBUFFER,buffers[0]);glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_RGBA8,size,size);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,buffers[0]);}
            else attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0,4);
            if(kind==1||kind==2)attach(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0,4);
            if(kind>=3&&kind<=5){glBindRenderbuffer(GL_RENDERBUFFER,buffers[1]);if(kind==3)extStorage(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,size,size);else glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,size,size);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,buffers[1]);}
            if(kind==6){glGenTextures(1,&real);glBindTexture(multisampleTexture,real);textureStorage(multisampleTexture,4,GL_DEPTH_COMPONENT24,size,size,GL_TRUE);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,multisampleTexture,real,0);}
            const bool complete=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
            if(!complete){std::cout<<"KIND "<<kind<<" ("<<names[kind]<<") incomplete gl="<<glGetError()<<'\n';if(load==0)load=3;continue;}
            unsigned char wall[4]{},sky[4]{},hidden[4]{};double milliseconds=0;constexpr int repeats=6;
            const auto uniform=[&](const char *name){return glGetUniformLocation(world,name);};
            for(int repeat=0;repeat<repeats;++repeat) {
                glFinish();const auto begin=std::chrono::steady_clock::now();
                glBindFramebuffer(GL_FRAMEBUFFER,fbo);
                if(kind==1||kind==2){attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0,4);attach(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0,4);}
                glViewport(0,0,size,size);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LESS);glDisable(GL_BLEND);
                glClearColor(0,0,1,1);glClearDepthf(1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                // A wall over the left half at window depth 0.5, with sky beside it.
                glUseProgram(world);glUniform4f(uniform("box"),-1,-1,0,1);glUniform1f(uniform("z"),0);glUniform4f(uniform("tint"),0,1,0,1);glDrawArrays(GL_TRIANGLE_STRIP,0,4);
                // Small triangles below the measured rows make a long pass that the driver may split.
                glUniform4f(uniform("box"),-1,-1,-.99f,-.99f);const int draws[]{0,600,2000,0};
                for(int i=0;i<draws[load];++i){glUniform1f(uniform("z"),-.001f*float(i%100));glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,500);}
                if(load==3)glFlush();
                // Same pass: a farther quad must stay behind the wall.
                glUniform4f(uniform("box"),-1,.5f,1,1);glUniform1f(uniform("z"),.5f);glUniform4f(uniform("tint"),1,0,0,1);glDrawArrays(GL_TRIANGLE_STRIP,0,4);
                GLuint readable=depth;
                if(kind>=2){glBindFramebuffer(GL_DRAW_FRAMEBUFFER,copied);glBlitFramebuffer(0,0,size,size,0,0,size,size,GL_DEPTH_BUFFER_BIT,GL_NEAREST);readable=copy;}
                if(kind==5){glBindFramebuffer(GL_DRAW_FRAMEBUFFER,plain);glBlitFramebuffer(0,0,size,size,0,0,size,size,GL_COLOR_BUFFER_BIT,GL_NEAREST);}
                if(kind==1||kind==2){glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);}
                glBindFramebuffer(GL_FRAMEBUFFER,plain);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,out,0);
                glDisable(GL_DEPTH_TEST);glUseProgram(show);glBindTexture(GL_TEXTURE_2D,readable);glDrawArrays(GL_TRIANGLES,0,3);glFinish();
                milliseconds+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
                glReadPixels(size/4,size/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,wall);glReadPixels(size*3/4,size/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sky);
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);glReadPixels(size/4,size*7/8,1,1,GL_RGBA,GL_UNSIGNED_BYTE,hidden);
            }
            const bool right=wall[0]>120&&wall[0]<135&&sky[0]>250,inside=hidden[1]>127&&hidden[0]<128;
            std::cout<<"KIND "<<kind<<" ("<<names[kind]<<") load="<<load<<" readable_depth="<<(right?"right":"WRONG")<<" wall="<<wall[0]/255.f<<" sky="<<sky[0]/255.f<<" same_pass_test="<<(inside?"right":"WRONG")<<" ms="<<milliseconds/repeats<<" gl="<<glGetError()<<'\n';
            const GLuint frames[]{fbo,plain,copied},images[]{colour,depth,copy,out,real};glDeleteFramebuffers(3,frames);glDeleteRenderbuffers(2,buffers);glDeleteTextures(5,images);
        }
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
