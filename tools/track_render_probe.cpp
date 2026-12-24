// Original track rendering comparison on the Quest GPU, without a VR session.
#include "gl_scene.hpp"
#include "gpu_timer.hpp"
#include "mirror_track.hpp"
#include "pod_view.hpp"
#include "scene_visibility.hpp"
#include "tracks.hpp"
#include "track_effects.hpp"
#include "track_events.hpp"
#include "physics.hpp"
#include "collision.hpp"
#include "flame_scenery.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 2 || argc > 3)
            throw std::runtime_error("track_render_probe <data directory> [mirror]");
        const bool lightPreview = argc == 3 && std::string(argv[2]) == "lighting";
        const bool mirror = argc == 3 && std::string(argv[2]) == "mirror";
        const bool scrolling = argc == 3 && std::string(argv[2]) == "scroll";
        const bool scenery = argc == 3 && std::string(argv[2]) == "scenery";
        const bool obstacles = argc == 3 && std::string(argv[2]) == "obstacles";
        const bool skyPreview = argc == 3 && std::string(argv[2]).find("sky-") == 0;
        const bool flamePreview = argc == 3 && std::string(argv[2]).find("flames-") == 0;
        const bool visibilityPreview = argc == 3 && std::string(argv[2]).find("visibility-") == 0;
        const bool environmentPreview = argc == 3 && std::string(argv[2]).find("environment-") == 0;
        const bool profile = argc == 3 && std::string(argv[2]).find("profile-") == 0;
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr))
            throw std::runtime_error("EGL init failed");
        const EGLint attrs[] = {EGL_RENDERABLE_TYPE,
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
            throw std::runtime_error("No GLES config");
        constexpr int size = 1536;
        const EGLint dimensions[] = {EGL_WIDTH, size, EGL_HEIGHT, size, EGL_NONE},
                     version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLSurface surface = eglCreatePbufferSurface(display, config, dimensions);
        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("GLES failed");
        auto track = scrolling ? loadTrack(argv[1], 129, 50) : loadTrack(argv[1]);
        if (skyPreview || flamePreview || visibilityPreview || environmentPreview || profile) {
            const unsigned model = unsigned(std::stoul(
                std::string(argv[2]).substr(profile ? 8 : environmentPreview ? 12 : visibilityPreview ? 11 : flamePreview ? 7 : 4)));
            const TrackEntry *entry = nullptr;
            for (const auto &candidate : trackCatalog)
                if (candidate.model == model)
                    entry = &candidate;
            if (!entry)
                throw std::runtime_error("Unknown sky course");
            track = loadTrack(argv[1], model, entry->spline);
        }
        std::vector<GpuMesh> originalMeshes;
        if (mirror) {
            for (auto m : track.meshes) {
                // Match triangle interpolation order for byte comparison. The
                // core test separately checks the mirror's winding reversal.
                for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
                    std::swap(m.indices[i + 1], m.indices[i + 2]);
                originalMeshes.push_back(upload(m));
            }
            mirrorTrack(track);
        }
        if (track.spline.empty())
            throw std::runtime_error("No course viewpoints");
        std::vector<GpuMesh> meshes;
        std::vector<GLuint> textures;
        for (const auto &m : track.meshes) {
            for (const auto &v : m.vertices)
                if (length(v.p - m.center) > m.radius + .001f)
                    throw std::runtime_error("Track bound does not contain its geometry");
            meshes.push_back(upload(m));
        }
        for (const auto &t : track.textures)
            textures.push_back(uploadTexture(t));
        GLuint shader = program(), white = uploadTexture(Texture{});
        glUseProgram(shader);
        SceneLighting lighting;
        lighting.init(shader);
        SceneFog fog;
        fog.init(shader);
        CourseEnvironment environment;
        bool applyEnvironment = false;
        glUniform1i(glGetUniformLocation(shader, "image"), 0);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        const GLint mvp = glGetUniformLocation(shader, "mvp"),
                    translucent = glGetUniformLocation(shader, "translucent");
        glEnable(GL_DEPTH_TEST);
        glViewport(0, 0, size, size);
        Mat4 scale;
        scale.m[0] = scale.m[5] = scale.m[10] = 50;
        struct View {
            Mat4 pv;
            Vec3 position;
            Mat4 skyPV;
        };
        std::vector<View> views;
        for (unsigned n = 0; n < 12; ++n) {
            const auto &point = track.spline[n * track.spline.size() / 12];
            Vec3 direction = normalize(point.out - point.p);
            const float yaw = std::atan2(-direction.x, -direction.z) + (n % 3 - 1.f) * .8f;
            for (int eye = 0; eye < 2; ++eye) {
                Mat4 camera = Mat4::translation((point.p + Vec3{0, .035f, 0}) * 50) * Mat4::yaw(yaw) *
                              Mat4::translation({eye ? .032f : -.032f, 0, 0});
                views.push_back({projection({-.85f, .8f, .82f, -.78f}, 75000) * inverseRigid(camera) * scale,
                                 {camera.m[12] / 50, camera.m[13] / 50, camera.m[14] / 50},
                                 courseSkyView(camera, {-.85f, .8f, .82f, -.78f}, 50)});
            }
        }
        const GLint sceneUV = glGetUniformLocation(shader, "sceneUV");
        const GLint textureMirror = glGetUniformLocation(shader, "textureMirror");
        const GLint courseMode = glGetUniformLocation(shader, "courseMode"),
                    courseCutout = glGetUniformLocation(shader, "courseCutout"),
                    coursePrimitive = glGetUniformLocation(shader, "coursePrimitive");
        const GLint courseAlpha = glGetUniformLocation(shader, "courseAlpha");
        TrackEvents trackEvents;
        unsigned courseVariant = 0;
        uint32_t regionMask = 0xffffff00u;
        bool applyCourseMask = false;
        if (visibilityPreview || profile) {
            const auto model = unsigned(std::stoul(std::string(argv[2]).substr(profile ? 8 : 11)));
            for (const auto &entry : trackCatalog)
                if (entry.model == model) {
                    const auto info = readCourseRaceInfo(std::string(argv[1]) + "/SWEP1RCR.EXE",
                                                        model, entry.spline);
                    courseVariant = info.track;
                    trackEvents.prepare(track, info.planet);
                }
        }
        std::vector<size_t> transparent;
        transparent.reserve(meshes.size());
        uint64_t renderedTriangles=0;unsigned renderedTransparent=0;
        auto render = [&](const View &view, bool cull, bool skyOnly = false) {
            renderedTriangles=0;renderedTransparent=0;
            lighting.set();
            glUniform1i(glGetUniformLocation(shader, "podEffect"), 0);
            const auto atmosphere = applyEnvironment ? environment.fog() : CourseFog{};
            fog.set(atmosphere, .5f);
            const auto clear = applyEnvironment ? environment.background : Vec3{.32f, .48f, .65f};
            glClearColor(clear.x, clear.y, clear.z, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            const SceneVisibility visibility(view.pv);
            unsigned draws = 0;
            // Independent baseline: reflect original vertex coordinates in the
            // shader transform instead of editing the geometry on the CPU.
            Mat4 reflection;
            reflection.m[0] = -1;
            const bool reflectedBaseline = mirror && !cull;
            const Mat4 matrix = reflectedBaseline ? view.pv * reflection : view.pv;
            glFrontFace(GL_CCW);
            glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
            auto drawMesh = [&](size_t index) {
                const auto &m = meshes[index];
                if (m.sky && applyEnvironment && !environment.skyVisible())
                    return;
                if (!visibleAfterTrackEvents(m.visualPath, *trackEvents.flags))
                    return;
                if (applyCourseMask && !visibleCourseMesh(m.visualPath, *trackEvents.flags, courseVariant, regionMask))
                    return;
                const auto skyMatrix = reflectedBaseline ? view.skyPV * reflection : view.skyPV;
                const auto posed = (m.sky ? skyMatrix : matrix) * m.animationTransform;
                lighting.apply(m,
                               reflectedBaseline ? reflection * m.animationTransform : m.animationTransform);
                glUniformMatrix4fv(mvp, 1, GL_FALSE, posed.m);
                glUniform2fv(textureMirror, 1, m.textureMirror.data());
                glUniform1i(courseMode, m.courseMaterial.mode);
                glUniform1i(courseCutout, m.courseMaterial.cutout);
                glUniform3fv(coursePrimitive, 1, m.courseMaterial.primitive.data());
                glUniform1f(courseAlpha, m.courseMaterial.primitiveAlpha);
                if (m.visibleFaces == 3)
                    glDisable(GL_CULL_FACE);
                else {
                    glEnable(GL_CULL_FACE);
                    glCullFace(m.visibleFaces == 1 ? GL_BACK : GL_FRONT);
                }
                glUniform1i(translucent, m.translucent);
                if (!m.courseMaterial.depthTest)
                    glDisable(GL_DEPTH_TEST);
                glDepthMask(m.courseMaterial.depthWrite ? GL_TRUE : GL_FALSE);
                if (m.translucent) {
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glDepthMask(m.courseMaterial.depthWrite ? GL_TRUE : GL_FALSE);
                }
                glBindTexture(GL_TEXTURE_2D, m.texture < 0 ? white : textures.at(m.texture));
                glUniform2f(sceneUV, m.textureOffset[0], m.textureOffset[1]);
                glBindVertexArray(reflectedBaseline ? originalMeshes[index].vao : m.vao);
                glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
                glEnable(GL_DEPTH_TEST);
                glDepthMask(GL_TRUE);
                if (m.translucent) {
                    glDepthMask(GL_TRUE);
                    glDisable(GL_BLEND);
                }
                renderedTriangles+=unsigned(m.count)/3;renderedTransparent+=m.translucent;
                ++draws;
            };
            transparent.clear();
            for (size_t index = 0; index < meshes.size(); ++index)
                if (meshes[index].sky)
                    drawMesh(index);
            if (skyOnly)
                return draws;
            for (size_t index = 0; index < meshes.size(); ++index) {
                const auto &m = meshes[index];
                if (m.sky)
                    continue;
                if (length(m.center - view.position) > 1200 + m.radius ||
                    (cull && !visibility.intersects(m.center, m.radius)))
                    continue;
                if (m.translucent)
                    transparent.push_back(index);
                else
                    drawMesh(index);
            }
            std::sort(transparent.begin(), transparent.end(), [&](size_t a, size_t b) {
                const auto da = meshes[a].center - view.position, db = meshes[b].center - view.position;
                const float ad = dot(da, da), bd = dot(db, db);
                return ad == bd ? a < b : ad > bd;
            });
            for (size_t index : transparent)
                drawMesh(index);
            return draws;
        };
        std::vector<unsigned char> baseline(size * size * 4), filtered(baseline.size());
        if (profile) {
            const auto model = unsigned(std::stoul(std::string(argv[2]).substr(8)));
            CollisionWorld collision(track.collision, originalCourseCollisionMask(courseVariant));
            collision.setSceneFlags(trackEvents.flags);
            GpuFrameTimer timer;
            if (!timer.init()) throw std::runtime_error("GPU timer unavailable");
            GLint aa=0;glGetIntegerv(GL_SAMPLES,&aa);
            std::cout<<"PROFILE_CONFIG width="<<size<<" height="<<size<<" msaa="<<aa<<" frames=16 views=12 eyes=2\n";
            std::cout<<"GPU_RENDERER "<<reinterpret_cast<const char*>(glGetString(GL_RENDERER))<<'\n';
            std::cout<<"GPU_VERSION "<<reinterpret_cast<const char*>(glGetString(GL_VERSION))<<'\n';
            applyCourseMask = true;
            for (unsigned n = 0; n < 12; ++n) {
                const auto &point = track.spline[n * track.spline.size() / 12];
                const auto ground = collision.raycast(point.p + Vec3{0, .5f, 0}, {0, -1, 0}, 30);
                CourseRegionState regions;
                environment = {};
                if (ground.hit) {
                    const auto region = track.terrainRegions.find(ground.meshId);
                    if (region != track.terrainRegions.end()) regions.advance(&region->second);
                    const auto atmosphere = track.terrainEnvironment.find(ground.meshId);
                    if (atmosphere != track.terrainEnvironment.end()) environment.advance(&atmosphere->second);
                }
                environment.tick(200); // Settled independent viewpoint, not a simulated race trajectory.
                const auto direction = normalize(point.out - point.p);
                const float yaw = std::atan2(-direction.x, -direction.z) + (n % 3 - 1.f) * .8f;
                for (unsigned pass = 0; pass < 2; ++pass) {
                    applyEnvironment = bool((pass + n) % 2);
                    regionMask = applyEnvironment ? regions.mask : 0xffffff00u;
                    std::array<View, 2> pair;
                    for (unsigned eye = 0; eye < 2; ++eye) {
                        const auto camera = Mat4::translation((point.p + Vec3{0, .035f, 0}) * 50) *
                            Mat4::yaw(yaw) * Mat4::translation({eye ? .032f : -.032f, 0, 0});
                        const XrFovf fov{-.85f, .8f, .82f, -.78f};
                        pair[eye] = {projection(fov, applyEnvironment ? environment.farDistance * .5f : 75000) *
                                     inverseRigid(camera) * scale,
                                     {camera.m[12] / 50, camera.m[13] / 50, camera.m[14] / 50},
                                     courseSkyView(camera, fov, 50)};
                    }
                    for (unsigned warm = 0; warm < 4; ++warm)
                        for (const auto &view : pair) render(view, true);
                    glFinish();
                    timer.poll();
                    timer.take();
                    double submit = 0;
                    unsigned draws = 0,translucentDraws=0;uint64_t triangles=0;
                    for (unsigned frame = 0; frame < 16; ++frame) {
                        const auto start = std::chrono::steady_clock::now();
                        timer.beginFrame();
                        for (unsigned eye = 0; eye < 2; ++eye) {
                            timer.beginEye(eye);
                            const auto count = render(pair[eye], true);
                            if (!frame){draws+=count;triangles+=renderedTriangles;translucentDraws+=renderedTransparent;}
                            timer.endEye();
                            glFlush();
                        }
                        timer.endFrame();
                        submit += std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start).count();
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                    glFinish();
                    timer.poll();
                    const auto stats = timer.take();
                    if (!stats.samples || glGetError() != GL_NO_ERROR)
                        throw std::runtime_error("Profile timing/GLES failed");
                    std::cout << "PROFILE model=" << model << " view=" << n
                              << " authored=" << applyEnvironment << " surface=" << ground.meshId
                              << " ground_hit=" << ground.hit << " regions=" << regionMask << " draws=" << draws
                              << " triangles=" << triangles << " transparent_draws=" << translucentDraws
                              << " samples=" << stats.samples << " disjoint=" << stats.disjoint
                              << " skipped=" << stats.skipped << " gpu_mean_ms=" << stats.averageMs()
                              << " gpu_p95_ms=" << stats.p95Ms << " gpu_max_ms=" << stats.maximumMs << " submit_mean_ms=" << submit / 16
                              << '\n' << std::flush;
                }
            }
            timer.shutdown();
            std::cout << "PASS profile: static course, two 1536-square eyes, 12 independent settled "
                         "surface samples; excludes pods/effects/simulation/OpenXR/compositor/thermal load\n";
            return 0;
        }
        if (environmentPreview) {
            const auto triangle = std::find_if(track.collision.begin(), track.collision.end(),
                [&](const auto &t) {
                    const auto it = track.terrainEnvironment.find(t.meshId);
                    return it != track.terrainEnvironment.end() && (it->second.fogFlags & 1) &&
                           it->second.fogStart > 0;
                });
            if (triangle == track.collision.end()) throw std::runtime_error("No authored fog surface");
            environment.advance(&track.terrainEnvironment.at(triangle->meshId));
            environment.tick(200);
            const Vec3 position = (triangle->a + triangle->b + triangle->c) * (1.f / 3) + Vec3{0, .06f, 0};
            const auto route = std::min_element(track.spline.begin(), track.spline.end(),
                [&](const auto &a, const auto &b) { return length(a.p-position) < length(b.p-position); });
            const auto direction = normalize(route->out - route->p);
            const auto camera = Mat4::translation(position * 50) *
                                Mat4::yaw(std::atan2(-direction.x, -direction.z));
            const XrFovf fov{-.7f, .7f, .7f, -.7f};
            View view{projection(fov, environment.farDistance * .5f) * inverseRigid(camera) * scale,
                      position, courseSkyView(camera, fov, 50)};
            std::vector<uint8_t> pixels(size * size * 4), before;
            unsigned differences = 0;
            for (bool enabled : {false, true}) {
                applyEnvironment = enabled;
                render(view, true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                if (!enabled) before = pixels;
                else
                    for (size_t p = 0; p < pixels.size(); p += 4)
                        differences += pixels[p] != before[p] || pixels[p+1] != before[p+1] ||
                                       pixels[p+2] != before[p+2];
                std::ofstream out(std::string(argv[1]) + "/" + argv[2] +
                                  (enabled ? "-after.ppm" : "-before.ppm"), std::ios::binary);
                out << "P6\n" << size << ' ' << size << "\n255\n";
                for (int y = size - 1; y >= 0; --y)
                    for (int x = 0; x < size; ++x)
                        out.write(reinterpret_cast<const char *>(pixels.data() + (y * size + x) * 4), 3);
            }
            if (!differences || glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Environment preview did not render a valid change");
            const auto range = environment.fog();
            std::cout << "PASS " << argv[2] << " surface=" << triangle->meshId
                      << " fog=" << range.start << ".." << range.end
                      << " sky=" << environment.skyVisible() << " changed_pixels=" << differences << '\n';
            return 0;
        }
        if (visibilityPreview) {
            unsigned largestDifference = 0, best = 0, checked = 0;
            for (unsigned v = 0; v < views.size(); v += 2) {
                applyCourseMask = false;
                render(views[v], true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
                applyCourseMask = true;
                render(views[v], true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
                unsigned changed = 0;
                for (size_t p = 0; p < baseline.size(); p += 4)
                    changed += baseline[p] != filtered[p] || baseline[p + 1] != filtered[p + 1] ||
                               baseline[p + 2] != filtered[p + 2];
                if (changed > largestDifference) {
                    largestDifference = changed;
                    best = v;
                }
                // Course masks and frustum culling must compose without missing pixels.
                render(views[v], false);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
                if (baseline != filtered)
                    throw std::runtime_error("Visibility/frustum composition differs");
                ++checked;
            }
            for (unsigned state = 0; state < 2; ++state) {
                applyCourseMask = state != 0;
                render(views[best], true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
                std::ofstream out(std::string(argv[1]) + "/" + argv[2] +
                                      (state ? "-after.ppm" : "-before.ppm"), std::ios::binary);
                out << "P6\n" << size << ' ' << size << "\n255\n";
                for (int y = size - 1; y >= 0; --y)
                    for (int x = 0; x < size; ++x)
                        out.write(reinterpret_cast<const char *>(filtered.data() + (y * size + x) * 4), 3);
            }
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Course visibility GL error");
            std::cout << "PASS " << argv[2] << " variant=" << courseVariant << " views=" << checked
                      << " largest_changed_pixels=" << largestDifference << " capture_view=" << best << '\n';
            return 0;
        }
        if (flamePreview) {
            const auto model=unsigned(std::stoul(std::string(argv[2]).substr(7)));
            const TrackEntry *entry=nullptr;
            for(const auto &candidate:trackCatalog)if(candidate.model==model)entry=&candidate;
            if(!entry)throw std::runtime_error("Missing flame course");
            const auto info=readCourseRaceInfo(std::string(argv[1])+"/SWEP1RCR.EXE",model,entry->spline);
            auto flames=loadFlameScenery(argv[1],info.planet,track,false);
            if(flames.instances.empty())throw std::runtime_error("Course has no flame scenery");
            trackEvents.prepare(track,info.planet);
            const auto &first=flames.instances.front();
            const auto &geometry=flames.asset.geometry;
            const auto center=first.world.point(geometry.meshes.front().center);
            const float radius=std::max(.1f,geometry.meshes.front().radius*first.stretch);
            const Vec3 facing=normalize(Vec3{first.world.m[8],first.world.m[9],first.world.m[10]});
            const auto eye=center+facing*(radius*3)+Vec3{0,radius*.3f,0};
            const auto forward=normalize(center-eye),right=normalize(cross(forward,{0,1,0})),
                       up=cross(right,forward);
            Mat4 camera=Mat4::translation(eye*50);
            const Vec3 axes[]{right,up,forward*-1};
            for(unsigned i=0;i<3;++i) {
                camera.m[i*4]=axes[i].x;camera.m[i*4+1]=axes[i].y;camera.m[i*4+2]=axes[i].z;
            }
            View view{projection({-.65f,.65f,.65f,-.65f},75000)*inverseRigid(camera)*scale,
                      eye,courseSkyView(camera,{-.65f,.65f,.65f,-.65f},50)};
            render(view,true);
            std::vector<uint8_t> empty(size*size*4),previous(empty.size());
            glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,empty.data());
            const auto begin=meshes.size(),textureBegin=textures.size();
            for(const auto &texture:geometry.textures)textures.push_back(uploadTexture(texture));
            std::vector<GpuMesh> shared;
            for(const auto &mesh:geometry.meshes)shared.push_back(upload(mesh));
            for(const auto &instance:flames.instances)
                for(const auto &source:shared) {
                    auto mesh=source;
                    mesh.center=instance.world.point(source.center);
                    mesh.radius*=instance.stretch;
                    mesh.animationTransform=instance.world;
                    meshes.push_back(mesh);
                }
            unsigned animated=0;
            for(unsigned frame=0;frame<2;++frame) {
                updateEnergyBinderAnimation(flames.asset,frame?.16:0);
                for(size_t i=begin;i<meshes.size();++i) {
                    const auto &source=geometry.meshes[(i-begin)%geometry.meshes.size()];
                    meshes[i].texture=source.texture<0?-1:int(textureBegin)+source.texture;
                    meshes[i].textureMirror=source.textureMirror;
                }
                render(view,true);
                glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,baseline.data());
                unsigned visible=0;
                for(size_t i=0;i<baseline.size();i+=4) {
                    visible+=baseline[i]!=empty[i]||baseline[i+1]!=empty[i+1]||baseline[i+2]!=empty[i+2];
                    if(frame) animated+=baseline[i]!=previous[i]||baseline[i+1]!=previous[i+1]||
                                        baseline[i+2]!=previous[i+2];
                }
                if(visible<100)throw std::runtime_error("Flame scene capture is occluded");
                previous=baseline;
                std::ofstream out(std::string(argv[1])+"/flames-"+std::to_string(model)+"-"+
                                  std::to_string(frame)+".ppm",std::ios::binary);
                out<<"P6\n"<<size<<' '<<size<<"\n255\n";
                for(int y=size-1;y>=0;--y)
                    for(int x=0;x<size;++x)
                        out.write(reinterpret_cast<const char*>(baseline.data()+(y*size+x)*4),3);
            }
            if(animated<100||glGetError()!=GL_NO_ERROR)throw std::runtime_error("Flame frames did not animate");
            std::cout<<"PASS flame scenery course="<<model<<" instances="<<flames.instances.size()
                     <<" shared textures="<<geometry.textures.size()<<" changed_pixels="<<animated<<'\n';
            return 0;
        }
        if (obstacles) {
            const auto info = readCourseRaceInfo(std::string(argv[1]) + "/SWEP1RCR.EXE", 115, 74);
            TrackObstacleEffects effects;
            effects.assets = loadObstacleEffects(argv[1], info.planet, track, false);
            trackEvents.prepare(track);
            trackEvents.breakEffect = [&](const TrackTrigger &trigger, const TrackTriggerActor &actor) {
                effects.start(trigger, actor);
            };
            const TrackTrigger *chosen = nullptr;
            uint32_t boundMesh = 0;
            for (const auto &[mesh, head] : track.meshTriggerHeads)
                for (auto p = head; p; p = track.triggers.at(p).next) {
                    const auto &candidate = track.triggers.at(p);
                    if (breakableTrackTrigger(candidate.type) && candidate.type != 102 &&
                        (!chosen || candidate.source < chosen->source)) {
                        chosen = &candidate;
                        boundMesh = mesh;
                    }
                }
            if (!chosen) throw std::runtime_error("No preview obstacle");
            const auto center = chosen->center;
            TrackTriggerActor actor{&effects, center - Vec3{0,0,20}, {0,1,0}, 0x20};
            const auto eye = gameToVR(center + Vec3{60,-100,70});
            const auto forward = normalize(gameToVR(center) - eye);
            const auto right = normalize(cross(forward, {0,1,0})), up = cross(right, forward);
            Mat4 camera = Mat4::translation(eye * 50);
            const Vec3 axes[] = {right, up, forward * -1};
            for (unsigned i = 0; i < 3; ++i) {
                camera.m[i*4] = axes[i].x;
                camera.m[i*4+1] = axes[i].y;
                camera.m[i*4+2] = axes[i].z;
            }
            View view{projection({-.65f,.65f,.65f,-.65f},75000)*inverseRigid(camera)*scale,
                      eye,courseSkyView(camera,{-.65f,.65f,.65f,-.65f},50)};
            const auto courseCount = meshes.size();
            std::array<size_t,2> starts{}, textureStarts{};
            for (unsigned slot = 0; slot < 2; ++slot) {
                starts[slot] = meshes.size();
                textureStarts[slot] = textures.size();
                for (const auto &texture : effects.assets[slot].textures)
                    textures.push_back(uploadTexture(texture));
                for (const auto &source : effects.assets[slot].meshes) {
                    auto gpu = upload(source);
                    gpu.visualPath.reset(); // Source IDs belong to a different model.
                    if (gpu.texture >= 0) gpu.texture += int(textureStarts[slot]);
                    gpu.count = 0;
                    meshes.push_back(gpu);
                }
            }
            std::array<unsigned,4> changed{};
            double time = 0;
            for (unsigned frame = 0; frame < 4; ++frame) {
                if (frame == 1)
                    trackEvents.process(track,boundMesh,center,center,200,true,0,{},actor);
                const double end = frame == 0 ? 0 : frame == 1 ? .1 : frame == 2 ? .7 : 4;
                while (time < end - 1e-8) {
                    effects.animate(1.0/120);
                    effects.tick(1.0/120);
                    time += 1.0/120;
                }
                effects.place([&](const void *,TrackTriggerActor &out) {out=actor;return true;});
                for (unsigned slot = 0; slot < 2; ++slot) {
                    const auto &asset = effects.assets[slot];
                    const auto placement = gameTransformToVR(effects.slots[slot].placement);
                    for (unsigned i = 0; i < asset.meshes.size(); ++i) {
                        const auto &source = asset.meshes[i];
                        auto &gpu = meshes[starts[slot]+i];
                        setAnimatedMeshTransform(gpu,source,asset.animatedWorldTransforms);
                        gpu.center = placement.point(gpu.center);
                        gpu.animationTransform = placement * gpu.animationTransform;
                        gpu.textureOffset = source.textureOffset;
                        gpu.count = effects.slots[slot].visible ? GLsizei(source.indices.size()) : 0;
                        if (source.sourceShader == asset.meshes.front().sourceShader)
                            gpu.courseMaterial.primitiveAlpha = effects.slots[slot].alpha;
                    }
                }
                render(view,true);
                glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,baseline.data());
                std::ofstream out(std::string(argv[1])+"/obstacle-"+std::to_string(frame)+".ppm",std::ios::binary);
                out<<"P6\n"<<size<<' '<<size<<"\n255\n";
                for (int y=size-1;y>=0;--y)
                    for (int x=0;x<size;++x)
                        out.write(reinterpret_cast<const char*>(baseline.data()+(y*size+x)*4),3);
                std::vector<GLsizei> counts;
                for (size_t i=courseCount;i<meshes.size();++i) {
                    counts.push_back(meshes[i].count);
                    meshes[i].count=0;
                }
                render(view,true);
                glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,filtered.data());
                for (size_t i=0;i<baseline.size();i+=4)
                    changed[frame] += baseline[i]!=filtered[i] || baseline[i+1]!=filtered[i+1] ||
                                      baseline[i+2]!=filtered[i+2];
                for (size_t i=courseCount;i<meshes.size();++i)
                    meshes[i].count=counts[i-courseCount];
            }
            if (changed[0] || changed[3] || changed[1]<20 || changed[2]<20 ||
                !trackEvents.disabled.count(chosen->source) || glGetError()!=GL_NO_ERROR)
                throw std::runtime_error("Obstacle render lifecycle failure: "+std::to_string(changed[1])+
                                         "/"+std::to_string(changed[2])+"/"+std::to_string(changed[3]));
            std::cout<<"PASS Boonta obstacle type="<<chosen->type<<" source="<<chosen->source
                     <<" render pixels before/burst/fade/expired="<<changed[0]<<'/'<<changed[1]<<'/'
                     <<changed[2]<<'/'<<changed[3]<<'\n';
            return 0;
        }
        if (lightPreview) {
            auto pod = loadPodModel(argv[1], 2, true);
            const auto offsets = readPodVisualOffsets(std::string(argv[1]) + "/SWEP1RCR.EXE", 0);
            const Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit};
            const Vec3 locations[] = {offsets.rightEngine, {-offsets.rightEngine.x, offsets.rightEngine.y, offsets.rightEngine.z}, offsets.cockpit};
            std::array<std::vector<GpuMesh>, 3> podMeshes;
            std::array<std::vector<GLuint>, 3> podTextures;
            for (unsigned p = 0; p < 3; ++p) {
                for (const auto &m : parts[p]->meshes)
                    podMeshes[p].push_back(upload(m));
                for (const auto &t : parts[p]->textures)
                    podTextures[p].push_back(uploadTexture(t));
            }
            std::vector<const CollisionTriangle *> candidates;
            for (const auto &triangle : track.collision) {
                const auto found = track.terrainLights.find(triangle.meshId);
                if (found != track.terrainLights.end() && found->second.light.flags &&
                    std::abs(normalize(cross(triangle.b - triangle.a, triangle.c - triangle.a)).y) > .9f)
                    candidates.push_back(&triangle);
            }
            std::sort(candidates.begin(), candidates.end(), [&](auto a, auto b) {
                return length((a->a + a->b + a->c) * (1.f / 3) - track.spline[0].p) <
                       length((b->a + b->b + b->c) * (1.f / 3) - track.spline[0].p);
            });
            unsigned captures = 0, changedPixels = 0;
            std::vector<uint32_t> used;
            for (const auto *triangle : candidates) {
                const auto &binding = track.terrainLights.at(triangle->meshId);
                if (std::find(used.begin(), used.end(), binding.source) != used.end())
                    continue;
                used.push_back(binding.source);
                const Vec3 position =
                    vrToGame((triangle->a + triangle->b + triangle->c) * (1.f / 3)) + Vec3{0, 0, 20};
                const auto nearest = std::min_element(
                    track.spline.begin(), track.spline.end(), [&](const auto &a, const auto &b) {
                        return length(vrToGame(a.p) - position) < length(vrToGame(b.p) - position);
                    });
                const Mat4 body =
                    podBodyPose(position, vrDirectionToGame(normalize(nearest->out - nearest->p)), {0, 0, 1});
                const Vec3 eye = body.point({.035f, .045f, .07f}), target = body.point({0, .005f, -.012f});
                const auto forward = normalize(target - eye), right = normalize(cross(forward, {0, 1, 0})),
                           up = cross(right, forward);
                Mat4 camera = Mat4::translation(eye * 50);
                const Vec3 axes[] = {right, up, forward * -1};
                for (unsigned c = 0; c < 3; ++c) {
                    camera.m[c * 4] = axes[c].x;
                    camera.m[c * 4 + 1] = axes[c].y;
                    camera.m[c * 4 + 2] = axes[c].z;
                }
                View view{projection({-.65f, .65f, .65f, -.65f}, 75000) * inverseRigid(camera) * scale, eye,
                          courseSkyView(camera, {-.65f, .65f, .65f, -.65f}, 50)};
                TerrainLightingState state;
                const auto light = advanceTerrainLight(state, &binding, position, 1. / 120);
                auto drawPod = [&](const RenderLight &light) {
                    lighting.set(light);
                    glUniform1i(courseMode, 0);
                    glUniform1i(courseCutout, 0);
                    glUniform2f(sceneUV, 0, 0);
                    for (bool glass : {false, true})
                        for (unsigned p = 0; p < 3; ++p) {
                            const Mat4 world = body * Mat4::translation(gameToVR(locations[p]));
                            const Mat4 matrix = view.pv * world;
                            glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                            for (const auto &m : podMeshes[p]) {
                                if (m.translucent != glass)
                                    continue;
                                lighting.apply(m, world);
                                glUniform1i(glGetUniformLocation(shader, "podEffect"),
                                            m.effect.part >= 0 ? 1 : 0);
                                glUniform1f(glGetUniformLocation(shader, "effectAlpha"), m.effect.alpha);
                                glUniform2f(
                                    glGetUniformLocation(shader, "effectUV"),
                                    m.effect.part >= 0 ? -float(m.effect.offset[0]) / m.effect.resolution[0]
                                                       : 0,
                                    m.effect.part >= 0 ? -float(m.effect.offset[1]) / m.effect.resolution[1]
                                                       : 0);
                                glUniform2fv(textureMirror, 1, m.textureMirror.data());
                                glUniform1i(translucent, glass);
                                if (m.visibleFaces == 3)
                                    glDisable(GL_CULL_FACE);
                                else {
                                    glEnable(GL_CULL_FACE);
                                    glCullFace(m.visibleFaces == 1 ? GL_BACK : GL_FRONT);
                                }
                                if (glass) {
                                    glEnable(GL_BLEND);
                                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                                    glDepthMask(GL_FALSE);
                                }
                                glBindTexture(GL_TEXTURE_2D,
                                              m.texture < 0 ? white : podTextures[p].at(m.texture));
                                glBindVertexArray(m.vao);
                                glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr);
                                glDepthMask(GL_TRUE);
                                glDisable(GL_BLEND);
                            }
                        }
                };
                render(view, true);
                drawPod(light);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
                render(view, true);
                drawPod(RenderLight{});
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
                for (size_t i = 0; i < baseline.size(); i += 4)
                    changedPixels += baseline[i] != filtered[i] || baseline[i + 1] != filtered[i + 1] ||
                                     baseline[i + 2] != filtered[i + 2];
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Terrain lighting preview GL error");
                std::ofstream out(std::string(argv[1]) + "/lighting-course-" + std::to_string(captures) +
                                      ".ppm",
                                  std::ios::binary);
                out << "P6\n" << size << ' ' << size << "\n255\n";
                for (int y = size - 1; y >= 0; --y)
                    for (int x = 0; x < size; ++x)
                        out.write(reinterpret_cast<const char *>(baseline.data() + (y * size + x) * 4), 3);
                std::cout << "LIGHT sample=" << captures << " behavior=" << binding.source
                          << " flags=" << binding.light.flags << " ambient=" << light.ambient.x << ','
                          << light.ambient.y << ',' << light.ambient.z << '\n';
                if (++captures == 2)
                    break;
            }
            if (captures != 2 || changedPixels < 100)
                throw std::runtime_error("No visible authored terrain lighting change");
            std::cout << "PASS terrain lighting previews=" << captures << " changed_pixels=" << changedPixels
                      << '\n';
            return 0;
        }
        if (skyPreview) {
            View view = views[0];
            Mat4 camera = Mat4::yaw(.4f);
            view.skyPV = courseSkyView(camera, {-.85f, .8f, .82f, -.78f}, 50);
            const unsigned draws = render(view, true, true);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
            camera.m[12] = 5000;
            camera.m[13] = -3000;
            camera.m[14] = 12000;
            view.skyPV = courseSkyView(camera, {-.85f, .8f, .82f, -.78f}, 50);
            render(view, true, true);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
            if (baseline != filtered || !draws)
                throw std::runtime_error("Sky translated with the viewer");
            unsigned painted = 0;
            for (size_t i = 0; i < baseline.size(); i += 4)
                painted += baseline[i] != 82 || baseline[i + 1] != 122 || baseline[i + 2] != 166;
            if (painted < size * size / 2 || glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Incomplete sky render");
            render(views[0], true);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
            std::ofstream out(std::string(argv[1]) + "/" + argv[2] + ".ppm", std::ios::binary);
            out << "P6\n" << size << ' ' << size << "\n255\n";
            for (int y = size - 1; y >= 0; --y)
                for (int x = 0; x < size; ++x)
                    out.write(reinterpret_cast<const char *>(filtered.data() + (y * size + x) * 4), 3);
            std::cout << "PASS " << argv[2] << ": layers=" << draws << " sky_pixels=" << painted
                      << " translation_difference=0\n";
            return 0;
        }
        if (scrolling || scenery) {
            updateTrackTransformAnimations(track, 0);
            const auto beforeTransforms = track.animatedWorldTransforms;
            if (scenery)
                updateTrackTransformAnimations(track, 12.5);
            if (scenery) {
                // Course spline cameras can miss small flying scenery. Add fixed
                // observer views near its time-zero position, never chase the animation.
                unsigned added = 0;
                for (const auto &mesh : track.meshes) {
                    if (mesh.transformNode < 0 || added >= 8)
                        continue;
                    const auto matrix =
                        gameTransformToVR(beforeTransforms.at(mesh.transformNode) * mesh.inverseBind);
                    const Vec3 center = matrix.point(mesh.center);
                    for (int side : {-1, 1}) {
                        const Vec3 eye =
                            center + Vec3{0, mesh.radius * .2f, side * std::max(mesh.radius * 4, .1f)};
                        const Mat4 camera =
                            Mat4::translation(eye * 50) * Mat4::yaw(side < 0 ? 3.14159265f : 0);
                        views.push_back(
                            {projection({-.85f, .8f, .82f, -.78f}, 75000) * inverseRigid(camera) * scale, eye,
                             courseSkyView(camera, {-.85f, .8f, .82f, -.78f}, 50)});
                    }
                    ++added;
                }
            }
            updateTrackTextureAnimations(track, 0);
            std::vector<std::array<float, 2>> before;
            for (const auto &mesh : track.meshes)
                before.push_back(mesh.textureOffset);
            if (scrolling)
                updateTrackTextureAnimations(track, .375);
            std::vector<unsigned char> bestBefore, bestAfter;
            size_t mostChanged = 0;
            unsigned bestView = 0;
            std::vector<unsigned char> unfiltered(baseline.size());
            auto poseMeshes = [&](const std::vector<Mat4> &transforms) {
                if (!scenery)
                    return;
                for (unsigned i = 0; i < meshes.size(); ++i) {
                    const auto &source = track.meshes[i];
                    if (source.transformNode < 0)
                        continue;
                    setCourseMeshTransform(meshes[i], source, transforms.at(source.transformNode));
                    for (const auto &vertex : source.vertices)
                        if (length(meshes[i].animationTransform.point(vertex.p) - meshes[i].center) >
                            meshes[i].radius + .001f)
                            throw std::runtime_error("Animated render bound missed a vertex");
                }
            };
            for (unsigned v = 0; v < views.size(); ++v) {
                for (size_t i = 0; i < meshes.size(); ++i)
                    meshes[i].textureOffset = before[i];
                poseMeshes(beforeTransforms);
                render(views[v], true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
                for (size_t i = 0; i < meshes.size(); ++i)
                    meshes[i].textureOffset = track.meshes[i].textureOffset;
                poseMeshes(track.animatedWorldTransforms);
                render(views[v], true);
                glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
                if (scenery) {
                    render(views[v], false);
                    glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, unfiltered.data());
                    if (unfiltered != filtered)
                        throw std::runtime_error("Animated culling image mismatch");
                }
                size_t changed = 0;
                for (size_t i = 0; i < baseline.size(); i += 4)
                    changed += baseline[i] != filtered[i] || baseline[i + 1] != filtered[i + 1] ||
                               baseline[i + 2] != filtered[i + 2];
                if (changed > mostChanged) {
                    mostChanged = changed;
                    bestView = v;
                    bestBefore = baseline;
                    bestAfter = filtered;
                }
            }
            if (mostChanged < 100 || glGetError() != GL_NO_ERROR)
                throw std::runtime_error("No visible animation or GLES error; changed_pixels=" +
                                         std::to_string(mostChanged));
            for (int frame = 0; frame < 2; ++frame) {
                const auto &pixels = frame ? bestAfter : bestBefore;
                std::ofstream out(std::string(argv[1]) + (scenery ? "/scenery-" : "/scroll-") +
                                      std::to_string(frame) + ".ppm",
                                  std::ios::binary);
                out << "P6\n" << size << ' ' << size << "\n255\n";
                for (int y = size - 1; y >= 0; --y)
                    for (int x = 0; x < size; ++x)
                        out.write(reinterpret_cast<const char *>(pixels.data() + (y * size + x) * 4), 3);
                if (!out)
                    throw std::runtime_error("Scroll preview write failed");
            }
            std::cout << (scenery ? "PASS Boonta animated scenery/culling"
                                  : "PASS Inferno GPU texture scroll")
                      << ": changed_pixels=" << mostChanged << " view=" << bestView
                      << " elapsed_seconds=" << (scenery ? 12.5 : .375) << '\n';
            return 0;
        }
        uint64_t originalDraws = 0, filteredDraws = 0, differingBytes = 0, renderedPixels = 0;
        for (const auto &view : views) {
            originalDraws += render(view, false);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, baseline.data());
            filteredDraws += render(view, true);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, filtered.data());
            for (size_t i = 0; i < baseline.size(); ++i)
                differingBytes += baseline[i] != filtered[i];
            for (size_t i = 0; i < baseline.size(); i += 4)
                renderedPixels += baseline[i] != 82 || baseline[i + 1] != 122 || baseline[i + 2] != 166;
        }
        if (differingBytes || !renderedPixels || filteredDraws >= originalDraws)
            throw std::runtime_error("Culling image/bound comparison failed: differing bytes=" +
                                     std::to_string(differingBytes));
        GpuFrameTimer timer;
        if (!timer.init())
            throw std::runtime_error("GPU timer unavailable");
        // Alternate the variants to reduce warm-up/frequency bias. These short
        // offscreen samples still do not measure sustained VR/compositor load.
        for (int pass = 0; pass < 4; ++pass) {
            const bool cull = pass % 2;
            double submitMs = 0;
            for (unsigned frame = 0; frame < 48; ++frame) {
                auto start = std::chrono::steady_clock::now();
                timer.beginFrame();
                for (unsigned eye = 0; eye < 2; ++eye) {
                    timer.beginEye(eye);
                    render(views[(frame % 12) * 2 + eye], cull);
                    timer.endEye();
                    glFlush();
                }
                timer.endFrame();
                submitMs +=
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                        .count();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            glFinish();
            timer.poll();
            const auto stats = timer.take();
            if (!stats.samples || glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Timing/GLES failed");
            std::cout << "TIMING culled=" << cull << " samples=" << stats.samples
                      << " disjoint=" << stats.disjoint << " gpu_mean_ms=" << stats.averageMs()
                      << " gpu_p95_ms=" << stats.p95Ms << " submit_mean_ms=" << submitMs / 48 << '\n';
        }
        timer.shutdown();
        std::cout << "PASS Boonta: mirrored=" << mirror << " eye_views=" << views.size()
                  << " differing_bytes=" << differingBytes << " original_draws=" << originalDraws
                  << " filtered_draws=" << filteredDraws << " rendered_pixels=" << renderedPixels << '\n';
        std::cout << "Scope: static track only, two 1536-square eyes; excludes "
                     "pods/effects/OpenXR/compositor/thermal soak\n";
        for (auto &m : meshes)
            destroy(m);
        for (auto &m : originalMeshes)
            destroy(m);
        glDeleteTextures(GLsizei(textures.size()), textures.data());
        glDeleteTextures(1, &white);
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
