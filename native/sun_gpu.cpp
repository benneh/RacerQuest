// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sun_gpu.hpp"
#include "sun_visibility_glsl.hpp"
#include "overlay_gpu_state.hpp"
#include <cstring>
#include <stdexcept>
#include <string>
namespace rq {
namespace {
GLuint compile(GLenum type,const std::string &source) {
    GLuint shader=glCreateShader(type);const char *text=source.c_str();glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);
    GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);if(!ok){char log[2048];glGetShaderInfoLog(shader,sizeof(log),nullptr,log);glDeleteShader(shader);throw std::runtime_error(std::string("Sun shader: ")+log);}return shader;
}
using State=detail::OverlayGpuState;
}
GLuint createSunDepthTexture(int width,int height) {
    GLint active,old,unpack;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
    GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,GL_NONE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D,old);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);glActiveTexture(active);return texture;
}
SunProjection projectCourseSun(Vec3 direction,const Mat4 &camera,const Mat4 &p,bool mirror) {
    if(mirror)direction.x=-direction.x;const auto d=gameDirectionToVR(direction);const auto view=inverseRigid(camera);
    const Vec3 v{view.m[0]*d.x+view.m[4]*d.y+view.m[8]*d.z,view.m[1]*d.x+view.m[5]*d.y+view.m[9]*d.z,view.m[2]*d.x+view.m[6]*d.y+view.m[10]*d.z};
    const float w=p.m[3]*v.x+p.m[7]*v.y+p.m[11]*v.z;
    if(!std::isfinite(w)||w<=.000001f)return {};
    const float x=((p.m[0]*v.x+p.m[4]*v.y+p.m[8]*v.z)/w+1)*320;
    const float y=(1-(p.m[1]*v.x+p.m[5]*v.y+p.m[9]*v.z)/w)*240;
    return {x,y,std::isfinite(x)&&std::isfinite(y)&&x>=0&&x<640&&y>=0&&y<480};
}
void SunGpuRenderer::init() {
    if(program)return;State saved;
    const std::string vs=std::string(R"(#version 300 es
precision highp float;precision highp int;
uniform highp sampler2D eyeDepth;uniform ivec2 extent;uniform ivec2 centres[2];uniform vec2 positions[16];uniform vec2 sizes[16];uniform vec4 colours[16];uniform float rawAlpha[2];uniform float distances[2];
uniform int pass;uniform int sunCount;uniform bool flares;uniform float scroll;uniform float flashScale;uniform vec4 rule0;uniform vec4 rule1;uniform vec4 rule2;uniform vec2 axisScale;
uniform bool counted;uniform ivec2 slots;uniform vec2 areas;layout(std140) uniform Seen {uvec4 seen[12];};
out vec3 uv;flat out vec4 tint;
)")+sunVisibilityGlsl+R"(
int sunBlocked(int s){
 if(!counted)return originalSunBlocked(eyeDepth,extent,centres[s]);
 if(areas[s]<=0.)return 64;
 uint open=seen[slots[s]/4][slots[s]%4];return int(64.*(1.-min(float(open)/areas[s],1.))+.5);
}
void main(){
 vec2 corners[6]=vec2[6](vec2(-.5,-.5),vec2(.5,-.5),vec2(.5,.5),vec2(-.5,-.5),vec2(.5,.5),vec2(-.5,.5));vec2 corner=corners[gl_VertexID];
 if(pass==2){int flash=0;for(int s=0;s<2;++s){if(s>=sunCount||rawAlpha[s]<=0.||rawAlpha[s]>=128.||distances[s]>rule0.x)continue;
   if(sunBlocked(s)==0){int centre=int(255.-distances[s]*255.);flash=max(flash,int(float(centre)*rawAlpha[s]*rule1.w));}}
   int alpha=int(float(flash)*flashScale);gl_Position=alpha>0?vec4(corner*2.,0.,1.):vec4(2.,2.,2.,1.);uv=vec3(0.,0.,-1.);tint=vec4(1.,1.,200./255.,float(alpha)/255.);return;}
 int sun=pass==0?gl_InstanceID:gl_InstanceID/7;int element=pass==0?0:1+gl_InstanceID%7;int i=sun*8+element;
 int blocked=sunBlocked(sun);float cover=rule0.x-float(blocked)*rule0.y;
 float gain=rawAlpha[sun]*rule1.w*((rule1.x-distances[sun])*rule1.y*cover*(1.-scroll*rule1.z));
 float size=element==0?cover:rule0.z-(1.-gain)*rule0.w;
 vec2 centre=vec2(positions[i].x/rule2.z*2.-1.,1.-positions[i].y/rule2.w*2.);
 gl_Position=vec4(centre+corner*sizes[i]*size*2./rule2.w*axisScale,0.,1.);
 if(blocked>=50||(element>0&&(!flares||distances[sun]>rule1.x)))gl_Position=vec4(2.,2.,2.,1.);
 int layer=element==0?2:(element==1?0:1);float pixels=layer==0?64.:32.;
 uv=vec3((vec2(.5)+(corner+.5)*(pixels-1.))/64.,float(layer));tint=colours[i];if(element>0)tint.a=float(int(gain*rule2.y))/255.;
})";
    const char *fs=R"(#version 300 es
precision highp float;uniform highp sampler2DArray artwork;uniform float brightness;in vec3 uv;flat in vec4 tint;out vec4 pixel;
void main(){pixel=uv.z<0.?tint:texture(artwork,uv)*tint;pixel.rgb*=brightness;})";
    GLuint vertex=compile(GL_VERTEX_SHADER,vs),fragment=compile(GL_FRAGMENT_SHADER,fs);program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);glDeleteShader(vertex);glDeleteShader(fragment);
    GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);if(!ok)throw std::runtime_error("Sun program link failed");glUniformBlockBinding(program,glGetUniformBlockIndex(program,"Seen"),0);glGenBuffers(1,&empty);glBindBuffer(GL_UNIFORM_BUFFER,empty);glBufferData(GL_UNIFORM_BUFFER,192,nullptr,GL_STATIC_DRAW);glBindBuffer(GL_UNIFORM_BUFFER,0);glGenVertexArrays(1,&vao);
}
void SunGpuRenderer::stage(const SunFlareArtwork &source) {
    if(!program)throw std::runtime_error("Sun renderer not initialized");State saved;discard();
    std::vector<uint8_t> pixels(64*64*4*3,0);
    for(unsigned layer=0;layer<3;++layer){const auto &t=source.textures[layer];const int size=layer==0?64:32;
        if(t.width!=size||t.height!=size||t.rgba.size()!=size_t(size*size*4))throw std::runtime_error("Invalid sun artwork size");
        for(int y=0;y<size;++y)std::memcpy(pixels.data()+(layer*64*64+y*64)*4,t.rgba.data()+y*size*4,size*4);
    }
    glGenTextures(1,&staging);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,staging);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
    for(auto store:State::stores)glPixelStorei(store,store==GL_UNPACK_ALIGNMENT?4:0);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,64,64,3,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
void SunGpuRenderer::publish(){if(!staging)return;if(art)glDeleteTextures(1,&art);art=staging;staging=0;}
void SunGpuRenderer::discard(){if(staging)glDeleteTextures(1,&staging);staging=0;}
void SunGpuRenderer::clear(){discard();if(art)glDeleteTextures(1,&art);if(program)glDeleteProgram(program);if(vao)glDeleteVertexArrays(1,&vao);if(empty)glDeleteBuffers(1,&empty);art=program=vao=empty=0;}
unsigned SunGpuRenderer::draw(GLuint depth,int width,int height,const Mat4 &camera,const Mat4 &projection,
    const SunFlareRules &r,const std::vector<CourseSun> &suns,bool mirror,bool paused,bool flares,float brightness,OverlayVisibility *counted) {
    if(!art||(!depth&&!counted)||width<1||height<1)return 0;
    std::array<GLint,4> centres{};std::array<float,32> positions{},sizes{};std::array<float,64> colours{};std::array<float,2> alphas{},distances{},areas{};std::array<GLint,2> slots{};unsigned count=0;
    for(const auto &s:suns){const auto p=projectCourseSun(s.position,camera,projection,mirror);if(!p.visible)continue;if(count==2)break;
        centres[count*2]=int(p.x);centres[count*2+1]=int(p.y);alphas[count]=s.colour[3];const float dx=p.x-320,dy=p.y-240;distances[count]=std::sqrt(dx*dx+dy*dy)*r.centreScale;
        if(counted) {
            const unsigned slot=std::min(unsigned(&s-suns.data()),OverlayVisibility::sunSlots-1);
            slots[count]=GLint(slot);areas[count]=counted->earlierArea(slot);counted->markSun(slot,int(p.x),int(p.y),width,height);
        }
        auto discColour=s.colour;const int pauseAlpha=paused?int(double(r.fullAlpha)-r.sunPause):255;
        discColour[3]=uint8_t(pauseAlpha*int8_t(s.colour[3])/255);
        unsigned element=0;
        auto add=[&](float x,float y,float scale,const std::array<uint8_t,4> &rgba){const unsigned i=count*8+element;positions[i*2]=x;positions[i*2+1]=y;const float image=element==1?64:32;sizes[i*2]=sizes[i*2+1]=image*scale;for(unsigned c=0;c<4;++c)colours[i*4+c]=rgba[c]/255.f;++element;};
        // Continuous projected positions preserve world locking during head motion;
        // original scale/colour/occlusion rules remain in the GPU calculation.
        add(p.x*.5f,p.y*.5f,s.scale,discColour);
        for(const auto &f:s.flares)if(f.sprite>=0)add((320+dx*f.factor)*.5f,(240+dy*f.factor)*.5f,f.scale,{f.colour[0],f.colour[1],f.colour[2],255});++count;
    }
    if(!count)return 0;State saved;
    if(!counted){GLint type=0,name=0;glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);
    if(type!=GL_TEXTURE||GLuint(name)!=depth)throw std::runtime_error("Sun draw requires the eye depth texture");
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);}
    glViewport(0,0,width,height);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);glDisable(GL_RASTERIZER_DISCARD);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glUseProgram(program);glBindVertexArray(vao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,art);glBindSampler(0,0);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,counted?0:depth);glBindSampler(1,0);glBindBufferBase(GL_UNIFORM_BUFFER,0,counted?counted->earlier():empty);
    auto location=[&](const char *n){return glGetUniformLocation(program,n);};
    glUniform1i(location("counted"),counted!=nullptr);glUniform2iv(location("slots"),1,slots.data());glUniform2fv(location("areas"),1,areas.data());glUniform1i(location("artwork"),0);glUniform1i(location("eyeDepth"),1);glUniform2i(location("extent"),width,height);glUniform2iv(location("centres"),2,centres.data());glUniform2fv(location("positions"),16,positions.data());glUniform2fv(location("sizes"),16,sizes.data());glUniform4fv(location("colours"),16,colours.data());glUniform1fv(location("rawAlpha"),2,alphas.data());glUniform1fv(location("distances"),2,distances.data());glUniform1i(location("flares"),flares);glUniform1f(location("scroll"),paused?1:0);glUniform1f(location("brightness"),brightness);
    glUniform4f(location("rule0"),r.one,r.occlusionStep,r.sizeBase,r.sizeSlope);glUniform4f(location("rule1"),r.flareLimit,r.half,r.flarePause,r.inverseAlpha);glUniform4f(location("rule2"),r.centreScale,r.flareAlpha,r.referenceWidth,r.referenceHeight);
    // Match angular shape through the actual eye projection,not a4:3UI stretch.
    glUniform2f(location("axisScale"),projection.m[0]/projection.m[5],1);
    glUniform1i(location("sunCount"),count);glUniform1f(location("flashScale"),float(r.flashScale));
    // Original global sprite order:all sun discs,then each sun's seven flares.
    glUniform1i(location("pass"),0);glDrawArraysInstanced(GL_TRIANGLES,0,6,count);glUniform1i(location("pass"),1);glDrawArraysInstanced(GL_TRIANGLES,0,6,count*7);
    if(std::any_of(alphas.begin(),alphas.begin()+count,[](float a){return a>0&&a<128;})){glUniform1i(location("pass"),2);glDrawArraysInstanced(GL_TRIANGLES,0,6,1);}
    glBindBufferBase(GL_UNIFORM_BUFFER,0,0);
    if(!counted)glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);return count;
}
}
