// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_depth.hpp"
#include "sun_flare.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
namespace rq {
namespace {
GLuint compile(GLenum type,const char *source) {
    const auto shader=glCreateShader(type);glShaderSource(shader,1,&source,nullptr);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){char message[1024];glGetShaderInfoLog(shader,sizeof(message),nullptr,message);glDeleteShader(shader);throw std::runtime_error(std::string("Sun depth shader: ")+message);}return shader;
}
struct SavedState {
    GLint read,draw,viewport[4],scissor[4],shader,vertexArray,pack,unpack,active,texture,sampler;
    GLint alignment,rowLength,skipRows,skipPixels;
    GLboolean colour[4],depthMask;
    std::array<GLboolean,5> enabled;
    static constexpr GLenum caps[]{GL_DEPTH_TEST,GL_BLEND,GL_CULL_FACE,GL_SCISSOR_TEST,GL_RASTERIZER_DISCARD};
    SavedState(){
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(GL_SCISSOR_BOX,scissor);glGetIntegerv(GL_CURRENT_PROGRAM,&shader);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vertexArray);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
        glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(GL_PACK_ROW_LENGTH,&rowLength);glGetIntegerv(GL_PACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&skipPixels);
        glGetBooleanv(GL_COLOR_WRITEMASK,colour);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask);
        for(unsigned i=0;i<enabled.size();++i)enabled[i]=glIsEnabled(caps[i]);
    }
    ~SavedState(){
        glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);glScissor(scissor[0],scissor[1],scissor[2],scissor[3]);
        glUseProgram(shader);glBindVertexArray(vertexArray);glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);glActiveTexture(active);
        glBindSampler(0,sampler);
        glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,rowLength);glPixelStorei(GL_PACK_SKIP_ROWS,skipRows);glPixelStorei(GL_PACK_SKIP_PIXELS,skipPixels);
        glColorMask(colour[0],colour[1],colour[2],colour[3]);glDepthMask(depthMask);
        for(unsigned i=0;i<enabled.size();++i)if(enabled[i])glEnable(caps[i]);else glDisable(caps[i]);
    }
};
}
void SunDepthSampler::epoch(uint64_t value){if(activeEpoch!=value){activeEpoch=value;latest.reset();}}
void SunDepthSampler::clear() {
    for(auto &s:slots){if(s.fence)glDeleteSync(s.fence);if(s.buffer)glDeleteBuffers(1,&s.buffer);s={};}
    if(depth)glDeleteTextures(1,&depth);if(mask)glDeleteTextures(1,&mask);
    if(depthFbo)glDeleteFramebuffers(1,&depthFbo);if(maskFbo)glDeleteFramebuffers(1,&maskFbo);
    if(program)glDeleteProgram(program);if(vao)glDeleteVertexArrays(1,&vao);
    depth=mask=depthFbo=maskFbo=program=vao=0;allocatedWidth=allocatedHeight=0;latest.reset();
}
void SunDepthSampler::init(int width,int height) {
    if(!program) {
        const char *vs=R"(#version 300 es
        void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);})";
        const char *fs=R"(#version 300 es
        precision highp float;precision highp int;
        uniform highp sampler2D sourceDepth;uniform int xs[8];uniform int ys[8];uniform ivec2 origin;uniform ivec2 centre;
        out vec4 pixel;
        void main(){ivec2 p=ivec2(gl_FragCoord.xy);bool outside=p.x<12-centre.x||p.x>=632-centre.x||p.y<12-centre.y||p.y>=472-centre.y;
        float b=outside?0.:float(texelFetch(sourceDepth,ivec2(xs[p.x],ys[p.y])-origin,0).r<1.);pixel=vec4(b,0.,0.,1.);})";
        const auto vertex=compile(GL_VERTEX_SHADER,vs),fragment=compile(GL_FRAGMENT_SHADER,fs);program=glCreateProgram();
        glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);glDeleteShader(vertex);glDeleteShader(fragment);
        GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);if(!ok)throw std::runtime_error("Sun depth program link failed");
        glGenVertexArrays(1,&vao);glGenTextures(1,&depth);glGenFramebuffers(1,&depthFbo);
        glGenTextures(1,&mask);glBindTexture(GL_TEXTURE_2D,mask);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glGenFramebuffers(1,&maskFbo);glBindFramebuffer(GL_FRAMEBUFFER,maskFbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,mask,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("Sun mask framebuffer incomplete");
        for(auto &s:slots){glGenBuffers(1,&s.buffer);glBindBuffer(GL_PIXEL_PACK_BUFFER,s.buffer);glBufferData(GL_PIXEL_PACK_BUFFER,256,nullptr,GL_STREAM_READ);}
    }
    const int w=int(std::ceil(width*8./640))+2,h=int(std::ceil(height*8./480))+2;
    if(w>allocatedWidth||h>allocatedHeight) {
        allocatedWidth=std::max(w,allocatedWidth);allocatedHeight=std::max(h,allocatedHeight);
        glBindTexture(GL_TEXTURE_2D,depth);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,allocatedWidth,allocatedHeight,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER,depthFbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);glDrawBuffers(0,nullptr);glReadBuffer(GL_NONE);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("Sun depth framebuffer incomplete");
    }
}
unsigned SunDepthSampler::pending() const {unsigned n=0;for(const auto &s:slots)n+=s.fence!=nullptr;return n;}
void SunDepthSampler::prepare(int width,int height) {
    if(width<1||height<1||width>16384||height>16384)throw std::invalid_argument("Invalid sun depth allocation");
    SavedState saved;init(width,height);
}
std::optional<SunDepthResult> SunDepthSampler::poll(uint64_t value) {
    epoch(value);GLint pack=0;glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
    struct RestorePack {GLint buffer;~RestorePack(){glBindBuffer(GL_PIXEL_PACK_BUFFER,buffer);}} restore{pack};
    for(auto &s:slots)if(s.fence) {
        const auto status=glClientWaitSync(s.fence,0,0);
        if(status==GL_TIMEOUT_EXPIRED)continue;
        if(status==GL_WAIT_FAILED)throw std::runtime_error("Sun depth fence failed");
        if(s.epoch==activeEpoch&&(!latest||s.serial>latest->serial)) {
            glBindBuffer(GL_PIXEL_PACK_BUFFER,s.buffer);const auto *bytes=static_cast<const uint8_t *>(glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,256,GL_MAP_READ_BIT));
            if(!bytes)throw std::runtime_error("Sun depth map failed");std::array<uint8_t,64> blocked{};for(unsigned i=0;i<64;++i)blocked[i]=bytes[i*4]>127;
            if(!glUnmapBuffer(GL_PIXEL_PACK_BUFFER))throw std::runtime_error("Sun depth buffer invalidated");
            latest=SunDepthResult{s.epoch,s.serial,s.x,s.y,originalSunOcclusion(640,480,s.x,s.y,blocked)};
        }
        glDeleteSync(s.fence);s.fence=nullptr;
    }
    return latest;
}
bool SunDepthSampler::enqueue(GLuint source,int width,int height,int x,int y,uint64_t value) {
    if(width<1||height<1||width>16384||height>16384||x<-32768||x>32767||y<-32768||y>32767)throw std::invalid_argument("Invalid sun depth request");
    poll(value);std::array<uint8_t,64> empty{};
    const unsigned border=originalSunOcclusion(640,480,x,y,empty);
    if(x<-500||border==64){latest=SunDepthResult{value,++serial,x,y,border};return true;}
    auto slot=std::find_if(slots.begin(),slots.end(),[](const auto &s){return !s.fence;});if(slot==slots.end())return false;
    SavedState saved;init(width,height);std::array<GLint,8> xs{},ys{};
    for(unsigned i=0;i<8;++i){xs[i]=int(std::floor((x-4+int(i)+.5)*width/640.));ys[i]=height-1-int(std::floor((y-4+int(i)+.5)*height/480.));}
    int left=width,right=0,bottom=height,top=0;
    for(int row=0;row<8;++row)for(int col=0;col<8;++col)if(!(col<12-x||col>=632-x||row<12-y||row>=472-y)){
        left=std::min(left,xs[col]);right=std::max(right,xs[col]+1);bottom=std::min(bottom,ys[row]);top=std::max(top,ys[row]+1);
    }
    glDisable(GL_SCISSOR_TEST);glBindFramebuffer(GL_READ_FRAMEBUFFER,source);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,depthFbo);
    glBlitFramebuffer(left,bottom,right,top,0,0,right-left,top-bottom,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER,maskFbo);glViewport(0,0,8,8);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_RASTERIZER_DISCARD);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glUseProgram(program);glBindVertexArray(vao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,depth);glBindSampler(0,0);
    glUniform1i(glGetUniformLocation(program,"sourceDepth"),0);glUniform1iv(glGetUniformLocation(program,"xs"),8,xs.data());glUniform1iv(glGetUniformLocation(program,"ys"),8,ys.data());glUniform2i(glGetUniformLocation(program,"origin"),left,bottom);glUniform2i(glGetUniformLocation(program,"centre"),x,y);glDrawArrays(GL_TRIANGLES,0,3);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,slot->buffer);glPixelStorei(GL_PACK_ALIGNMENT,4);glPixelStorei(GL_PACK_ROW_LENGTH,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    glReadPixels(0,0,8,8,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);slot->fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);slot->epoch=value;slot->serial=++serial;slot->x=x;slot->y=y;
    if(!slot->fence)throw std::runtime_error("Sun depth fence allocation failed");return true;
}
}
