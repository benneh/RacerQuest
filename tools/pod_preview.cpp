// SPDX-License-Identifier: AGPL-3.0-or-later
// Offscreen Quest GPU inspection using the application's actual asset and GL helpers.
#include "dashboard.hpp"
#include "player_cockpit.hpp"
#include "seat_grip_alignment.hpp"
#include "cockpit_alignment.hpp"
#include "gl_scene.hpp"
#include "pod_view.hpp"
#include "race_field.hpp"
#include "vehicle.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        const bool inspectCloseups=argc>=5&&std::string(argv[4])=="--cockpit-closeups";
        if (argc < 4 || argc > 8 || (argc==7&&!inspectCloseups) || (inspectCloseups&&argc!=7) || (argc==8 && std::string(argv[4])!="--cockpit-dashboard") ||
                                    (argc >= 5 && std::string(argv[4]) != "--cockpit-meshes" &&
                                     std::string(argv[4]) != "--cockpit-grips" &&
                                     std::string(argv[4]) != "--cockpit-dashboard" &&
                                     std::string(argv[4]) != "--cockpit-reference" && !inspectCloseups))
            throw std::runtime_error("pod_preview <data directory> <exe> <output prefix> [--cockpit-meshes|--cockpit-grips|--cockpit-reference|--cockpit-dashboard|--cockpit-closeups] [pilot] [dashboard forward/lift offsets OR closeup mesh indices separated by commas]");
        const bool inspectMeshes = argc >= 5 && std::string(argv[4]) == "--cockpit-meshes";
        const bool inspectGrips = argc >= 5 && std::string(argv[4]) == "--cockpit-grips";
        const bool inspectReference = inspectCloseups || (argc >= 5 && std::string(argv[4]) == "--cockpit-reference");
        std::vector<unsigned> closeupMeshes;
        if(inspectCloseups) {
            std::istringstream list(argv[6]);std::string item;
            while(std::getline(list,item,',')) {
                if(item.empty()||item.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("Invalid closeup mesh list");
                closeupMeshes.push_back(unsigned(std::stoul(item)));
            }
            if(closeupMeshes.empty())throw std::runtime_error("Empty closeup mesh list");
        }
        const bool inspectDashboard = argc >= 5 && std::string(argv[4]) == "--cockpit-dashboard";
        const unsigned pilot = argc >= 6 ? unsigned(std::stoul(argv[5])) : 0;
        if (pilot >= 23) throw std::runtime_error("Invalid pilot");
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr))
            throw std::runtime_error("EGL initialization failed");
        EGLint attrs[] = {EGL_RENDERABLE_TYPE,
                          EGL_OPENGL_ES3_BIT,
                          EGL_SURFACE_TYPE,
                          EGL_PBUFFER_BIT,
                          EGL_RED_SIZE,
                          8,
                          EGL_GREEN_SIZE,
                          8,
                          EGL_BLUE_SIZE,
                          8,
                          EGL_DEPTH_SIZE,
                          24,
                          EGL_NONE};
        EGLConfig config;
        EGLint count;
        if (!eglChooseConfig(display, attrs, &config, 1, &count) || !count)
            throw std::runtime_error("No offscreen GLES3 config");
        const int size = inspectMeshes ? 256 : inspectReference || inspectDashboard ? 512 : 1024;
        EGLint pbuffer[] = {EGL_WIDTH, size, EGL_HEIGHT, size, EGL_NONE};
        EGLSurface surface = eglCreatePbufferSurface(display, config, pbuffer);
        EGLint contextAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("Offscreen GLES3 context failed");
        const auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        const auto textureBlock = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        const auto ids = readPodModelIds(argv[2], pilot);
        auto pod = parsePodModel(mergeAlternateModel(models.asset(ids.detailed,2,1),
            models.asset(ids.alternate,2,1), models.asset(ids.alternate,2,0)), textureBlock);
        Track referenceCockpit;
        if (inspectReference) referenceCockpit = pod.cockpit;
        const auto instrumentMesh = preparePlayerCockpit(pod,pilot);
        if(argc==8) {
            const float forward=std::stof(argv[6]),lift=std::stof(argv[7]);
            if(!std::isfinite(forward) || !std::isfinite(lift))
                throw std::runtime_error("Invalid diagnostic seat offset");
            pod.seatedEye.y+=forward;pod.seatLift+=lift;
        }
        if (inspectReference) pod.cockpit = std::move(referenceCockpit);
        for(auto index:closeupMeshes)if(index>=pod.cockpit.meshes.size()||pod.cockpit.meshes[index].vertices.empty())throw std::runtime_error("Unknown/empty closeup mesh");
        // Retain source geometry next to the images for cockpit instrument fitting.
        std::ofstream geometry(std::string(argv[3]) + "cockpit.txt");
        for (unsigned index = 0; index < pod.cockpit.meshes.size(); ++index) {
            const auto &mesh = pod.cockpit.meshes[index];
            geometry << "mesh " << index << " texture " << mesh.texture << " node " << mesh.sourceNode
                     << '\n';
            for (const auto &vertex : mesh.vertices) {
                auto p = vrToGame(vertex.p);
                geometry << p.x << ' ' << p.y << ' ' << p.z << ' ' << vertex.u << ' ' << vertex.v << '\n';
            }
            geometry << "indices";
            for (auto index : mesh.indices)
                geometry << ' ' << index;
            geometry << '\n';
        }
        auto offsets = readPodVisualOffsets(argv[2], pilot);
        const auto assembly = readPodAssemblyOffsets(argv[2], pilot);
        auto track = loadTrack(argv[1]);
        CollisionWorld world(track.collision);
        PracticeVehicle vehicle(readPodStats(argv[2], pilot), offsets);
        if (!vehicle.reset(TrackQueries(world), vrToGame(track.spline.front().p),
                           vrToGame(track.spline.front().out - track.spline.front().p)))
            throw std::runtime_error("Preview vehicle placement failed");
        auto route = std::make_shared<TrackRoute>(track.route, world);
        RaceFieldConfig fieldConfig;
        fieldConfig.pilot = pilot;
        RaceField field(argv[2], route, readCourseRaceInfo(argv[2], 115, 74), fieldConfig);
        if (!field.reset(TrackQueries(world)))
            throw std::runtime_error(field.error());
        std::vector<OpponentModel> opponents(field.size());
        for (size_t slot = 0; slot < field.size(); ++slot)
            if (int(slot) != field.localIndex())
                opponents[slot] =
                    loadOpponentModel(argv[1], readPodModelIds(argv[2], field.roster()[slot].pilot).opponent);
        Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit, &track};
        Vec3 locations[] = {assembly[0], assembly[1], assembly[2]};
        std::vector<GpuMesh> meshes[4];
        std::vector<GLuint> textures[4];
        for (int p = 0; p < 4; ++p) {
            for (auto &m : parts[p]->meshes)
                meshes[p].push_back(upload(m));
            for (auto &t : parts[p]->textures)
                textures[p].push_back(uploadTexture(t));
        }
        GLuint shader = program(), white = uploadTexture(Texture{});
        DashboardState instrumentState;
        instrumentState.speed = 426;
        instrumentState.maximumSpeed = 490;
        instrumentState.heat = .62f;
        instrumentState.charge = 1;
        instrumentState.boostStage = 2;
        instrumentState.damage = {.05f, .2f, .35f, .1f, .6f, .85f};
        auto dashboard = upload(instrumentMesh);
        GpuMesh gripGuide;
        std::array<Vec3,2> gripAnchors;
        if (inspectGrips) {
            if (!cockpitHandholds(pod,pilot,gripAnchors)) throw std::runtime_error("No cockpit grip anchors");
            gripGuide = upload(cockpitGripGuideMesh());
        }
        auto instrumentPixels = renderDashboard(instrumentState);
        GLuint instrumentTexture = uploadTexture(instrumentPixels);
        glUseProgram(shader);
        SceneLighting lighting;
        lighting.init(shader);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        GLint mvp = glGetUniformLocation(shader, "mvp");
        const GLint translucent=glGetUniformLocation(shader,"translucent");
        const auto drawMesh=[&](const GpuMesh &mesh) {
            // Match App::draw's neutral pod face and transparency state.
            // Two-sided opaque previews can invent cockpit obstructions.
            if(mesh.visibleFaces==3)glDisable(GL_CULL_FACE);
            else {
                glEnable(GL_CULL_FACE);
                glCullFace(mesh.visibleFaces==1?GL_BACK:GL_FRONT);
            }
            if(mesh.translucent) {
                glUniform1i(translucent,1);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
            }
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES,mesh.count,GL_UNSIGNED_INT,nullptr);
            if(mesh.translucent) {
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
                glUniform1i(translucent,0);
            }
        };
        glUniform1i(glGetUniformLocation(shader, "image"), 0);
        glEnable(GL_DEPTH_TEST);
        glViewport(0, 0, size, size);
        for (int frame = 0; frame < (inspectCloseups ? int(closeupMeshes.size()*3) : inspectMeshes ? int(pod.cockpit.meshes.size()) : inspectReference ? 3 : inspectDashboard ? 6 : inspectGrips ? 1 : 20); ++frame) {
            const int dashboardViews[]={1,4,5,7,8,0};
            const int view = inspectDashboard ? dashboardViews[frame] :
                inspectMeshes || inspectGrips || inspectReference ? 1 : frame;
            if (view == 18)
                for (int tick = 0; tick < 600; ++tick)
                    if (!field.step(TrackQueries(world), {}, 1. / 120))
                        throw std::runtime_error(field.error());
            float brightness = view == 9 ? .5f : view == 10 ? 0.f : 1.f;
            glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), brightness);
            if (view == 9 || view >= 12) {
                instrumentState.recovering = view < 12;
                instrumentState.position = view >= 16 ? field.results()[field.localIndex()].rank : 0;
                instrumentState.racers = view >= 16 ? int(field.size()) : 0;
                instrumentState.timed = view >= 12;
                instrumentState.countdown = view == 12;
                instrumentState.startTime = view == 12 ? 2.3f : view == 13 ? .5f : 5;
                instrumentState.finished = view == 15;
                instrumentState.lap = 3;
                instrumentState.raceTime = 183.456f;
                instrumentState.lapTime = 59.123f;
                auto pixels = renderDashboard(instrumentState);
                glBindTexture(GL_TEXTURE_2D, instrumentTexture);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pixels.width, pixels.height, GL_RGBA,
                                GL_UNSIGNED_BYTE, pixels.rgba.data());
                glGenerateMipmap(GL_TEXTURE_2D);
            }
            Mat4 body = podBodyPose({}, {0, 1, 0}, {0, 0, 1});
            if (view == 3)
                body = podBodyPose(vehicle.position, vehicle.forward, vehicle.up);
            const auto &localCar = *field.localVehicle();
            if (view >= 16)
                body = podBodyPose(localCar.position, localCar.forward, localCar.up);
            Vec3 seat = seatedViewPosition(body, offsets, pod.seatedEye, pod.seatLift) * drivingRenderScale;
            Mat4 camera = Mat4::translation(seat);
            if (view == 3)
                camera = camera * Mat4::yaw(std::atan2(-vehicle.forward.x, vehicle.forward.y));
            if (view >= 16)
                camera = camera * Mat4::yaw(std::atan2(-localCar.forward.x, localCar.forward.y));
            if (view == 16)
                camera = camera * Mat4::yaw(-.6f);
            if (view == 17)
                camera = camera * Mat4::yaw(2.5f);
            if (view == 4)
                camera.m[13] -= .2f;
            if (view == 5)
                camera.m[13] += .2f;
            if (view == 7)
                camera.m[12] -= .032f;
            if (view == 8)
                camera.m[12] += .032f;
            if (view == 6) {
                body = podBodyPose({}, {0, 1, 0}, {std::sin(.4f), 0, std::cos(.4f)});
                seat = seatedViewPosition(body, offsets, pod.seatedEye) * drivingRenderScale;
                camera = Mat4::translation(seat);
            }
            if (view == 1 || (view >= 4 && view < 16) || view == 19) {
                // Look down into the seat to inspect pilot occlusion and cockpit surfaces.
                Mat4 pitch;
                float a = inspectMeshes || inspectDashboard || (inspectGrips && pilot) ? -1.15f : -.7f;
                pitch.m[5] = pitch.m[10] = std::cos(a);
                pitch.m[6] = std::sin(a);
                pitch.m[9] = -std::sin(a);
                camera = camera * pitch;
            } else if (view == 2) {
                camera = Mat4::translation({7, 5, 8});
                Vec3 forward = normalize(Vec3{} - Vec3{7, 5, 8});
                Vec3 right = normalize(cross(forward, {0, 1, 0}));
                Vec3 up = cross(right, forward);
                Vec3 axes[] = {right, up, forward * -1.f};
                for (int i = 0; i < 3; ++i) {
                    camera.m[i * 4] = axes[i].x;
                    camera.m[i * 4 + 1] = axes[i].y;
                    camera.m[i * 4 + 2] = axes[i].z;
                }
            }
            if (inspectReference && !inspectCloseups) {
                // External views retain the original pilot, exposing where the
                // modeled hands meet controls without changing the in-game seat.
                const Vec3 target = seat + Vec3{0,-.3f,0};
                const Vec3 offsets[] = {{.9f,.45f,.9f},{-.9f,.45f,.9f},{0,.9f,-1.f}};
                const Vec3 position = target + offsets[frame];
                const Vec3 forward = normalize(target-position);
                const Vec3 right = normalize(cross(forward,{0,1,0}));
                const Vec3 up = cross(right,forward);
                camera = Mat4::translation(position);
                const Vec3 axes[] = {right,up,forward*-1.f};
                for (unsigned i=0;i<3;++i) {
                    camera.m[i*4]=axes[i].x; camera.m[i*4+1]=axes[i].y;
                    camera.m[i*4+2]=axes[i].z;
                }
            }
            if(inspectCloseups) {
                const auto &source=pod.cockpit.meshes.at(closeupMeshes.at(frame/3));
                Vec3 lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
                for(const auto &vertex:source.vertices) {
                    const auto p=vertex.p;
                    lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                    hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                }
                const auto target=body.point(gameToVR(locations[2])+(lo+hi)*.5f)*drivingRenderScale;
                const float distance=std::max(.22f,length(hi-lo)*drivingRenderScale*1.4f);
                const Vec3 directions[]={{.9f,.55f,.9f},{-.9f,.55f,.9f},{0,.9f,-1.f}};
                const auto position=target+normalize(directions[frame%3])*distance;
                const auto forward=normalize(target-position),right=normalize(cross(forward,{0,1,0})),up=cross(right,forward);
                camera=Mat4::translation(position);const Vec3 axes[]={right,up,forward*-1.f};
                for(unsigned i=0;i<3;++i){camera.m[i*4]=axes[i].x;camera.m[i*4+1]=axes[i].y;camera.m[i*4+2]=axes[i].z;}
                std::cout<<"CLOSEUP mesh="<<closeupMeshes[frame/3]<<" view="<<frame%3<<" distance_m="<<distance<<'\n';
            }
            // A wider diagnostic view keeps close, widely spaced handles visible.
            const float fov=inspectGrips?1.f:.75f;
            Mat4 pv = projection({-fov, fov, fov, -fov}, 1500 * drivingRenderScale) *
                      inverseRigid(camera) * uniformScale(drivingRenderScale);
            glClearColor(.15f * brightness, .2f * brightness, .27f * brightness, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            for (int p = 0; p < (view == 3 || view >= 16 ? 4 : 3); ++p) {
                if ((inspectMeshes || inspectReference) && p != 2) continue;
                const Mat4 world = p == 3 ? Mat4{} : body * Mat4::translation(gameToVR(locations[p]));
                Mat4 matrix = pv * world;
                glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                for (auto &mesh : meshes[p]) {
                    if (mesh.translucent) continue;
                    if (inspectMeshes && &mesh != &meshes[p].at(frame)) continue;
                    if(inspectCloseups)glUniform1f(glGetUniformLocation(shader,"sceneBrightness"),&mesh==&meshes[p].at(closeupMeshes[frame/3])?1.f:.35f);
                    lighting.apply(mesh, world);
                    glBindTexture(GL_TEXTURE_2D, mesh.texture >= 0 ? textures[p][mesh.texture] : white);
                    glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1, mesh.textureMirror.data());
                    drawMesh(mesh);
                }
            }
            if (view >= 16) {
                for (size_t slot = 0; slot < field.size(); ++slot) {
                    if (int(slot) == field.localIndex())
                        continue;
                    auto pose = field.pose(slot, 1);
                    auto &part = opponents[slot].lod[length(pose.position - localCar.position) < 101 ? 0 : 1];
                    const Mat4 world = podBodyPose(pose.position, pose.forward, pose.up);
                    Mat4 matrix = pv * world;
                    glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                    std::vector<GLuint> textures;
                    for (auto &t : part.textures)
                        textures.push_back(uploadTexture(t));
                    for (auto &m : part.meshes) {
                        auto mesh = upload(m);
                        lighting.apply(mesh, world);
                        glBindTexture(GL_TEXTURE_2D, m.texture >= 0 ? textures[m.texture] : white);
                        glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1,
                                     mesh.textureMirror.data());
                        drawMesh(mesh);
                        destroy(mesh);
                    }
                    glDeleteTextures(GLsizei(textures.size()), textures.data());
                }
            }
            if (!inspectMeshes && !inspectReference) {
                Mat4 instrumentMatrix = pv * body * Mat4::translation(gameToVR(locations[2]));
                lighting.apply(dashboard,body*Mat4::translation(gameToVR(locations[2])));
                glUniformMatrix4fv(mvp, 1, GL_FALSE, instrumentMatrix.m);
                glBindTexture(GL_TEXTURE_2D, instrumentTexture);
                glUniform2f(glGetUniformLocation(shader, "textureMirror"), 0, 0);
                drawMesh(dashboard);
            }
            // App renders the windshield after opaque geometry and instruments.
            for(int p=0;p<(view==3 || view>=16?4:3);++p) {
                if((inspectMeshes || inspectReference) && p!=2)continue;
                const Mat4 world=p==3?Mat4{}:body*Mat4::translation(gameToVR(locations[p]));
                const Mat4 matrix=pv*world;
                glUniformMatrix4fv(mvp,1,GL_FALSE,matrix.m);
                for(const auto &mesh:meshes[p]) {
                    if(!mesh.translucent || (inspectMeshes && &mesh!=&meshes[p].at(frame)))continue;
                    lighting.apply(mesh,world);
                    glBindTexture(GL_TEXTURE_2D,mesh.texture>=0?textures[p][mesh.texture]:white);
                    glUniform2fv(glGetUniformLocation(shader,"textureMirror"),1,mesh.textureMirror.data());
                    drawMesh(mesh);
                }
            }
            if (inspectGrips) {
                glDisable(GL_DEPTH_TEST);
                glBindTexture(GL_TEXTURE_2D, white);
                glBindVertexArray(gripGuide.vao);
                for (auto anchor : gripAnchors) {
                    Mat4 world = body * Mat4::translation(gameToVR(locations[2] + anchor)) *
                                 uniformScale(1.f/drivingRenderScale);
                    Mat4 matrix = pv * world;
                    lighting.apply(gripGuide, world);
                    glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                    drawMesh(gripGuide);
                }
            }
            std::vector<uint8_t> pixels(size * size * 4);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("GL rendering/readback failed");
            if (view == 10)
                for (size_t i = 0; i < pixels.size(); i += 4)
                    if (pixels[i] || pixels[i + 1] || pixels[i + 2])
                        throw std::runtime_error("Recovery blackout left visible scene pixels");
            std::string filename = std::string(argv[3]) + std::to_string(frame) + ".ppm";
            std::ofstream out(filename, std::ios::binary);
            out << "P6\n" << size << ' ' << size << "\n255\n";
            for (int y = size - 1; y >= 0; --y)
                for (int x = 0; x < size; ++x)
                    out.write(reinterpret_cast<const char *>(pixels.data() + (y * size + x) * 4), 3);
            if (!out)
                throw std::runtime_error("Preview write failed");
            std::cout << filename << '\n';
        }
        for (auto &part : meshes)
            for (auto &mesh : part)
                destroy(mesh);
        for (auto &part : textures)
            glDeleteTextures(GLsizei(part.size()), part.data());
        glDeleteTextures(1, &white);
        glDeleteTextures(1, &instrumentTexture);
        destroy(dashboard);
        if (inspectGrips) destroy(gripGuide);
        glDeleteProgram(shader);
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroySurface(display, surface);
        eglDestroyContext(display, context);
        eglTerminate(display);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
