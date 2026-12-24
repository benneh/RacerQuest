// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../native/live_capture.hpp"
#include <cmath>
int main(int argc, char **argv) {
    int seconds = argc>1 ? std::clamp(atoi(argv[1]),1,600) : 5;
    auto d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d,nullptr,nullptr);
    EGLint attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT|EGL_WINDOW_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_RECORDABLE_ANDROID,1,EGL_NONE};
    EGLConfig cfg;
    EGLint n=0;
    eglChooseConfig(d,attrs,&cfg,1,&n);
    if(!n)return 1;
    EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    auto c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);
    auto p=eglCreatePbufferSurface(d,cfg,nullptr);
    if(!eglMakeCurrent(d,p,p,c))return 2;
    rq::LiveCapture cap;
    if(!cap.start(d,cfg,"/data/local/tmp",48000,argc>2))return 3;
    auto begin=std::chrono::steady_clock::now();
    for(int i=0;i<120*seconds;++i){
        std::this_thread::sleep_until(begin+std::chrono::nanoseconds(i*1000000000LL/120));
        auto ns = i*1000000000LL/120;
        if(cap.due(ns)){
        if(!cap.bindCamera())return 5;
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);glScissor((i*3)%1800,560,100,500);
        glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        cap.frame(ns,cap.videoWidth(),cap.videoHeight());
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        }
        float samples[800];
        for(int j=0;j<800;++j)samples[j]=.1f*sin((i*400+j/2)*.06);
        rq::captureAudio.push(samples,800,48000);
        if(glGetError()!=GL_NO_ERROR)return 4;
    }
    cap.stop();
    printf("%s\n",cap.report.c_str());
    return cap.report!=std::to_string(seconds*60)+" frames, 0 missed";
}
