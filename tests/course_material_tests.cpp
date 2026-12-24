// Evaluate raw two-cycle selectors independently of the optimized course shader.
#include "gl_scene.hpp"
#include "texture_address.hpp"
#include "tracks.hpp"
#include <EGL/egl.h>
#include <iostream>
using namespace rq;
using Colour = std::array<float, 4>;
unsigned sharedVertexChecks(GLuint shader) {
    // Compare the two-matrix GPU path with independently posed CPU geometry,
    // then draw an ordinary mesh to catch leaked reference-transform state.
    SceneLighting lighting;
    lighting.init(shader);
    Texture texture;
    texture.rgba = {180, 140, 210, 255};
    const auto tex = uploadTexture(texture, false);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(glGetUniformLocation(shader, "courseMode"), 0);
    glUniform1i(glGetUniformLocation(shader, "podEffect"), 0);
    glUniform1i(glGetUniformLocation(shader, "translucent"), 1);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    unsigned cases = 0;
    for (int pose = 0; pose < 3; ++pose) {
        Mesh source;
        source.sharedVertices = source.lit = true;
        source.transformNode = 0;
        source.referenceTransformNode = 1;
        source.vertices = {{{-.8f, -.7f, 0}}, {{.7f, -.6f, 0}}, {{-.1f, .8f, 0}}};
        source.indices = {0, 1, 2};
        source.vertices[0].referencePart = source.vertices[2].referencePart = 1;
        for (auto &v : source.vertices)
            v.normal = {0, 1, 0};
        Mat4 current, reference;
        // VR-space translation and an X rotation with nonuniform scale.
        current.m[12] = .04f * pose;
        reference.m[0] = 1.f - .12f * pose;
        reference.m[5] = std::cos(.35f * pose);
        reference.m[6] = std::sin(.35f * pose);
        reference.m[9] = -std::sin(.35f * pose);
        reference.m[10] = std::cos(.35f * pose);
        reference.m[13] = -.08f * pose;
        const auto toGame = [](const Mat4 &vr) {
            Mat4 game;
            const auto origin = vrToGame(vr.point({}));
            const auto x = vrToGame(vr.point(gameToVR({1, 0, 0}))) - origin;
            const auto y = vrToGame(vr.point(gameToVR({0, 1, 0}))) - origin;
            const auto z = vrToGame(vr.point(gameToVR({0, 0, 1}))) - origin;
            game.m[0]=x.x; game.m[1]=x.y; game.m[2]=x.z;
            game.m[4]=y.x; game.m[5]=y.y; game.m[6]=y.z;
            game.m[8]=z.x; game.m[9]=z.y; game.m[10]=z.z;
            game.m[12]=origin.x; game.m[13]=origin.y; game.m[14]=origin.z;
            return game;
        };
        auto gpu = upload(source);
        setAnimatedMeshTransform(gpu, source, {toGame(current), toGame(reference)});
        Mesh baked = source;
        baked.sharedVertices = false;
        for (auto &v : baked.vertices) {
            if (v.referencePart > .5f) {
                v.p = reference.point(v.p);
                v.normal = {0, std::cos(.35f * pose), std::sin(.35f * pose)};
            } else
                v.p = current.point(v.p);
            v.referencePart = 0;
            if (length(v.p - gpu.center) > gpu.radius + 1e-5f)
                throw std::runtime_error("Shared animated bounds exclude a vertex");
        }
        auto cpu = upload(baked);
        auto draw = [&](const GpuMesh &mesh, const Mat4 &world) {
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            glUniformMatrix4fv(glGetUniformLocation(shader, "mvp"), 1, GL_FALSE, world.m);
            lighting.apply(mesh, world);
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_INT, nullptr);
            std::array<uint8_t, 8 * 8 * 4> pixels{};
            glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            return pixels;
        };
        const auto a = draw(gpu, gpu.animationTransform), b = draw(cpu, {});
        unsigned covered = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::abs(int(a[i]) - int(b[i])) > 2)
                throw std::runtime_error("Shared-vertex GPU/CPU pose mismatch");
            covered += i % 4 == 3 && a[i] != 0;
        }
        if (covered < 5)
            throw std::runtime_error("Shared-vertex check rendered no usable triangle");
        destroy(gpu);
        destroy(cpu);
        ++cases;
    }
    glUniformMatrix4fv(glGetUniformLocation(shader, "mvp"), 1, GL_FALSE, Mat4{}.m);
    glDeleteTextures(1, &tex);
    return cases;
}
unsigned lightingChecks(GLuint shader) {
    SceneLighting lighting;
    lighting.init(shader);
    glUniform1i(glGetUniformLocation(shader, "courseMode"), 0);
    glUniform2f(glGetUniformLocation(shader, "textureMirror"), 0, 0);
    glUniform2f(glGetUniformLocation(shader, "sceneUV"), 0, 0);
    glUniform2f(glGetUniformLocation(shader, "effectUV"), 0, 0);
    glUniform1i(glGetUniformLocation(shader, "translucent"), 1);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    Texture texture;
    texture.rgba = {160, 96, 224, 255};
    const auto tex = uploadTexture(texture, false);
    unsigned cases = 0;
    for (Vec3 n : {Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{1, 0, 0}, Vec3{1, 2, 3}, Vec3{}})
        for (int transform = 0; transform < 3; ++transform)
            for (int mode = 0; mode < 6; ++mode) {
                RenderLight light;
                if (mode == 4) {
                    light.secondaryColour = {.25f, .5f, .7f};
                    light.secondaryDirection = {.75f, -.25f, .5f};
                }
                if (mode == 3) {
                    light.ambient = {.1f, .2f, .3f};
                    light.colour = {.6f, .4f, .2f};
                    light.direction = {.4f, .4f, .4f};
                }
                lighting.set(light);
                Mesh mesh;
                mesh.lit = mode != 2;
                mesh.effect.debris = mode == 1;
                mesh.effect.debrisLit = mode == 1;
                mesh.vertices = {{{-1, -1, 0}}, {{3, -1, 0}}, {{-1, 3, 0}}};
                mesh.indices = {0, 1, 2};
                for (auto &vertex : mesh.vertices) {
                    vertex.normal = n;
                    vertex.color[0] = 64;
                    vertex.color[1] = 128;
                    vertex.color[2] = 192;
                    vertex.color[3] = 128;
                }
                Mat4 world;
                Vec3 expectedNormal = n;
                if (transform == 1) {
                    world.m[0] = -2;
                    world.m[5] = 3;
                    world.m[10] = .5f;
                    expectedNormal = {-n.x / 2, n.y / 3, n.z * 2};
                } else if (transform == 2) {
                    world.m[5] = world.m[10] = 0;
                    world.m[6] = 1;
                    world.m[9] = -1;
                    expectedNormal = {n.x, -n.z, n.y};
                }
                // Translation must not influence shading; projection stays
                // identity so this test isolates the world normal transform.
                world.m[12] = 100;
                world.m[13] = -500;
                const float cosine = std::max(0.f, dot(light.direction, normalize(expectedNormal)));
                const float second = std::max(0.f, dot(light.secondaryDirection, normalize(expectedNormal)));
                auto gpu = upload(mesh);
                lighting.apply(gpu, world);
                glUniform1i(glGetUniformLocation(shader, "podEffect"), mode == 1 ? 4 : 0);
                glBindVertexArray(gpu.vao);
                glBindTexture(GL_TEXTURE_2D, tex);
                glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_INT, nullptr);
                uint8_t pixel[4];
                glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
                for (int c = 0; c < 3; ++c) {
                    const float ambient[] = {light.ambient.x, light.ambient.y, light.ambient.z};
                    const float diffuse[] = {light.colour.x, light.colour.y, light.colour.z};
                    const float secondary[] = {light.secondaryColour.x, light.secondaryColour.y,
                                               light.secondaryColour.z};
                    const float intensity =
                        mode == 2 ? 1.f : ambient[c] + diffuse[c] * cosine + secondary[c] * second;
                    const float tint = mode == 1 ? 1.f : (c + 1) * 64.f / 255;
                    const auto expected =
                        int(std::lround(std::min(255.f, texture.rgba[c] * tint * intensity)));
                    if (std::abs(int(pixel[c]) - expected) > 2)
                        throw std::runtime_error("Lighting GPU/reference mismatch case=" +
                                                 std::to_string(cases));
                }
                if (std::abs(int(pixel[3]) - 128) > 1)
                    throw std::runtime_error("Lighting changed alpha");
                destroy(gpu);
                ++cases;
            }
    lighting.apply(GpuMesh{});
    glUniform1i(glGetUniformLocation(shader, "podEffect"), 0);
    glUniform1i(glGetUniformLocation(shader, "translucent"), 0);
    glDeleteTextures(1, &tex);
    return cases;
}
unsigned textureAddressChecks(GLuint shader) {
    // Independent bilinear sampler over the original tile, including mirrored indexing.
    unsigned cases = 0;
    for (uint32_t flags :
         {0u, 0x22000000u, 0x20000000u, 0x02000000u, 0x10000000u, 0x01000000u, 0x11000000u}) {
        Texture source;
        source.width = source.height = 2;
        source.rgba = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 128, 64, 32, 255};
        Texture prepared = source;
        prepareCourseTexture(prepared, flags, false);
        const GLuint tex = uploadTexture(prepared, false);
        const bool mx = flags & 0x10000000, my = flags & 0x01000000;
        for (float u : {-.25f, 0.f, .2f, .8f, 1.f, 1.25f, 2.25f}) {
            const float v = 1 - u;
            Mesh mesh;
            mesh.vertices = {{{-1, -1, 0}}, {{3, -1, 0}}, {{-1, 3, 0}}};
            mesh.indices = {0, 1, 2};
            for (auto &vertex : mesh.vertices) {
                vertex.u = u;
                vertex.v = v;
            }
            auto gpu = upload(mesh);
            glBindVertexArray(gpu.vao);
            glBindTexture(GL_TEXTURE_2D, tex);
            glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1, prepared.mirror.data());
            glUniform1i(glGetUniformLocation(shader, "courseMode"), 2);
            glUniform1i(glGetUniformLocation(shader, "courseCutout"), 0);
            glDisable(GL_BLEND);
            glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_INT, nullptr);
            uint8_t pixel[4];
            glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
            auto index = [](int x, bool mirror, bool clamp) {
                const int period = mirror ? 4 : 2;
                x = clamp ? std::clamp(x, 0, period - 1) : (x % period + period) % period;
                return x < 2 ? x : 3 - x;
            };
            const float px = u * 2 - .5f, py = v * 2 - .5f;
            const int ix = int(std::floor(px)), iy = int(std::floor(py));
            for (unsigned c = 0; c < 3; ++c) {
                float expected = 0;
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 2; ++x) {
                        const float weight = (x ? px - ix : 1 - (px - ix)) * (y ? py - iy : 1 - (py - iy));
                        expected += source.rgba[(index(iy + y, my, flags & 0x02000000) * 2 +
                                                 index(ix + x, mx, flags & 0x20000000)) *
                                                    4 +
                                                c] *
                                    weight;
                    }
                if (std::abs(int(pixel[c]) - int(std::lround(expected))) > 2)
                    throw std::runtime_error("Course texture GPU addressing mismatch");
            }
            destroy(gpu);
            ++cases;
        }
        glDeleteTextures(1, &tex);
    }
    // Encode an independently known base tile into the PC's odd-row block layout.
    Texture packed;
    packed.width = 16;
    packed.height = 4;
    packed.rgba.resize(16 * 4 * 4);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 4; ++c)
                packed.rgba[(y * 16 + (y % 2 ? x ^ 8 : x)) * 4 + c] = uint8_t(x + y * 16 + c);
    prepareCourseTexture(packed, 0x11000000, true);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 32; ++x)
            for (int c = 0; c < 4; ++c)
                if (packed.rgba[(y * 32 + x) * 4 + c] !=
                    uint8_t((x < 16 ? x : 31 - x) + (y < 4 ? y : 7 - y) * 16 + c))
                    throw std::runtime_error("Packed-mip mirror reconstruction failed");
    return cases;
}
Colour reference(const std::array<uint32_t, 4> &words, Colour tex, Colour shade, Colour prim) {
    Colour combined{};
    for (int cycle = 0; cycle < 2; ++cycle) {
        Colour next{};
        for (int channel = 0; channel < 4; ++channel) {
            const uint32_t word = words[cycle * 2 + (channel == 3)];
            auto input = [&](unsigned shift) {
                const unsigned id = (word >> shift) & 255;
                if (id == 0)
                    return combined[channel];
                if (id == 1 || id == 2)
                    return tex[channel];
                if (id == 3)
                    return prim[channel];
                if (id == 4)
                    return shade[channel];
                if (channel != 3 && id == 13)
                    return 1.f;
                if (id == 31 || (channel == 3 && id == 7))
                    return 0.f;
                throw std::runtime_error("Unknown reference selector");
            };
            next[channel] = (input(24) - input(16)) * input(8) + input(0);
        }
        combined = next;
    }
    return combined;
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("course_material_tests assets");
        unsigned mapped = 0, skies = 0;
        for (const auto &entry : trackCatalog) {
            const auto track = loadTrack(argv[1], entry.model, entry.spline);
            for (const auto &[mesh, binding] : track.terrainLights) {
                const auto &light = binding.light;
                for (auto v : {light.ambient, light.colour, light.direction, light.stripeAxis})
                    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
                        throw std::runtime_error("Nonfinite authored lighting");
            }
            for (const auto &m : track.meshes) {
                if (!m.courseMaterial.mode)
                    throw std::runtime_error("Unmapped course material");
                if (m.sky) {
                    ++skies;
                    if (m.courseMaterial.depthTest || m.courseMaterial.depthWrite)
                        throw std::runtime_error("Sky unexpectedly uses depth");
                }
                ++mapped;
            }
        }
        if (skies != 348)
            throw std::runtime_error("Missing authored sky layers");
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr))
            throw std::runtime_error("EGL init");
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
                                EGL_ALPHA_SIZE,
                                8,
                                EGL_NONE};
        EGLConfig config;
        EGLint count;
        eglChooseConfig(display, attrs, &config, 1, &count);
        const EGLint dims[] = {EGL_WIDTH, 8, EGL_HEIGHT, 8, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        const auto surface = eglCreatePbufferSurface(display, config, dims);
        const auto context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("EGL context");
        const GLuint shader = program();
        glUseProgram(shader);
        glViewport(0, 0, 8, 8);
        glDisable(GL_DITHER);
        glUniformMatrix4fv(glGetUniformLocation(shader, "mvp"), 1, GL_FALSE, Mat4{}.m);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        const std::array<uint32_t, 4> patterns[] = {{0x011f031f, 0x01070307, 0x1f1f1f00, 0x07070700}, {0x1f1f1f03, 0x03070407, 0x1f1f1f00, 0x07070700}, {0x041f031f, 0x01070407, 0x1f1f1f00, 0x00070307}, {0x1f1f1f03, 0x01070307, 0x1f1f1f00, 0x07070700}, {0x1f1f1f03, 0x04070107, 0x1f1f1f00, 0x00070307}, {0x1f1f1f03, 0x03070107, 0x1f1f1f00, 0x07070700}, {0x1f1f1f04, 0x07070704, 0x1f1f1f04, 0x07070704},
                                                    {0x011f041f, 0x07070704, 0x1f1f1f00, 0x07070700},
                                                    {0x02010d01, 0x02010001, 0x001f041f, 0x07070704},
                                                    {0x011f041f, 0x07070701, 0x1f1f1f00, 0x07070700},
                                                    {0x011f041f, 0x07070704, 0x001f031f, 0x07070704},
                                                    {0x011f041f, 0x07070704, 0x011f041f, 0x07070704},
                                                    {0x011f041f, 0x01070307, 0x1f1f1f00, 0x07070700},
                                                    {0x011f041f, 0x07070701, 0x001f031f, 0x07070700}};
        unsigned cases = 0;
        for (const auto &words : patterns)
            for (uint32_t render : {0xc8112038u, 0xc81049d8u, 0xc8104979u, 0x0f0a2008u, 0x0c184948u})
                for (uint8_t alpha : {uint8_t(64), uint8_t(192)}) {
                    const auto material = decodeCourseMaterial(words, render, {128, 192, 224, 128});
                    Texture texture;
                    texture.rgba = {160, 96, 224, alpha};
                    const auto tex = uploadTexture(texture, false);
                    Mesh mesh;
                    mesh.vertices = {{{-1, -1, 0}}, {{3, -1, 0}}, {{-1, 3, 0}}};
                    mesh.indices = {0, 1, 2};
                    for (auto &v : mesh.vertices) {
                        v.color[0] = 192;
                        v.color[1] = 128;
                        v.color[2] = 64;
                        v.color[3] = 160;
                    }
                    auto gpu = upload(mesh);
                    glUniform1i(glGetUniformLocation(shader, "courseMode"), material.mode);
                    glUniform1i(glGetUniformLocation(shader, "courseCutout"), material.cutout);
                    glUniform3fv(glGetUniformLocation(shader, "coursePrimitive"), 1,
                                 material.primitive.data());
                    glUniform1f(glGetUniformLocation(shader, "courseAlpha"), material.primitiveAlpha);
                    glUniform1i(glGetUniformLocation(shader, "translucent"), material.blend);
                    const Colour bg{32 / 255.f, 64 / 255.f, 96 / 255.f, 1};
                    glClearColor(bg[0], bg[1], bg[2], 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    if (material.blend) {
                        glEnable(GL_BLEND);
                        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    } else
                        glDisable(GL_BLEND);
                    glBindTexture(GL_TEXTURE_2D, tex);
                    glBindVertexArray(gpu.vao);
                    glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_INT, nullptr);
                    uint8_t pixel[4];
                    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
                    auto expected = reference(words, {160 / 255.f, 96 / 255.f, 224 / 255.f, alpha / 255.f},
                                              {192 / 255.f, 128 / 255.f, 64 / 255.f, 160 / 255.f},
                                              {128 / 255.f, 192 / 255.f, 224 / 255.f, 128 / 255.f});
                    if (material.cutout) {
                        if (expected[3] < .5f)
                            expected = bg;
                        else
                            expected[3] = 1;
                    }
                    if (material.blend)
                        for (int c = 0; c < 3; ++c)
                            expected[c] = expected[c] * expected[3] + bg[c] * (1 - expected[3]);
                    for (int c = 0; c < 3; ++c)
                        if (std::abs(int(pixel[c]) - int(std::lround(expected[c] * 255))) > 2)
                            throw std::runtime_error("GPU combiner/blend mismatch case=" +
                                                     std::to_string(cases));
                    destroy(gpu);
                    glDeleteTextures(1, &tex);
                    ++cases;
                }
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("GLES error");
        const auto addressCases = textureAddressChecks(shader);
        const auto lightCases = lightingChecks(shader);
        const auto sharedCases = sharedVertexChecks(shader);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("Texture addressing GLES error");
        std::cout << "PASS course materials: 25 courses, " << mapped << " meshes, " << cases
                  << " GPU/reference cases; " << addressCases
                  << " addressing cases and packed-mip reconstruction; " << lightCases << " lighting cases; "
                  << sharedCases << " shared-vertex GPU/CPU comparisons\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
