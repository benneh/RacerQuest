// SPDX-License-Identifier: AGPL-3.0-or-later
#include "light_streak_gpu.hpp"
#include "sun_gpu.hpp"
#include "gl_scene.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
#include <set>
using namespace rq;
static void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
static void image(const std::string &path,const std::vector<uint8_t> &p,int w,int h){std::ofstream out(path,std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";for(int y=h-1;y>=0;--y)for(int x=0;x<w;++x)out.write((const char*)&p[(y*w+x)*4],3);}
int main(int argc,char **argv){try{
    require(argc==4,"light_streak_render_probe executable spriteBlock output");const auto rules=readLightStreakRules(argv[1]);const auto art=loadLightStreakArtwork(argv[2]);
    auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(eglInitialize(display,nullptr,nullptr),"EGL init failed");const EGLint attrs[]{EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};EGLConfig config;EGLint n;require(eglChooseConfig(display,attrs,&config,1,&n)&&n,"GLES config missing");const EGLint dim[]{EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE},version[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};const auto surface=eglCreatePbufferSurface(display,config,dim);const auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);require(eglMakeCurrent(display,surface,surface,context),"GLES context failed");
    constexpr int w=1280,h=960;GLuint fbo,colour;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);const auto depth=createSunDepthTexture(w,h);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Light framebuffer incomplete");
    const float vertical=.8f,horizontal=std::atan(float(w)/h*std::tan(vertical));LightStreakPoints points;
    for(unsigned i=0;i<40;++i){const float x=-.84f+(i%8)*.24f,y=-.8f+(i/8)*.4f;points[i]={true,{x*200*std::tan(horizontal),200,y*200*std::tan(vertical)}};}
    unsigned assertions=0;
    {
        LightStreakGpuRenderer renderer;renderer.init();renderer.stage(art);require(renderer.staged()&&!renderer.ready(),"Light artwork published early");renderer.publish();
        auto capture=[&](const Mat4 &camera,XrFovf fov,const LightStreakPoints &source,int mode,bool paused=false,bool verify=true){
            const auto p=projection(fov,2000);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,w,h);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearColor(.05f,.1f,.15f,1);glClearDepthf(mode==2?.5f:1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            std::array<LightEyeProjection,40> q;LightStreakState reference;reference.setup(source,true);
            for(unsigned i=0;i<40;++i){q[i]=projectLightStreak(source[i].position,camera,p,50);const bool blocked=mode==2||(mode==0&&i%3==0);reference.sampledDepth[i]=blocked?.5f:1;
                if(blocked&&q[i].visible){const int x=int((q[i].x+1)*w*.5f),y=int((q[i].y+1)*h*.5f);glEnable(GL_SCISSOR_TEST);glScissor(x-2,y-2,4,4);glClearDepthf(.5f);glClear(GL_DEPTH_BUFFER_BIT);}}
            glDisable(GL_SCISSOR_TEST);glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);GLint oldShader,oldVao,oldActive;glGetIntegerv(GL_CURRENT_PROGRAM,&oldShader);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&oldVao);glGetIntegerv(GL_ACTIVE_TEXTURE,&oldActive);
            const auto submitted=renderer.draw(depth,w,h,camera,p,50,rules,source,paused);require(submitted==40,"Not all40synthetic lights submitted");
            GLint value;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&value);require(GLuint(value)==depth,"Light draw lost depth attachment");glGetIntegerv(GL_CURRENT_PROGRAM,&value);require(value==oldShader,"Light draw changed program");glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&value);require(value==oldVao,"Light draw changed VAO");glGetIntegerv(GL_ACTIVE_TEXTURE,&value);require(value==oldActive,"Light draw changed active texture");require(glIsEnabled(GL_DEPTH_TEST)&&glIsEnabled(GL_CULL_FACE)&&!glIsEnabled(GL_BLEND),"Light draw leaked render state");GLboolean writes;glGetBooleanv(GL_DEPTH_WRITEMASK,&writes);require(writes,"Light draw lost depth writes");require(glGetError()==GL_NO_ERROR,"Light draw GLES error");
            std::vector<uint8_t> pixels(w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            if(verify){
                for(unsigned i=0;i<40;++i){const auto x=int((q[i].x+1)*w*.5f),y=int((q[i].y+1)*h*.5f);require(x>=0&&x<w&&y>=0&&y<h,"Synthetic point outside framebuffer");const size_t at=(y*w+x)*4;const bool lit=!std::equal(pixels.begin(),pixels.begin()+3,pixels.begin()+at);const bool expected=mode!=2 && !(mode==0&&i%3==0);
                    require(lit==expected,"Visible light missing or occluded light leaked");++assertions;}
            }return pixels;
        };
        for(unsigned eye=0;eye<2;++eye){const XrFovf fov{-horizontal+.015f*eye,horizontal+.015f*eye,vertical,-vertical};const auto camera=Mat4::translation({eye?.032f:-.032f,0,0});
            const auto clear=capture(camera,fov,points,1),masked=capture(camera,fov,points,0),hidden=capture(camera,fov,points,2),paused=capture(camera,fov,points,1,true);
            require(clear!=hidden&&clear!=masked&&clear!=paused,"Light depth/selection/pause did not change pixels");for(size_t i=4;i<hidden.size();i+=4)require(std::equal(hidden.begin(),hidden.begin()+4,hidden.begin()+i),"Fully occluded lights drew pixels");
            renderer.stage(art);renderer.discard();require(capture(camera,fov,points,1)==clear,"Cancelled light upload damaged artwork");
            auto moved=camera;moved.m[12]+=1;require(capture(moved,fov,points,1)!=clear,"Local lights ignored head translation");
            auto mirrored=points;for(auto &point:mirrored)point.position.x=-point.position.x;require(capture(camera,fov,mirrored,0)!=masked,"Mirrored light positions did not move");
            image(std::string(argv[3])+"/light-clear-"+std::to_string(eye)+".ppm",clear,w,h);image(std::string(argv[3])+"/light-masked-"+std::to_string(eye)+".ppm",masked,w,h);
        }
        const XrFovf fov{-horizontal,horizontal,vertical,-vertical};auto distant=points;for(auto &point:distant)point.position=point.position*std::max(2.f,rules.range/100.f);
        capture({},fov,distant,1);capture({},fov,distant,2);
        const auto before=capture({},fov,points,1);auto empty=art;for(auto &texture:empty.textures)std::fill(texture.rgba.begin(),texture.rgba.end(),0);renderer.stage(empty);require(capture({},fov,points,1)==before,"Staged lights replaced active artwork");renderer.publish();const auto after=capture({},fov,points,1,false,false);for(size_t i=4;i<after.size();i+=4)require(std::equal(after.begin(),after.begin()+4,after.begin()+i),"Transparent light publication retained old artwork");renderer.clear();
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&colour);glDeleteTextures(1,&depth);require(glGetError()==GL_NO_ERROR,"Light cleanup GL error");eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(display,context);eglDestroySurface(display,surface);eglTerminate(display);
    std::cout<<"PASS shared light GPU artwork,all40visible lights including beyond legacy range,per-eye depth,asymmetric stereo,head translation,mirror,pause,staging cancellation/publication and restored render state;point_checks="<<assertions<<'\n';
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
