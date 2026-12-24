// SPDX-License-Identifier: AGPL-3.0-or-later
// Render original front-end rooms with the production shader, offscreen on Quest.
#include "frontend.hpp"
#include "physics.hpp"
#include "gl_scene.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc,char **argv) {
    try {
        if(argc<4 || argc>6)throw std::runtime_error("frontend_preview executable assets output-prefix [model, track:ID, planet:ID or selection:ID [animation seconds]]");
        EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if(!eglInitialize(display,nullptr,nullptr))throw std::runtime_error("EGL init");
        const EGLint attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
        EGLConfig config;EGLint count;
        if(!eglChooseConfig(display,attrs,&config,1,&count)||!count)throw std::runtime_error("EGL config");
        const int size=768;
        const EGLint dims[]={EGL_WIDTH,size,EGL_HEIGHT,size,EGL_NONE},version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        auto surface=eglCreatePbufferSurface(display,config,dims);
        auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        if(!eglMakeCurrent(display,surface,surface,context))throw std::runtime_error("EGL context");
        auto models=Bytes::read(std::string(argv[2])+"/out_modelblock.bin");
        auto textures=Bytes::read(std::string(argv[2])+"/out_textureblock.bin");
        const auto cameras=readFrontendCameras(argv[1]);
        const GLuint shader=program(),white=uploadTexture(Texture{});
        glUseProgram(shader);
        SceneLighting lighting;lighting.init(shader);lighting.set();
        SceneFog fog;fog.init(shader);fog.set({});
        glUniform1f(glGetUniformLocation(shader,"sceneBrightness"),1);
        glUniform1i(glGetUniformLocation(shader,"image"),0);
        glViewport(0,0,size,size);
        std::vector<unsigned> rooms{83,84,85,154};
        const unsigned views[]={20,1,3,36};
        const bool trackLayout=argc>=5 && std::string(argv[4]).rfind("track:",0)==0;
        const bool selectionLayout=argc>=5 && std::string(argv[4]).rfind("selection:",0)==0;
        const bool planetLayout=selectionLayout||(argc>=5 && std::string(argv[4]).rfind("planet:",0)==0);
        unsigned trackId=0;
        if(trackLayout) {trackId=unsigned(std::stoul(std::string(argv[4]).substr(6)));rooms={154};}
        else if(planetLayout) {trackId=unsigned(std::stoul(std::string(argv[4]).substr(selectionLayout?10:7)));rooms={154};}
        else if(argc>=5)rooms={unsigned(std::stoul(argv[4]))};
        for(unsigned room=0;room<rooms.size();++room) {
            auto scene=parseFrontendScene(models.asset(rooms[room],2,1),textures);
            if(argc==6) {
                // Retail consumes the initialization flag before advancing time.
                updateTrackTextureAnimations(scene,0);
                updateTrackTextureAnimations(scene,std::stod(argv[5]));
            }
            FrontendCamera framing;
            float previewTransition=.5f;
            if(trackLayout)framing=cameras[37];
            else if(planetLayout)framing=cameras[36];
            else if(argc<5)framing=cameras[views[room]];
            else {
                // Isolated asset inspection only; production room views use the original table.
                Vec3 lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
                for(const auto &m:scene.meshes)for(const auto &v:m.vertices) {
                    lo={std::min(lo.x,v.p.x),std::min(lo.y,v.p.y),std::min(lo.z,v.p.z)};
                    hi={std::max(hi.x,v.p.x),std::max(hi.y,v.p.y),std::max(hi.z,v.p.z)};
                }
                const auto center=(lo+hi)*.5f;const float distance=length(hi-lo)*1.1f;
                framing={vrToGame(center+Vec3{distance*.4f,distance*.3f,distance}),vrToGame(center)};
            }
            if(selectionLayout) {
                const double time=argc==6?std::stod(argv[5]):2;
                if(!std::isfinite(time)||time<0||time>10)throw std::runtime_error("Invalid selection time");
                FrontendCameraMove move;move.current=cameras[36];move.focus(cameras,37);
                previewTransition=0;
                for(unsigned tick=0;tick<unsigned(time*120);++tick) {
                    move.advance({12,-1,0,0},1.f/120);
                    previewTransition=std::min(1.f,previewTransition+3.3f/120);
                }
                framing=move.current;previewTransition*=.5f;
                std::cout<<"selection camera eye "<<framing.eye.x<<' '<<framing.eye.y<<' '<<framing.eye.z
                         <<" transition "<<previewTransition<<" moving "<<move.moving<<'\n';
            }
            std::vector<Mat4> placements(scene.meshes.size());
            if(selectionLayout) {
                auto projector=loadFrontendProjector(models.asset(175,2,1),textures,cameras[36]);
                const double time=argc==6?std::stod(argv[5]):2;
                FrontendCameraMove move;move.current=cameras[36];move.focus(cameras,37);
                FrontendProjectorFrame state;
                projector.input.primary=true;
                auto sample=[](){return 0x40000000u;};
                projector.input.eye=move.current.eye;projector.input.target=move.current.target;
                state=projector.update(0,sample);
                for(unsigned tick=0;tick<unsigned(time*120);++tick) {
                    projector.input.transition=std::min(1.f,projector.input.transition+3.3f/120);
                    move.advance({12,-1,0,0},1.f/120);
                    projector.input.eye=move.current.eye;projector.input.target=move.current.target;
                    state=projector.update(1.f/120,sample);
                }
                lighting.set(renderTerrainLight(state.light));
                auto &asset=projector.geometry;
                for(unsigned i=0;i<asset.meshes.size();++i)if(projector.meshVisible[i]) {
                    auto mesh=std::move(asset.meshes[i]);
                    if(mesh.texture>=0)mesh.texture+=int(scene.textures.size());
                    scene.meshes.push_back(std::move(mesh));placements.push_back(projector.meshTransforms[i]);
                }
                for(auto &texture:asset.textures)scene.textures.push_back(std::move(texture));
            }
            auto append=[&](unsigned model,const Mat4 &layout) {
                auto asset=parseFrontendScene(models.asset(model,2,1),textures);
                for(auto &mesh:asset.meshes) {
                    if(mesh.texture>=0)mesh.texture+=int(scene.textures.size());
                    scene.meshes.push_back(std::move(mesh));placements.push_back(gameTransformToVR(layout));
                }
                for(auto &texture:asset.textures)scene.textures.push_back(std::move(texture));
            };
            if(planetLayout) {
                OriginalRandom random;
                auto system=initializeFrontendPlanets([&](){return random.next();});
                const double time=argc==6?std::stod(argv[5]):0;
                if(time<0||time>10)throw std::runtime_error("Invalid preview time");
                for(unsigned tick=0;tick<unsigned(time*120);++tick) {
                    for(auto &s:system.planets)updateFrontendPlanet(s,1.f/120);
                    for(auto &s:system.moons)updateFrontendMoon(s,1.f/120);
                }
                const auto camera=vrTransformToGame(frontendCameraPose(framing));
                const auto holo=Mat4::translation(framing.target);
                const auto &planet=system.planets.at(trackId);
                append(frontendPlanetModel(trackId),frontendPlanetTransform(trackId,planet,camera,holo,
                    cameras[36].target,previewTransition,18.47f));
                const auto range=system.moonRanges.at(trackId);
                for(int i=range[0];i<=range[1];++i)
                    append(81,frontendMoonTransform(planet,system.moons.at(i),camera,holo,cameras[36].target,previewTransition));
            }
            if(trackLayout) {
                auto preview=parseFrontendScene(models.asset(frontendTrackPreview(trackId).model,2,1),textures);
                const auto layout=gameTransformToVR(frontendTrackPreviewTransform(trackId,
                    vrTransformToGame(frontendCameraPose(framing)),framing.target,.5f));
                for(auto &mesh:preview.meshes) {
                    if(mesh.texture>=0)mesh.texture+=int(scene.textures.size());
                    // Retail chooses a random alpha on each draw; use its midpoint
                    // for repeatable captures (not a replacement for live flicker).
                    mesh.courseMaterial.primitiveAlpha=frontendTrackPreviewAlpha(0x40000000)/255.f;
                    scene.meshes.push_back(std::move(mesh));placements.push_back(layout);
                }
                for(auto &texture:preview.textures)scene.textures.push_back(std::move(texture));
            }
            std::vector<GpuMesh> meshes;std::vector<GLuint> images;
            for(const auto &m:scene.meshes)meshes.push_back(upload(m));
            for(const auto &t:scene.textures)images.push_back(uploadTexture(t));
            for(unsigned eye=0;eye<2;++eye) {
                const Mat4 camera=frontendCameraPose(framing)*
                    Mat4::translation({eye?.032f:-.032f,0,0});
                const Mat4 pv=projection({-.65f,.65f,.65f,-.65f},500)*inverseRigid(camera);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
                glClearColor(.02f,.025f,.035f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                std::vector<unsigned> order;
                for(unsigned i=0;i<meshes.size();++i)if(!meshes[i].translucent)order.push_back(i);
                std::vector<unsigned> blended;
                for(unsigned i=0;i<meshes.size();++i)if(meshes[i].translucent)blended.push_back(i);
                const Vec3 eyePosition{camera.m[12],camera.m[13],camera.m[14]};
                std::stable_sort(blended.begin(),blended.end(),[&](unsigned a,unsigned b){
                    return length(placements[a].point(meshes[a].center)-eyePosition)>
                           length(placements[b].point(meshes[b].center)-eyePosition);});
                order.insert(order.end(),blended.begin(),blended.end());
                for(unsigned i:order) {
                    const auto &m=meshes[i];const auto &c=m.courseMaterial;
                    lighting.apply(m,placements[i]);
                    const auto mvp=pv*placements[i];
                    glUniformMatrix4fv(glGetUniformLocation(shader,"mvp"),1,GL_FALSE,mvp.m);
                    glUniform2fv(glGetUniformLocation(shader,"textureMirror"),1,m.textureMirror.data());
                    glUniform2fv(glGetUniformLocation(shader,"sceneUV"),1,m.textureOffset.data());
                    glUniform1i(glGetUniformLocation(shader,"courseMode"),c.mode);
                    glUniform1i(glGetUniformLocation(shader,"courseCutout"),c.cutout);
                    glUniform3fv(glGetUniformLocation(shader,"coursePrimitive"),1,c.primitive.data());
                    glUniform1f(glGetUniformLocation(shader,"courseAlpha"),c.primitiveAlpha);
                    glUniform1i(glGetUniformLocation(shader,"translucent"),m.translucent);
                    if(m.visibleFaces==3)glDisable(GL_CULL_FACE);
                    else {glEnable(GL_CULL_FACE);glCullFace(m.visibleFaces==1?GL_BACK:GL_FRONT);}
                    if(c.depthTest)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
                    glDepthMask(c.depthWrite?GL_TRUE:GL_FALSE);
                    if(m.translucent){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);}
                    else glDisable(GL_BLEND);
                    glBindTexture(GL_TEXTURE_2D,m.texture<0?white:images.at(m.texture));
                    glBindVertexArray(m.vao);glDrawElements(GL_TRIANGLES,m.count,GL_UNSIGNED_INT,nullptr);
                }
                std::vector<unsigned char> pixels(size*size*4);
                glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("Front-end GLES error");
                const auto path=std::string(argv[3])+std::to_string(rooms[room])+"-"+std::to_string(eye)+".ppm";
                std::ofstream out(path,std::ios::binary);out<<"P6\n"<<size<<' '<<size<<"\n255\n";
                for(int y=size-1;y>=0;--y)for(int x=0;x<size;++x)out.write((char*)&pixels[(y*size+x)*4],3);
                if(!out)throw std::runtime_error("Preview write failed");
                std::cout<<path<<'\n';
            }
            // Probe lifetime is bounded to four rooms; reclaim GPU objects here.
            for(auto &m:meshes){glDeleteVertexArrays(1,&m.vao);glDeleteBuffers(1,&m.vbo);glDeleteBuffers(1,&m.ibo);}
            glDeleteTextures(GLsizei(images.size()),images.data());
        }
        return 0;
    } catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
