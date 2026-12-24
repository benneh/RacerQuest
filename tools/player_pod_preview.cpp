// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dashboard.hpp"
#include "energy_binder.hpp"
#include "engine_plume.hpp"
#include "fireball.hpp"
#include "gl_scene.hpp"
#include "player_cockpit.hpp"
#include "player_pod_motion.hpp"
#include "pod_cables.hpp"
#include "pod_exhaust.hpp"
#include "pod_steering.hpp"
#include "pod_view.hpp"
#include "racer_data.hpp"
#include "smoke.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 4 || argc > 6)
            throw std::runtime_error(
                "player_pod_preview assets executable output-prefix [stable|original|neutral] [first-view]");
        const bool animated = argc >= 5 && std::string(argv[4]) != "neutral";
        const int firstView = argc == 6 ? std::stoi(argv[5]) : 0;
        if (firstView < 0 || firstView >= 23)
            throw std::runtime_error("Invalid preview view");
        const bool stable = !animated || std::string(argv[4]) != "original";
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
        const int cell = 320, width = cell * 6, height = cell * 4;
        EGLint pbuffer[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
        EGLSurface surface = eglCreatePbufferSurface(display, config, pbuffer);
        EGLint contextAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("Offscreen GLES3 context failed");

        auto models = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        auto textureBlock = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        auto binder = parseEnergyBinderAsset(models.asset(146, 2, 1), textureBlock);
        const auto smokeAsset = parseSmokeAsset(models.asset(147, 2, 1), textureBlock);
        updateEnergyBinderAnimation(binder, 0);
        std::array<std::array<EnergyBinderPose, 2>, 23> binderPoses;
        std::vector<PodModel> pods;
        std::vector<OpponentModel> opponents;
        std::vector<std::array<Vec3, 5>> offsets;
        std::vector<PlayerPodCables> cables;
        std::vector<PlayerPodMotion> motion;
        for (unsigned i = 0; i < 23; ++i) {
            auto ids = readPodModelIds(argv[2], i);
            auto model =
                mergeAlternateModel(models.asset(ids.detailed, 2, 1), models.asset(ids.alternate, 2, 1),
                                    models.asset(ids.alternate, 2, 0));
            pods.push_back(parsePodModel(model, textureBlock));
            opponents.push_back(parseOpponentModel(models.asset(ids.opponent, 2, 1), textureBlock));
            offsets.push_back(readPodAssemblyOffsets(argv[2], i));
            cables.push_back(preparePlayerPodCables(argv[2], i, pods.back()));
            motion.push_back(preparePlayerPodMotion(argv[2], i, pods.back()));
            std::array<Mat4, 5> partPoses;
            for (unsigned p = 0; p < 5; ++p)
                partPoses[p] = Mat4::translation(offsets.back()[p]);
            const auto endpoints =
                energyBinderEndpoints(readEnergyBinderAttachment(argv[2], i), partPoses, i == 19);
            for (unsigned beam = 0; beam < (i == 19 ? 2u : 1u); ++beam) {
                float clock = 1000;
                if (i != 14)
                    updateOriginalEnergyBinder(binderPoses[i][beam], clock, 0, 2, endpoints[beam][0],
                                               endpoints[beam][1]);
            }
        }
        auto seatedPods = pods;
        std::vector<Mesh> instruments;
        for (unsigned i = 0; i < 23; ++i)
            instruments.push_back(preparePlayerCockpit(seatedPods[i], i));
        DashboardState state;
        state.speed = 426;
        state.maximumSpeed = 490;
        state.heat = .6f;
        state.boostStage = 2;
        const GLuint instrumentTexture = uploadTexture(renderDashboard(state));
        GLuint shader = program(), white = uploadTexture(Texture{});
        std::vector<GLuint> binderTextures;
        for (const auto &texture : binder.geometry.textures)
            binderTextures.push_back(uploadTexture(texture));
        std::array<GpuMesh, 3> binderMeshes;
        for (unsigned m = 0; m < 3; ++m)
            binderMeshes[m] = upload(binder.geometry.meshes[m]);
        glUseProgram(shader);
        SceneLighting lighting;
        lighting.init(shader);
        glUniform1i(glGetUniformLocation(shader, "image"), 0);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        GLint mvp = glGetUniformLocation(shader, "mvp");
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        // Views 0-2: pilot; 3-4: cockpit; 5: complete player pod; 6: opponent reference.
        // View22 is an explicit-only neutral, unobstructed look into every cockpit.
        for (int lod = firstView; lod < (firstView == 22 ? 23 : 22); ++lod) {
            updateEnergyBinderAnimation(binder, .08);
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, width, height);
            glClearColor(.16f, .20f, .26f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            for (unsigned pilot = 0; pilot < 23; ++pilot) {
                cables[pilot].update(lod == 10 ? -120 : lod == 11 ? 120 : 0);
                const bool moving = lod != 22 && animated && (lod == 5 || lod >= 8);
                PodSteeringState steering;
                PodSteeringPose steeringPose;
                PodExhaustState exhaust;
                OriginalRandom exhaustRandom;
                std::vector<PodExhaustPose> exhaustFrames;
                if (moving) {
                    auto &animation = motion[pilot];
                    animation.initialized = false;
                    PodPoseInput input;
                    input.motion.flags0 = 0x22;
                    input.motion.speed = 400;
                    input.motion.pitch = -.6f;
                    const float side = lod == 10 ? -1.f : 1.f;
                    input.motion.bank = side * 25;
                    input.groundHeight = -2;
                    for (unsigned frame = 0; frame < 120; ++frame) {
                        const float t = (frame + 1) / 120.f;
                        input.body = originalPodPartRotation(Mat4{}, side * (1 - t) * 40, {0, 0, 1});
                        animation.update(input, 1. / 120);
                        PodSteeringInput steeringInput;
                        steeringInput.pilot = pilot;
                        steeringInput.flags0 = 0x22;
                        steeringInput.speed = 400;
                        steeringInput.turnRate = side * 120;
                        mergePodSteeringPose(steeringPose,
                                             updateOriginalPodSteering(steering, steeringInput, 1. / 120));
                        PodExhaustInput effectInput;
                        effectInput.pilot = pilot;
                        effectInput.flags0 = lod == 11 ? 0x800022 : 0x22;
                        effectInput.throttle = 1;
                        effectInput.time = t;
                        exhaustFrames.push_back(
                            updateOriginalPodExhaust(exhaust, effectInput, exhaustRandom));
                        mergePodExhaustTransforms(steeringPose, exhaustFrames.back());
                    }
                    animation.present(input.body, stable);
                    cables[pilot].update(side * 120, animation.parts);
                    const auto endpoints = energyBinderEndpoints(readEnergyBinderAttachment(argv[2], pilot),
                                                                 animation.parts, pilot == 19);
                    for (unsigned beam = 0; beam < (pilot == 19 ? 2u : 1u); ++beam) {
                        float clock = 1000;
                        if (pilot != 14)
                            updateOriginalEnergyBinder(binderPoses[pilot][beam], clock, 0, 2,
                                                       endpoints[beam][0], endpoints[beam][1]);
                    }
                }
                auto &pod = lod >= 8 ? seatedPods[pilot] : pods[lod == 7 ? 6 : pilot];
                auto plumeAssets = pod.plumes;
                EnginePlumePose plumePose;
                SmokePool smokePool;
                std::array<SmokeHandle, 2> damageSmoke;
                std::array<std::array<SmokeParticle, 5>, SmokePool::capacity> smokeParticles;
                std::array<std::array<PodEffectMaterial, 5>, SmokePool::capacity> smokeMaterials;
                if (moving && lod >= 14) {
                    DamageSmokeInput input;
                    input.pilot = pilot;
                    input.engines = {motion[pilot].parts[0], motion[pilot].parts[1]};
                    input.status[0] = input.status[3] = 8;
                    for (auto &side : smokeMaterials)
                        for (auto &material : side)
                            material = smokeAsset.meshes[0].effect;
                    if (lod >= 16)
                        spawnOriginalExplosionSmoke(smokePool, input.engines[0].point({}));
                    const unsigned frames = lod == 16 ? 12 : lod == 17 ? 78 : lod == 18 ? 180 : 240;
                    for (unsigned frame = 0; frame < frames; ++frame) {
                        smokePool.tick(1. / 120);
                        if (lod < 16)
                            updateOriginalDamageSmoke(smokePool, damageSmoke, input);
                        for (unsigned side = 0; side < SmokePool::capacity; ++side) {
                            smokeParticles[side] = animateOriginalSmoke(smokePool.states[side], 1. / 120);
                            for (unsigned p = 0; p < 5; ++p)
                                updateSmokeMaterial(smokeMaterials[side][p], smokeParticles[side][p]);
                        }
                    }
                }
                if (moving) {
                    EnginePlumeInput input;
                    input.profile = readEnginePlumeProfile(argv[2], pilot);
                    input.engines = {motion[pilot].parts[0], motion[pilot].parts[1]};
                    input.speed = 400;
                    input.turn = lod == 10 ? -120 : 120;
                    if (lod == 10 || lod == 13)
                        input.damage = {.9f, .7f, .8f, .4f, .2f, .3f};
                    plumePose = originalEnginePlume(input, 1. / 120);
                    for (unsigned side = 0; side < 2; ++side)
                        for (auto &mesh : plumeAssets[side].geometry.meshes)
                            for (unsigned frame = 0; frame < 120; ++frame)
                                updateEnginePlumeMaterial(mesh.effect, plumePose, side);
                }
                auto &part = pod.cockpit;
                Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                for (auto &m : (lod == 5 || lod == 6 || lod >= 12 ? opponents[pilot].lod[0] : part).meshes)
                    if (lod >= 3 || m.pilotPart)
                        for (auto &v : m.vertices) {
                            lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
                            hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
                        }
                if (!std::isfinite(length(hi - lo)))
                    continue; // Ark has no pilot subtree.
                Vec3 center = (lo + hi) * 25.f;
                Vec3 eye =
                    center + normalize(lod == 0   ? Vec3{0, .05f, -1}
                                       : lod == 1 ? Vec3{1, .05f, 0}
                                                  : (lod == 3 ? Vec3{.6f, 1, -.6f} : Vec3{.7f, .3f, -.8f})) *
                                 (length(hi - lo) * 50.f);
                Mat4 camera = Mat4::translation(eye);
                Vec3 forward = normalize(center - eye), right = normalize(cross(forward, {0, 1, 0})),
                     up = cross(right, forward);
                Vec3 axes[] = {right, up, forward * -1};
                for (int j = 0; j < 3; ++j) {
                    camera.m[j * 4] = axes[j].x;
                    camera.m[j * 4 + 1] = axes[j].y;
                    camera.m[j * 4 + 2] = axes[j].z;
                }
                if ((lod >= 8 && lod < 12) || lod == 15 || lod == 22) {
                    const Vec3 seat =
                        seatedViewPosition(Mat4{}, {lod == 22 ? motion[pilot].layout.cockpitOffset :
                                                               offsets[pilot][2], {}},
                                           pod.seatedEye, pod.seatLift) *
                        50.f;
                    camera = Mat4::translation(seat);
                    if (moving) {
                        const auto view =
                            playerPodView(motion[pilot], Mat4{}, pod.seatedEye, pod.seatLift, stable);
                        camera = Mat4::translation(view.position * 50.f) * Mat4::yaw(view.yaw);
                    }
                    if (lod == 9 || lod == 22) {
                        Mat4 pitch;
                        const float angle = lod == 22 ? -1.15f : -.7f;
                        pitch.m[5] = pitch.m[10] = std::cos(angle);
                        pitch.m[6] = std::sin(angle);
                        pitch.m[9] = -std::sin(angle);
                        camera = camera * pitch;
                    }
                }
                Mat4 pv = projection({-.65f, .65f, .65f, -.65f}) * inverseRigid(camera) * uniformScale(50);
                glViewport((pilot % 6) * cell, (3 - pilot / 6) * cell, cell, cell);
                glEnable(GL_SCISSOR_TEST);
                glScissor((pilot % 6) * cell, (3 - pilot / 6) * cell, cell, cell);
                auto draw = [&](const Track &renderPart, Vec3 offset, bool glass = false, int poseIndex = -1,
                                const Mat4 *worldPose = nullptr,
                                const PodSteeringPose *overridePose = nullptr) {
                    const Mat4 world =
                        (worldPose                  ? gameTransformToVR(*worldPose)
                         : moving && poseIndex >= 0 ? gameTransformToVR(motion[pilot].parts[poseIndex])
                                                    : Mat4::translation(gameToVR(offset)));
                    const Mat4 matrix = pv * world;
                    std::vector<Mat4> nodeTransforms;
                    evaluatePodSteeringNodes(renderPart.transformNodes,
                                             overridePose ? *overridePose : steeringPose, nodeTransforms);
                    std::vector<GLuint> textures;
                    for (auto &t : renderPart.textures)
                        textures.push_back(uploadTexture(t));
                    for (auto &m : renderPart.meshes) {
                        if (m.translucent != glass)
                            continue;
                        if (lod == 7 &&
                            &m != &renderPart.meshes[std::min<size_t>(pilot, renderPart.meshes.size() - 1)])
                            continue;
                        if (lod < 3 && !m.pilotPart)
                            continue;
                        auto mesh = upload(m);
                        auto effect = m.effect;
                        if (!effect.plume && !effect.smoke && !effect.debris)
                            for (const auto &frame : exhaustFrames)
                                updatePodExhaustMaterial(effect, frame);
                        glUniform1i(glGetUniformLocation(shader, "podEffect"),
                                    effect.debris  ? (effect.debrisLit ? 4 : 5)
                                    : effect.smoke ? 3
                                    : effect.plume ? 2
                                                   : int(effect.part >= 0));
                        if (effect.part >= 0 || effect.debris) {
                            glUniform3f(glGetUniformLocation(shader, "effectColour"), effect.colour.x,
                                        effect.colour.y, effect.colour.z);
                            glUniform1f(glGetUniformLocation(shader, "effectAlpha"), effect.alpha);
                            glUniform2f(glGetUniformLocation(shader, "effectUV"),
                                        -float(effect.offset[0]) / effect.resolution[0],
                                        -float(effect.offset[1]) / effect.resolution[1]);
                        }
                        const Mat4 animatedMatrix =
                            matrix * podSteeringMeshTransform(m.transformNode, m.inverseBind, nodeTransforms);
                        lighting.apply(mesh, world * podSteeringMeshTransform(m.transformNode, m.inverseBind,
                                                                              nodeTransforms));
                        glUniformMatrix4fv(mvp, 1, GL_FALSE, animatedMatrix.m);
                        glBindTexture(GL_TEXTURE_2D, m.texture >= 0 ? textures[m.texture] : white);
                        glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1,
                                     mesh.textureMirror.data());
                        glBindVertexArray(mesh.vao);
                        if (m.visibleFaces == 3)
                            glDisable(GL_CULL_FACE);
                        else {
                            glEnable(GL_CULL_FACE);
                            glCullFace(m.visibleFaces == 1 ? GL_BACK : GL_FRONT);
                        }
                        if (m.translucent) {
                            glUniform1i(glGetUniformLocation(shader, "translucent"), 1);
                            glEnable(GL_BLEND);
                            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                            glDepthMask(GL_FALSE);
                        }
                        glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr);
                        if (m.translucent) {
                            glDepthMask(GL_TRUE);
                            glDisable(GL_BLEND);
                            glUniform1i(glGetUniformLocation(shader, "translucent"), 0);
                        }
                        destroy(mesh);
                    }
                    glDeleteTextures(GLsizei(textures.size()), textures.data());
                };
                if (lod < 5 || lod == 7)
                    draw(part, {});
                else if (lod == 6)
                    draw(opponents[pilot].lod[0], {});
                else {
                    const Track *parts[] = {&pod.rightEngine, &pod.leftEngine, &pod.cockpit,
                                            &pod.rightSecondaryEngine, &pod.leftSecondaryEngine};
                    for (unsigned p = 0; p < 5; ++p)
                        draw(*parts[p], offsets[pilot][p], false, int(p));
                    if (lod >= 19 && lod <= 21) {
                        auto asset = parseFireballAsset(models.asset(318, 2, 1), textureBlock);
                        const auto ids = readPodModelIds(argv[2], pilot);
                        const auto source = mergeAlternateModel(models.asset(ids.detailed, 2, 1),
                                                                models.asset(ids.alternate, 2, 1),
                                                                models.asset(ids.alternate, 2, 0));
                        const auto palette = appendFireballMaterials(asset, source, textureBlock, 1);
                        SharedFireball debris;
                        debris.load(std::move(asset));
                        for (int frame = 0; frame < 400; ++frame)
                            debris.advance(1. / 120);
                        OriginalRandom random;
                        std::array<Vec3, 3> anchors{
                            {{}, motion[pilot].parts[0].point({}), motion[pilot].parts[1].point({})}};
                        if (!debris.spawn(int(pilot), 1, anchors, {}, .3f, random, palette))
                            throw std::runtime_error("Preview debris spawn rejected");
                        const unsigned frames = lod == 19 ? 12 : lod == 20 ? 36 : 72;
                        for (unsigned frame = 0; frame <= frames; ++frame)
                            debris.advance(1. / 120);
                        for (size_t i = 0; i < debris.asset.geometry.meshes.size(); ++i) {
                            auto &mesh = debris.asset.geometry.meshes[i];
                            const auto material = debris.materialForMesh(i);
                            mesh.texture = material.texture;
                            mesh.visibleFaces = material.visibleFaces;
                            mesh.effect = material.effect;
                            mesh.textureMirror = material.textureMirror;
                        }
                        if (debris.state.visible)
                            draw(debris.asset.geometry, {}, false, -1, &debris.state.transform, &debris.pose);
                    }
                    for (const auto &cable : cables[pilot].meshes)
                        if (!cable.vertices.empty()) {
                            Track part;
                            part.meshes.push_back(cable);
                            draw(part, {});
                        }
                    glEnable(GL_BLEND);
                    lighting.apply(GpuMesh{});
                    glUniform1i(glGetUniformLocation(shader, "podEffect"), 0);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glDepthMask(GL_FALSE);
                    glUniform1i(glGetUniformLocation(shader, "translucent"), 1);
                    for (const auto &beam : binderPoses[pilot])
                        if (beam.visible) {
                            const auto transforms = energyBinderMeshTransforms(
                                binder, beam,
                                vrToGame({camera.m[12] / 50, camera.m[13] / 50, camera.m[14] / 50}));
                            for (unsigned m = 0; m < 3; ++m) {
                                const auto matrix = pv * gameTransformToVR(transforms[m]);
                                glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                                glEnable(GL_CULL_FACE);
                                glCullFace(GL_BACK);
                                glBindTexture(GL_TEXTURE_2D,
                                              binderTextures.at(binder.geometry.meshes[m].texture));
                                glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1,
                                             binder.geometry.meshes[m].textureMirror.data());
                                glBindVertexArray(binderMeshes[m].vao);
                                glDrawElements(GL_TRIANGLES, binderMeshes[m].count, GL_UNSIGNED_INT, nullptr);
                            }
                        }
                    glUniform1i(glGetUniformLocation(shader, "translucent"), 0);
                    glDepthMask(GL_TRUE);
                    glDisable(GL_BLEND);
                    if ((lod >= 8 && lod < 12) || lod == 15) {
                        const Mat4 matrix = pv * (moving ? gameTransformToVR(motion[pilot].parts[2])
                                                         : Mat4::translation(gameToVR(offsets[pilot][2])));
                        glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                        auto panel = upload(instruments[pilot]);
                        glDisable(GL_CULL_FACE);
                        glBindTexture(GL_TEXTURE_2D, instrumentTexture);
                        glUniform2f(glGetUniformLocation(shader, "textureMirror"), 0, 0);
                        glBindVertexArray(panel.vao);
                        glDrawElements(GL_TRIANGLES, panel.count, GL_UNSIGNED_INT, nullptr);
                        destroy(panel);
                    }
                    for (unsigned p = 0; p < 5; ++p)
                        draw(*parts[p], offsets[pilot][p], true, int(p));
                    if (moving && lod >= 14) {
                        auto asset = smokeAsset;
                        for (unsigned side = 0; side < SmokePool::capacity; ++side)
                            for (unsigned p = 0; p < 5; ++p)
                                if (smokeParticles[side][p].visible) {
                                    asset.meshes[0].effect = smokeMaterials[side][p];
                                    draw(asset, {}, true, -1, &smokeParticles[side][p].transform);
                                }
                    }
                    if (moving)
                        for (unsigned side = 0; side < 2; ++side) {
                            const auto transform = enginePlumeMeshTransform(
                                plumeAssets[side], plumePose, side,
                                vrToGame({camera.m[12] / 50, camera.m[13] / 50, camera.m[14] / 50}));
                            draw(plumeAssets[side].geometry, {}, true, -1, &transform);
                        }
                }
            }
            std::vector<uint8_t> pixels(width * height * 4);
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Player pilot gallery GPU error");
            std::string path = std::string(argv[3]) + std::to_string(lod) + ".ppm";
            std::ofstream out(path, std::ios::binary);
            out << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                for (int x = 0; x < width; ++x)
                    out.write(reinterpret_cast<const char *>(pixels.data() + (y * width + x) * 4), 3);
            if (!out)
                throw std::runtime_error("Player pilot gallery write failed");
            std::cout << path << '\n';
        }
        glDeleteTextures(1, &instrumentTexture);
        for (auto &mesh : binderMeshes)
            destroy(mesh);
        glDeleteTextures(GLsizei(binderTextures.size()), binderTextures.data());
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
