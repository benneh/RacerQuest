// SPDX-License-Identifier: AGPL-3.0-or-later
#include "light_streak_gpu.hpp"
#include "overlay_gpu_state.hpp"
#include "sun_flare.hpp"
#include <stdexcept>
namespace rq {
LightStreakArtwork loadLightStreakArtwork(const std::string &path){
    const auto block=Bytes::read(path);return {{decodeSunFlareSprite(block.asset(128,1,0)),decodeSunFlareSprite(block.asset(127,1,0))}};
}
LightEyeProjection projectLightStreak(Vec3 position,const Mat4 &camera,const Mat4 &p,float scale){
    if(scale<=0||!std::isfinite(scale))throw std::invalid_argument("Invalid light scene scale");
    const auto v=inverseRigid(camera).point(gameToVR(position)*scale);
    const float w=p.m[3]*v.x+p.m[7]*v.y+p.m[11]*v.z+p.m[15];
    if(!std::isfinite(w)||w<=.000001f)return {};
    const float x=(p.m[0]*v.x+p.m[4]*v.y+p.m[8]*v.z+p.m[12])/w;
    const float y=(p.m[1]*v.x+p.m[5]*v.y+p.m[9]*v.z+p.m[13])/w;
    const float z=(p.m[2]*v.x+p.m[6]*v.y+p.m[10]*v.z+p.m[14])/w*.5f+.5f;
    return {x,y,z,-v.z/(.01f*scale),std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&z>=0&&z<1&&x>-1&&x<1&&y>-1&&y<1};
}
namespace {
GLuint compileLight(GLenum type,const char *source){GLuint s=glCreateShader(type);glShaderSource(s,1,&source,nullptr);glCompileShader(s);GLint ok;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){char log[2048];glGetShaderInfoLog(s,sizeof(log),nullptr,log);glDeleteShader(s);throw std::runtime_error(std::string("Light streak shader: ")+log);}return s;}
}
void LightStreakGpuRenderer::init(){
    if(program)return;detail::OverlayGpuState saved;
    const char *vs=R"(#version 300 es
precision highp float;precision highp int;
uniform highp sampler2D eyeDepth;uniform ivec2 extent;uniform vec4 lights[40];uniform float angles[40];uniform int count;uniform int pass;uniform vec2 axisScale;
uniform bool counted;uniform int slots[40];layout(std140) uniform Seen {uvec4 seen[12];};
out vec3 uv;
bool visible(int i){if(counted)return slots[i]>=0&&seen[slots[i]/4][slots[i]%4]>0u;vec4 p=lights[i];ivec2 pixel=clamp(ivec2(floor((vec2(p.x,-p.y)+1.)*.5*vec2(extent))),ivec2(0),extent-1);pixel.y=extent.y-1-pixel.y;return p.z<0.||p.z<texelFetch(eyeDepth,pixel,0).r;}
void main(){vec2 corners[6]=vec2[6](vec2(-.5,-.5),vec2(.5,-.5),vec2(.5,.5),vec2(-.5,-.5),vec2(.5,.5),vec2(-.5,.5));
 int i=gl_InstanceID;bool show=i<count&&visible(i);
 vec2 corner=corners[gl_VertexID];float c=cos(angles[i]),s=sin(angles[i]);vec2 offset=vec2(c*corner.x-s*corner.y,s*corner.x+c*corner.y);
 float size=pass==0?1.:lights[i].w;gl_Position=show?vec4(lights[i].xy+offset*32.*size*2./240.*axisScale,0.,1.):vec4(2.,2.,2.,1.);
 uv=vec3((vec2(.5)+(corner+.5)*31.)/32.,float(pass));})";
    const char *fs=R"(#version 300 es
precision highp float;uniform highp sampler2DArray artwork;uniform float alpha;uniform float brightness;in vec3 uv;out vec4 pixel;
void main(){pixel=texture(artwork,uv);pixel.a*=alpha;pixel.rgb*=brightness;})";
    const auto vertex=compileLight(GL_VERTEX_SHADER,vs),fragment=compileLight(GL_FRAGMENT_SHADER,fs);program=glCreateProgram();glAttachShader(program,vertex);glAttachShader(program,fragment);glLinkProgram(program);glDeleteShader(vertex);glDeleteShader(fragment);GLint ok;glGetProgramiv(program,GL_LINK_STATUS,&ok);if(!ok)throw std::runtime_error("Light streak link failed");glGenVertexArrays(1,&vao);
    glUniformBlockBinding(program,glGetUniformBlockIndex(program,"Seen"),0);glGenBuffers(1,&empty);glBindBuffer(GL_UNIFORM_BUFFER,empty);glBufferData(GL_UNIFORM_BUFFER,192,nullptr,GL_STATIC_DRAW);glBindBuffer(GL_UNIFORM_BUFFER,0);
    counting=glGetUniformLocation(program,"counted");slotList=glGetUniformLocation(program,"slots");image=glGetUniformLocation(program,"artwork");depthImage=glGetUniformLocation(program,"eyeDepth");extent=glGetUniformLocation(program,"extent");lights=glGetUniformLocation(program,"lights");angles=glGetUniformLocation(program,"angles");count=glGetUniformLocation(program,"count");pass=glGetUniformLocation(program,"pass");axis=glGetUniformLocation(program,"axisScale");alpha=glGetUniformLocation(program,"alpha");brightness=glGetUniformLocation(program,"brightness");
}
void LightStreakGpuRenderer::stage(const LightStreakArtwork &source){
    if(!program)throw std::runtime_error("Light renderer not initialized");detail::OverlayGpuState saved;discard();std::vector<uint8_t> pixels;pixels.reserve(32*32*4*2);
    for(const auto &t:source.textures){if(t.width!=32||t.height!=32||t.rgba.size()!=32*32*4)throw std::runtime_error("Invalid light artwork");pixels.insert(pixels.end(),t.rgba.begin(),t.rgba.end());}
    glGenTextures(1,&staging);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,staging);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);for(auto store:detail::OverlayGpuState::stores)glPixelStorei(store,store==GL_UNPACK_ALIGNMENT?4:0);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,32,32,2,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
void LightStreakGpuRenderer::publish(){if(!staging)return;if(art)glDeleteTextures(1,&art);art=staging;staging=0;}
void LightStreakGpuRenderer::discard(){if(staging)glDeleteTextures(1,&staging);staging=0;}
void LightStreakGpuRenderer::clear(){discard();if(art)glDeleteTextures(1,&art);if(program)glDeleteProgram(program);if(vao)glDeleteVertexArrays(1,&vao);if(empty)glDeleteBuffers(1,&empty);art=program=vao=empty=0;}
unsigned LightStreakGpuRenderer::draw(GLuint depth,int width,int height,const Mat4 &camera,const Mat4 &projection,float sceneScale,const LightStreakRules &rules,const LightStreakPoints &points,bool paused,float sceneBrightness,OverlayVisibility *counted){
    if(!ready()||(!depth&&!counted)||width<=0||height<=0)return 0;
    if(sceneScale<=0||!std::isfinite(sceneScale))throw std::invalid_argument("Invalid light scene scale");
    std::array<float,160> projected{};std::array<GLint,40> slots{};std::array<float,40> rotation{};unsigned n=0;
    // Every on-screen authored light is eligible; eye depth still hides occluded sources.
    for(const auto &point:points){if(!point.valid)continue;const auto q=projectLightStreak(point.position,camera,projection,sceneScale);if(!q.visible)continue;
        float size=rules.initialSize;if(q.distance>rules.nearDistance)size=rules.sizeNumerator/q.distance;size=std::min(size,rules.maxSize);
        projected[n*4]=q.x;projected[n*4+1]=q.y;projected[n*4+2]=q.depth;projected[n*4+3]=size;
        if(counted) {
            const unsigned light=unsigned(&point-points.data()),slot=OverlayVisibility::sunSlots+light;
            slots[n]=light<OverlayVisibility::lightSlots&&counted->earlierArea(slot)>0?GLint(slot):-1;
            counted->markLight(light,q.x,q.y,q.depth,width,height);
        }
        // Normalize raw pixels to the640-wide reference,independent of eye resolution.
        rotation[n]=(rules.pivot-(q.x+1)*320)*rules.rotationScale*(3.14159265358979323846f/180);++n;
    }if(!n)return 0;
    detail::OverlayGpuState saved;if(!counted){GLint type=0,name=0;glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE,&type);glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&name);if(type!=GL_TEXTURE||GLuint(name)!=depth)throw std::runtime_error("Light draw requires the eye depth texture");
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);}glViewport(0,0,width,height);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);glDisable(GL_RASTERIZER_DISCARD);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glUseProgram(program);glBindVertexArray(vao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,art);glBindSampler(0,0);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,counted?0:depth);glBindSampler(1,0);glBindBufferBase(GL_UNIFORM_BUFFER,0,counted?counted->earlier():empty);glUniform1i(counting,counted!=nullptr);glUniform1iv(slotList,40,slots.data());
    glUniform1i(image,0);glUniform1i(depthImage,1);glUniform2i(extent,width,height);glUniform4fv(lights,40,projected.data());glUniform1fv(angles,40,rotation.data());glUniform1i(count,int(n));glUniform2f(axis,projection.m[0]/projection.m[5],1);glUniform1f(alpha,paused?128.f/255:1);glUniform1f(brightness,sceneBrightness);
    // Original global sprite order:all128streaks,then all127stars.
    for(int layer=0;layer<2;++layer){glUniform1i(pass,layer);glDrawArraysInstanced(GL_TRIANGLES,0,6,n);}
    glBindBufferBase(GL_UNIFORM_BUFFER,0,0);
    if(!counted)glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);return n;
}
}
