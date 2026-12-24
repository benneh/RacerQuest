// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cinematic_screen.hpp"
#include "cinematic_session.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
using namespace rq;
static void check(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char **argv){
    try{
        check(argc==3,"cinematic_screen_probe movie output.ppm");
        // Exercise the exact UI owner at zero gain without opening OpenXR.
        {
            CinematicSession session;
            check(session.start(argv[1],0),"Session start");
            check(!session.start(argv[1],0),"Overlapping movie accepted");
            const auto start=std::chrono::steady_clock::now();
            uint64_t frozen=0;unsigned checks=0;
            CinematicPicture picture;
            while(std::chrono::steady_clock::now()-start<std::chrono::seconds(2)){
                const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
                session.poll(elapsed<.8,true,0);
                check(session.current(),"Session failed while playing");
                session.current()->takePicture(picture);
                if(elapsed>1.2){
                    if(!checks)frozen=session.current()->clockMicroseconds();
                    else check(session.current()->clockMicroseconds()==frozen,"Focus loss did not hold clock");
                    ++checks;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            check(checks>30 && frozen>0 && session.isPaused(),"Focus pause not exercised");
            session.poll(true,true,0);
            check(!session.isPaused(),"Focus regain did not resume movie");
            for(unsigned i=0;i<50;++i){
                session.poll(true,true,0);session.current()->takePicture(picture);
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            check(session.current()->clockMicroseconds()>frozen,"Automatic resume failed");
            session.poll(true,false,0);check(session.isPaused(),"Invisible frame did not pause");
            session.stop();
            check(!session.current(),"Skip retained live UI movie");
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
            while(session.busy() && std::chrono::steady_clock::now()<deadline){
                session.poll(true,true,0);std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            check(!session.busy() && session.error().empty(),"Async cleanup failed");
            check(session.start(std::string(argv[1])+".missing",0),"Restart after cleanup failed");
            while(session.busy() && std::chrono::steady_clock::now()<deadline){
                session.poll(true,true,0);std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            check(!session.busy() && !session.error().empty(),"Failed movie did not return cleanly");
        }
        EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        check(eglInitialize(display,nullptr,nullptr),"EGL initialize");
        const EGLint attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
        EGLConfig config;EGLint count;
        check(eglChooseConfig(display,attrs,&config,1,&count)&&count,"EGL config");
        const int width=1920,height=720,cellW=640,cellH=360;
        const EGLint surfaceAttrs[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
        const EGLint contextAttrs[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        auto surface=eglCreatePbufferSurface(display,config,surfaceAttrs);
        auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,contextAttrs);
        check(eglMakeCurrent(display,surface,surface,context),"EGL current");
        CinematicScreen screen;
        CinematicPicture image;image.pixels.resize(640*272);
        for(unsigned y=0;y<272;++y)for(unsigned x=0;x<640;++x)
            image.pixels[y*640+x]=y<136?(x<320?0xf800:0x07e0):(x<320?0x001f:0xffff);
        screen.uploadPicture(image,640,272);
        check(glGetError()==GL_NO_ERROR,"RGB565 texture upload error");
        const XrFovf fov{-.8f,.8f,.5f,-.5f};
        Mat4 head=Mat4::translation({.2f,1.6f,.3f})*Mat4::yaw(.25f);
        const Mat4 anchor=cinematicScreenPose(head);
        check(length(anchor.point({})-head.point({}))>2.999f &&
              length(anchor.point({})-head.point({}))<3.001f,"Screen placement distance");
        glViewport(0,0,width,height);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glViewport(0,0,cellW,cellH);
        screen.draw(projection(fov)*inverseRigid(head),anchor);
        // Interior samples verify RGB565 colour and top/bottom/left/right UV order.
        const unsigned char expected[4][3]={{255,0,0},{0,255,0},{0,0,255},{255,255,255}};
        for(unsigned quadrant=0;quadrant<4;++quadrant){
            const float px=(quadrant%2? .8f:-.8f),py=quadrant<2?.34f:-.34f;
            const int x=int((1+px/(3*std::tan(.8f)))*cellW*.5f);
            const int y=int((1+py/(3*std::tan(.5f)))*cellH*.5f);
            unsigned char pixel[4]{};glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            for(unsigned c=0;c<3;++c)if(std::abs(int(pixel[c])-expected[quadrant][c])>2){
                std::cerr<<"quadrant="<<quadrant<<" x="<<x<<" y="<<y<<" rgb="
                         <<int(pixel[0])<<","<<int(pixel[1])<<","<<int(pixel[2])<<"\n";
                check(false,"Cinematic colour/orientation mismatch");
            }
        }
        // Movie playback is intentionally only the authored image.  The old
        // VR pause/skip text panel occupied this region below the screen.
        std::vector<unsigned char> below(size_t(cellW)*90*4);
        glReadPixels(0,0,cellW,90,GL_RGBA,GL_UNSIGNED_BYTE,below.data());
        unsigned visibleBelow=0;
        for(size_t i=0;i<below.size();i+=4)visibleBelow+=below[i]||below[i+1]||below[i+2];
        check(!visibleBelow,"Movie controls/text box rendered below the film");
        CinematicDecoder decoder(argv[1]);CinematicDecodedFrame decoded;
        unsigned pictureOrdinal=0;
        while(decoder.next(decoded)){
            if(!decoded.picture.empty()){
                image.pixels=std::move(decoded.picture);
                if(pictureOrdinal++==120)break;
            }
        }
        check(std::count_if(image.pixels.begin(),image.pixels.end(),[](uint16_t p){return p!=0;})>1000,
              "Selected movie preview is blank");
        screen.uploadPicture(image,decoder.info().width,decoder.info().height);
        glViewport(0,0,width,height);glClear(GL_COLOR_BUFFER_BIT);
        for(unsigned eye=0;eye<2;++eye)for(unsigned column=0;column<3;++column){
            // Same stationary anchor for both eyes and all gaze directions.
            const auto camera=head*Mat4::yaw((int(column)-1)*.30f)*
                Mat4::translation({eye?.032f:-.032f,0,0});
            glViewport(column*cellW,(1-eye)*cellH,cellW,cellH);
            screen.draw(projection(fov)*inverseRigid(camera),anchor);
        }
        check(glGetError()==GL_NO_ERROR,"Movie GL error");
        std::vector<unsigned char> pixels(size_t(width)*height*4);
        glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        check(std::count_if(pixels.begin(),pixels.end(),[](unsigned char p){return p>0 && p<255;})>1000,
              "Rendered movie preview is blank");
        std::ofstream out(argv[2],std::ios::binary);out<<"P6\n"<<width<<" "<<height<<"\n255\n";
        for(int y=height-1;y>=0;--y)for(int x=0;x<width;++x)
            out.write(reinterpret_cast<char*>(&pixels[(size_t(y)*width+x)*4]),3);
        screen.destroy();eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        eglDestroyContext(display,context);eglDestroySurface(display,surface);eglTerminate(display);
        std::cout<<"PASS real session focus/visibility pause, automatic resume, skip, async cleanup/failure/restart; "
                    "RGB565 orientation/colour, no movie text panel and six stationary-screen stereo/gaze views\n";
        return 0;
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
