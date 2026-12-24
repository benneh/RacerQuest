// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_depth.hpp"
#include "sun_flare.hpp"
#include "sun_visibility_glsl.hpp"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace rq;
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
static void checkGl(const char *stage){const auto error=glGetError();if(error!=GL_NO_ERROR){std::cerr<<stage<<" GL error="<<error<<'\n';throw std::runtime_error("Sun depth GLES error");}}
struct Target {
    GLuint fbo=0,colour=0,depth=0;int width,height,samples,actualSamples=0;bool textureDepth=false;
    Target(int w,int h,int count,bool texture=false):width(w),height(h),samples(count),textureDepth(texture) {
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glGenRenderbuffers(1,&colour);glBindRenderbuffer(GL_RENDERBUFFER,colour);
        if(samples)glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_RGBA8,w,h);else glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,w,h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,colour);
        if(textureDepth){
            require(samples==0,"Sampled depth requires single-sample target");glGenTextures(1,&depth);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glBindTexture(GL_TEXTURE_2D,depth);
            glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,w,h,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_NONE);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
        }else{
            glGenRenderbuffers(1,&depth);glBindRenderbuffer(GL_RENDERBUFFER,depth);
            if(samples)glRenderbufferStorageMultisample(GL_RENDERBUFFER,samples,GL_DEPTH_COMPONENT24,w,h);else glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        }require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Depth probe target incomplete");glGetIntegerv(GL_SAMPLES,&actualSamples);
    }
    ~Target(){glDeleteFramebuffers(1,&fbo);glDeleteRenderbuffers(1,&colour);if(textureDepth)glDeleteTextures(1,&depth);else glDeleteRenderbuffers(1,&depth);}
    void pattern(int x,int y,uint64_t mask) {
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);glDisable(GL_RASTERIZER_DISCARD);glDisable(GL_SCISSOR_TEST);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
        glClearColor(.125f,.25f,.5f,1);glClearDepthf(1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glEnable(GL_SCISSOR_TEST);glClearDepthf(.5f);
        for(unsigned i=0;i<64;++i)if((mask>>i)&1) {
            const int px=int(std::floor((x-4+int(i%8)+.5)*width/640.)),py=height-1-int(std::floor((y-4+int(i/8)+.5)*height/480.));
            if(px>=0&&px<width&&py>=0&&py<height){glScissor(px,py,1,1);glClear(GL_DEPTH_BUFFER_BIT);}
        }glClearDepthf(1);
    }
};
static std::vector<int> state() {
    std::vector<int> out;const GLenum values[]{GL_READ_FRAMEBUFFER_BINDING,GL_DRAW_FRAMEBUFFER_BINDING,GL_CURRENT_PROGRAM,GL_VERTEX_ARRAY_BINDING,GL_PIXEL_PACK_BUFFER_BINDING,GL_PIXEL_UNPACK_BUFFER_BINDING,GL_ACTIVE_TEXTURE,GL_TEXTURE_BINDING_2D,GL_PACK_ALIGNMENT,GL_PACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS};
    for(auto v:values){GLint n;glGetIntegerv(v,&n);out.push_back(n);}GLint a[4];glGetIntegerv(GL_VIEWPORT,a);out.insert(out.end(),a,a+4);glGetIntegerv(GL_SCISSOR_BOX,a);out.insert(out.end(),a,a+4);
    GLboolean b[4];glGetBooleanv(GL_COLOR_WRITEMASK,b);for(auto v:b)out.push_back(v);glGetBooleanv(GL_DEPTH_WRITEMASK,b);out.push_back(b[0]);
    for(auto cap:{GL_DEPTH_TEST,GL_BLEND,GL_CULL_FACE,GL_SCISSOR_TEST,GL_RASTERIZER_DISCARD})out.push_back(glIsEnabled(cap));
    GLint active;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,a);out.push_back(a[0]);glGetIntegerv(GL_SAMPLER_BINDING,a);out.push_back(a[0]);glActiveTexture(active);return out;
}
static SunDepthResult wait(SunDepthSampler &sampler,uint64_t epoch) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);glFlush();
    for(;;){auto r=sampler.poll(epoch);if(r&&sampler.pending()==0)return *r;require(std::chrono::steady_clock::now()<deadline,"Depth result did not complete");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
}
static GLuint compile(GLenum type,const std::string &source) {
    auto shader=glCreateShader(type);const char *text=source.c_str();glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){char message[2048];glGetShaderInfoLog(shader,sizeof(message),nullptr,message);std::cerr<<message<<'\n';throw std::runtime_error("Direct sun shader compile failed");}return shader;
}
static void directTextureChecks() {
    const auto vertex=compile(GL_VERTEX_SHADER,std::string("#version 300 es\nprecision highp float;precision highp int;uniform highp sampler2D depth;uniform ivec2 extent;uniform ivec2 centre;flat out int blocked;\n")+sunVisibilityGlsl+"\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);blocked=originalSunBlocked(depth,extent,centre);}");
    const auto fragment=compile(GL_FRAGMENT_SHADER,"#version 300 es\nprecision highp float;precision highp int;flat in int blocked;out vec4 colour;void main(){colour=vec4(float(blocked)/255.,0.,0.,1.);}");
    const auto program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);require(linked,"Direct sun link failed");glDeleteShader(vertex);glDeleteShader(fragment);
    GLuint vao;glGenVertexArrays(1,&vao);glBindVertexArray(vao);unsigned total=0;
    for(auto size:std::array<std::array<int,2>,4>{{{640,480},{960,720},{1280,800},{1536,1536}}}) {
        Target target(size[0],size[1],0,true);std::mt19937_64 random(0x42be60);std::vector<double> drawMs;
        const std::array<std::array<int,2>,8> points{{{320,240},{12,12},{8,8},{-1000,240},{0,0},{632,472},{640,480},{475,93}}};
        for(unsigned test=0;test<64;++test) {
            const auto p=points[test%8];const uint64_t mask=test<8?0:test<16?~uint64_t(0):random();target.pattern(p[0],p[1],mask);
            // Detach depth before sampling it while drawing into the same eye's
            // colour attachment. No framebuffer-texture feedback is permitted.
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Detached eye target incomplete");
            glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_RASTERIZER_DISCARD);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glUseProgram(program);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,target.depth);glBindSampler(0,0);
            glUniform1i(glGetUniformLocation(program,"depth"),0);glUniform2i(glGetUniformLocation(program,"extent"),target.width,target.height);glUniform2i(glGetUniformLocation(program,"centre"),p[0],p[1]);
            glBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,4);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
            std::array<uint8_t,64> blocked{};for(unsigned i=0;i<64;++i)blocked[i]=(mask>>i)&1;const auto expected=originalSunOcclusion(640,480,p[0],p[1],blocked);
            for(unsigned pass=0;pass<2;++pass){
                glViewport(pass,0,1,1);const auto start=std::chrono::steady_clock::now();glDrawArrays(GL_TRIANGLES,0,3);drawMs.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                std::array<uint8_t,4> pixel{};glReadPixels(pass,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel.data());require(pixel[0]==expected,"GPU-only sun visibility count differs");
            }
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,target.depth,0);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Reattached eye target incomplete");checkGl("direct depth texture");++total;
        }
        std::sort(drawMs.begin(),drawMs.end());std::cout<<"DIRECT_DEPTH width="<<target.width<<" height="<<target.height<<" cases=64 repeated_passes=128 draw_enqueue_p95_ms="<<drawMs[size_t(.95*(drawMs.size()-1))]<<" draw_enqueue_max_ms="<<drawMs.back()<<'\n'<<std::flush;
    }
    glBindVertexArray(0);glUseProgram(0);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);std::cout<<"PASS GPU-only sun count cases="<<total<<";test readback only,live candidate keeps count on GPU\n";
}
int main() {
    try {
        auto display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(eglInitialize(display,nullptr,nullptr),"EGL initialization failed");
        const EGLint attrs[]{EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
        EGLConfig config;EGLint count=0;require(eglChooseConfig(display,attrs,&config,1,&count)&&count,"No GLES configuration");
        const EGLint dims[]{EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE},version[]{EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        auto surface=eglCreatePbufferSurface(display,config,dims);auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);require(eglMakeCurrent(display,surface,surface,context),"GLES context failed");
        std::cout<<"GPU "<<glGetString(GL_RENDERER)<<'\n';GLint maxSamples=0;glGetIntegerv(GL_MAX_SAMPLES,&maxSamples);
        directTextureChecks();
        unsigned total=0,epochChecks=0,interleaved=0;std::vector<double> enqueueMs,pollMs;
        {
            std::array<SunDepthSampler,4> samplers;
            GLuint dummyPack,dummyUnpack,dummyTexture,dummySampler;glGenBuffers(1,&dummyPack);glGenBuffers(1,&dummyUnpack);glGenTextures(1,&dummyTexture);glGenSamplers(1,&dummySampler);
            glBindBuffer(GL_PIXEL_PACK_BUFFER,dummyPack);glBufferData(GL_PIXEL_PACK_BUFFER,4096,nullptr,GL_STREAM_READ);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,dummyUnpack);glBufferData(GL_PIXEL_UNPACK_BUFFER,4096,nullptr,GL_STREAM_DRAW);
            for(int samples:{0,2,4}) {
                if(samples>maxSamples)continue;
                for(auto size:std::array<std::array<int,2>,3>{{{640,480},{960,720},{1280,800}}}) {
                    Target target(size[0],size[1],samples);for(auto &s:samplers)s.prepare(target.width,target.height);checkGl("prepare");
                    const std::array<std::array<int,2>,8> points{{{320,240},{12,12},{8,8},{-1000,240},{0,0},{632,472},{640,480},{475,93}}};std::mt19937_64 rng(0x42be60);
                    unsigned cases=0;const auto timingStart=enqueueMs.size();
                    for(unsigned test=0;test<64;++test) {
                        auto &sampler=samplers[test%4];const auto point=points[test%points.size()];const int x=point[0],y=point[1];uint64_t mask=test<8?0:test<16?~uint64_t(0):rng();
                        target.pattern(x,y,mask);
                        glViewport(3,5,17,19);glScissor(9,11,13,15);glEnable(GL_BLEND);glEnable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glEnable(GL_RASTERIZER_DISCARD);glColorMask(GL_FALSE,GL_TRUE,GL_FALSE,GL_TRUE);glDepthMask(GL_FALSE);
                        glBindBuffer(GL_PIXEL_PACK_BUFFER,dummyPack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,dummyUnpack);glPixelStorei(GL_PACK_ALIGNMENT,8);glPixelStorei(GL_PACK_ROW_LENGTH,23);glPixelStorei(GL_PACK_SKIP_ROWS,3);glPixelStorei(GL_PACK_SKIP_PIXELS,5);
                        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,dummyTexture);glBindSampler(0,dummySampler);glActiveTexture(GL_TEXTURE3);
                        const auto before=state();checkGl("request setup");const auto start=std::chrono::steady_clock::now();require(sampler.enqueue(target.fbo,target.width,target.height,x,y,1),"Idle sampler rejected request");checkGl("enqueue");
                        enqueueMs.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());require(state()==before,"Sun depth acquisition leaked GLES state");
                        const auto r=wait(sampler,1);require(state()==before,"Sun depth polling leaked GLES state");
                        std::array<uint8_t,64> blocked{};for(unsigned i=0;i<64;++i)blocked[i]=(mask>>i)&1;
                        const auto expected=originalSunOcclusion(640,480,x,y,blocked);
                        if(r.blocked!=expected){std::cerr<<"samples="<<samples<<" size="<<target.width<<','<<target.height<<" xy="<<x<<','<<y<<" expected="<<expected<<" actual="<<r.blocked<<'\n';throw std::runtime_error("Depth count differs");}
                        require(r.epoch==1&&r.x==x&&r.y==y,"Depth request metadata changed");require(glGetError()==GL_NO_ERROR,"Sun depth GLES error");++cases;++total;
                    }
                    std::vector<double> timings(enqueueMs.begin()+timingStart,enqueueMs.end());std::sort(timings.begin(),timings.end());
                    std::cout<<"DEPTH_CASES samples="<<samples<<" actual_samples="<<target.actualSamples<<" width="<<target.width<<" height="<<target.height<<" passed="<<cases<<" enqueue_p95_ms="<<timings[size_t(.95*(timings.size()-1))]<<" enqueue_max_ms="<<timings.back()<<'\n'<<std::flush;
                    // Results from a previous course/reset cannot become current.
                    auto &sampler=samplers[0];target.pattern(320,240,~uint64_t(0));require(sampler.enqueue(target.fbo,target.width,target.height,320,240,10),"Epoch request rejected");
                    require(!sampler.poll(11),"Previous epoch published after reset");glFlush();
                    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
                    while(sampler.pending()){require(!sampler.poll(11),"Old epoch republished while retiring");require(std::chrono::steady_clock::now()<deadline,"Old depth query did not retire");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
                    target.pattern(320,240,0);require(sampler.enqueue(target.fbo,target.width,target.height,320,240,11),"Current epoch request rejected");require(wait(sampler,11).blocked==0,"Current epoch failed to replace reset state");++epochChecks;
                    for(unsigned i=0;i<4;++i){target.pattern(320,240,i%2?~uint64_t(0):0);require(samplers[i].enqueue(target.fbo,target.width,target.height,320,240,20),"Interleaved eye/sun request rejected");}
                    glFlush();for(unsigned i=0;i<4;++i)require(wait(samplers[i],20).blocked==(i%2?64u:0u),"Eye/sun depth results crossed");++interleaved;
                }
            }
            for(auto &s:samplers)s.clear();glBindBuffer(GL_PIXEL_PACK_BUFFER,0);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glDeleteBuffers(1,&dummyPack);glDeleteBuffers(1,&dummyUnpack);glDeleteTextures(1,&dummyTexture);glDeleteSamplers(1,&dummySampler);
        }
        std::sort(enqueueMs.begin(),enqueueMs.end());std::cout<<"PASS sun depth cases="<<total<<" epoch_checks="<<epochChecks<<" interleaved_checks="<<interleaved<<" enqueue_p95_ms="<<enqueueMs[size_t(.95*(enqueueMs.size()-1))]<<" enqueue_max_ms="<<enqueueMs.back()<<";nonblocking production poll,no live VR or full-scene frame-budget proof\n";
        require(glGetError()==GL_NO_ERROR,"Final sun depth GL error");eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(display,context);eglDestroySurface(display,surface);eglTerminate(display);
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
