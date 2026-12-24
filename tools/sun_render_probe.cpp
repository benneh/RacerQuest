// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_gpu.hpp"
#include "gl_scene.hpp"
#include "pod_view.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace rq;
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static void image(const std::string &path,const std::vector<uint8_t> &p,int w,int h){std::ofstream f(path,std::ios::binary);f<<"P6\n"<<w<<' '<<h<<"\n255\n";for(int y=h-1;y>=0;--y)for(int x=0;x<w;++x)f.write(reinterpret_cast<const char *>(&p[(y*w+x)*4]),3);}
int main(int argc,char **argv) {
    try {
        require(argc==4,"sun_render_probe executable spriteBlock outputDirectory");
        const auto rules=readSunFlareRules(argv[1]);const auto artwork=loadSunFlareArtwork(argv[2]);const auto suns=originalCourseSuns(rules,0,0);require(suns.size()==2,"Missing Tatooine suns");
        auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(eglInitialize(display,nullptr,nullptr),"EGL init failed");const EGLint attrs[]{EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};EGLConfig config;EGLint n;require(eglChooseConfig(display,attrs,&config,1,&n)&&n,"GLES config unavailable");
        const EGLint dim[]{EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE},ver[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};auto surface=eglCreatePbufferSurface(display,config,dim);auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,ver);require(eglMakeCurrent(display,surface,surface,context),"GLES context failed");
        constexpr int w=1280,h=960;GLuint fbo,colour;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glGenTextures(1,&colour);glBindTexture(GL_TEXTURE_2D,colour);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,colour,0);
        const auto depth=createSunDepthTexture(w,h);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Sun framebuffer incomplete");
        {
            SunGpuRenderer renderer;renderer.init();renderer.stage(artwork);require(renderer.staged()&&!renderer.ready(),"Staging published early");renderer.publish();require(renderer.ready()&&!renderer.staged(),"Artwork publish failed");
            const Vec3 forward=normalize(suns[0].position+suns[1].position);const auto camera=podBodyPose({},forward,{0,0,1});
            auto capture=[&](const Mat4 &view,XrFovf fov,bool blocked,bool flares,bool mirror=false) {
                glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,w,h);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearDepthf(blocked?.5f:1.f);glClearColor(.1f,.2f,.3f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);
                GLint beforeProgram=0,beforeVao=0,beforeActive=0;glGetIntegerv(GL_CURRENT_PROGRAM,&beforeProgram);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&beforeVao);glGetIntegerv(GL_ACTIVE_TEXTURE,&beforeActive);
                const auto drawn=renderer.draw(depth,w,h,view,projection(fov),rules,suns,mirror,false,flares);require(drawn==2,"Both suns not projected into view");
                GLint object=0,value=0;glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&object);require(GLuint(object)==depth,"Sun drawing detached the eye depth permanently");glGetIntegerv(GL_CURRENT_PROGRAM,&value);require(value==beforeProgram,"Sun draw changed shader");glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&value);require(value==beforeVao,"Sun draw changed VAO");glGetIntegerv(GL_ACTIVE_TEXTURE,&value);require(value==beforeActive,"Sun draw changed active texture");require(glIsEnabled(GL_DEPTH_TEST)&&glIsEnabled(GL_CULL_FACE)&&!glIsEnabled(GL_BLEND),"Sun draw leaked depth/cull/blend state");
                require(glGetError()==GL_NO_ERROR,"Sun draw GL error");std::vector<uint8_t> pixels(w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());return pixels;
            };
            const float horizontal=std::atan(float(w)/h*std::tan(.8f));const XrFovf symmetric{-horizontal,horizontal,.8f,-.8f};unsigned visiblePixels=0;
            for(unsigned eye=0;eye<2;++eye){const XrFovf fov{-horizontal+.03f*eye,horizontal+.03f*eye,.8f,-.8f};auto view=camera*Mat4::translation({eye?.032f:-.032f,0,0});
                const auto clear=capture(view,fov,false,true),hidden=capture(view,fov,true,true),disc=capture(view,fov,false,false);
                unsigned changed=0;for(size_t i=0;i<clear.size();i+=4)changed+=clear[i]!=hidden[i]||clear[i+1]!=hidden[i+1]||clear[i+2]!=hidden[i+2];require(changed>3000,"Sun/flare artwork is empty");visiblePixels+=changed;require(clear!=disc,"Flare option made no visual difference");
                for(size_t i=4;i<hidden.size();i+=4)require(std::equal(hidden.begin(),hidden.begin()+4,hidden.begin()+i),"Occluded sun changed background pixels");
                auto moved=view;moved.m[12]+=100;moved.m[13]+=50;moved.m[14]-=70;require(capture(moved,fov,false,true)==clear,"Sun moved with head translation");
                renderer.stage(artwork);renderer.discard();require(capture(view,fov,false,true)==clear,"Cancelled upload damaged active artwork");
                image(std::string(argv[3])+"/sun-clear-"+std::to_string(eye)+".ppm",clear,w,h);image(std::string(argv[3])+"/sun-hidden-"+std::to_string(eye)+".ppm",hidden,w,h);image(std::string(argv[3])+"/sun-disc-"+std::to_string(eye)+".ppm",disc,w,h);
            }
            const auto reflected=podBodyPose({},Vec3{-forward.x,forward.y,forward.z},{0,0,1});
            for(const auto &s:suns){const auto normal=projectCourseSun(s.position,camera,projection(symmetric),false),mirror=projectCourseSun(s.position,reflected,projection(symmetric),true);require(normal.visible&&mirror.visible&&std::abs(normal.x+mirror.x-640)<.001f&&std::abs(normal.y-mirror.y)<.001f,"Mirrored sun projection differs");}
            const auto dimSun=originalCourseSuns(rules,4,0);const auto dimCamera=podBodyPose({},normalize(dimSun[0].position),{0,0,1});
            glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,w,h);glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearDepthf(1);glClearColor(.1f,.2f,.3f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            std::array<uint8_t,4> background{},glare{};glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,background.data());renderer.draw(depth,w,h,dimCamera,projection(symmetric),rules,dimSun,false,false,true);glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,glare.data());
            const auto cpu=originalSunFlareFrame(rules,dimSun[0],640,480,320,240,0,false,0,true);const int alpha=int(cpu.flashAlpha*rules.flashScale);
            for(unsigned c=0;c<3;++c){const int tint=c==2?200:255,expected=(tint*alpha+background[c]*(255-alpha))/255;require(std::abs(int(glare[c])-expected)<=2,"Original fullscreen glare differs");}
            require(glare!=background,"Baroonda sun glare missing");require(glGetError()==GL_NO_ERROR,"Sun glare GL error");
            std::cout<<"PASS live GPU sun/flare artwork,stereo asymmetric projection,full-depth occlusion,flare toggle,translation invariance,staging cancellation,mirror,original glare and restored draw state;visible_pixels="<<visiblePixels<<'\n';renderer.clear();
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&colour);glDeleteTextures(1,&depth);require(glGetError()==GL_NO_ERROR,"Final sun render GL error");eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(display,context);eglDestroySurface(display,surface);eglTerminate(display);
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
