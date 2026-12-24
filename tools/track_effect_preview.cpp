#include "gl_scene.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc < 3 || argc > 5)
            throw std::runtime_error("track_effect_preview assets output.ppm [model] [child]");
        std::vector<unsigned> models{252, 254, 155, 296, 312, 307, 309, 251, 306, 295};
        if (argc >= 4)
            models = {unsigned(std::stoul(argv[3]))};
        auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr))
            throw std::runtime_error("EGL initialization failed");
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
        constexpr int cell = 300, width = cell * 3;
        const int height = cell * int(models.size());
        const EGLint dimensions[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        auto surface = eglCreatePbufferSurface(display, config, dimensions);
        auto context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("GLES context failed");
        auto block = Bytes::read(std::string(argv[1]) + "/out_modelblock.bin");
        auto textureBlock = Bytes::read(std::string(argv[1]) + "/out_textureblock.bin");
        auto shader = program(), white = uploadTexture(Texture{});
        glUseProgram(shader);
        glUniform1i(glGetUniformLocation(shader, "image"), 0);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        glUniform1i(glGetUniformLocation(shader, "podEffect"), 0);
        SceneLighting lighting;
        lighting.init(shader);
        lighting.set();
        const auto mvp = glGetUniformLocation(shader, "mvp"), uv = glGetUniformLocation(shader, "sceneUV"),
                   mirror = glGetUniformLocation(shader, "textureMirror"),
                   mode = glGetUniformLocation(shader, "courseMode"),
                   cutout = glGetUniformLocation(shader, "courseCutout"),
                   primitive = glGetUniformLocation(shader, "coursePrimitive"),
                   translucent = glGetUniformLocation(shader, "translucent");
        unsigned row = 0;
        for (unsigned model : models) {
            EnergyBinderAsset flipbook;
            if (model == 49)
                flipbook = parseScrapeAsset(block.asset(model, 2, 1), textureBlock);
            auto effect = model == 49 ? flipbook.geometry : model == 197
                ? parseReplacementScenery(block.asset(model, 2, 1), textureBlock,
                                          argc == 5 ? unsigned(std::stoul(argv[4])) : 1)
                : parseTrackEffect(block.asset(model, 2, 1), textureBlock);
            restartTrackEffect(effect);
            std::array<std::vector<Mat4>, 3> poses;
            std::array<std::vector<Mat4>, 3> references;
            std::array<std::vector<Vec3>, 3> centers;
            std::array<std::vector<std::array<float, 2>>, 3> offsets;
            std::array<std::vector<int>, 3> frameTextures;
            Vec3 low{INFINITY, INFINITY, INFINITY}, high{-INFINITY, -INFINITY, -INFINITY};
            for (unsigned frame = 0; frame < 3; ++frame) {
                const double dt = frame ? .1 : 0;
                updateTrackTransformAnimations(effect, dt);
                updateTrackTextureAnimations(effect, dt);
                if (model == 49) {
                    updateEnergyBinderAnimation(flipbook, frame ? .05 : 0);
                    effect.meshes[0].texture = flipbook.geometry.meshes[0].texture;
                }
                for (const auto &mesh : effect.meshes) {
                    frameTextures[frame].push_back(mesh.texture);
                    GpuMesh posed;
                    setAnimatedMeshTransform(posed, mesh, effect.animatedWorldTransforms);
                    const auto transform = posed.animationTransform;
                    poses[frame].push_back(transform);
                    references[frame].push_back(posed.referenceTransform);
                    centers[frame].push_back(posed.center);
                    offsets[frame].push_back(mesh.textureOffset);
                    for (const auto &v : mesh.vertices) {
                        const auto p = transform.point(v.referencePart > .5f ?
                            posed.referenceTransform.point(v.p) : v.p);
                        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
                    }
                }
            }
            const auto center = (low + high) * .5f;
            const auto radius = std::max(.1f, length(high - low) * .5f);
            Mat4 pitch;
            pitch.m[5] = pitch.m[10] = std::cos(-.2f);
            pitch.m[6] = std::sin(-.2f);
            pitch.m[9] = -pitch.m[6];
            const auto camera =
                Mat4::translation(center) * Mat4::yaw(.6f) * pitch * Mat4::translation({0, 0, radius * 2.3f});
            const auto pv = projection({-.65f, .65f, .65f, -.65f}, 10000) * inverseRigid(camera);
            std::vector<GpuMesh> meshes;
            std::vector<GLuint> textures;
            for (const auto &mesh : effect.meshes)
                meshes.push_back(upload(mesh));
            for (const auto &texture : effect.textures)
                textures.push_back(uploadTexture(texture));
            for (unsigned frame = 0; frame < 3; ++frame) {
                const int bottom = height - (int(row) + 1) * cell;
                glViewport(frame * cell, bottom, cell, cell);
                glEnable(GL_SCISSOR_TEST);
                glScissor(frame * cell, bottom, cell, cell);
                glDepthMask(GL_TRUE);
                glClearColor(.12f, .15f, .19f, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                std::vector<unsigned> order;
                for (unsigned i = 0; i < meshes.size(); ++i)
                    if (!meshes[i].translucent)
                        order.push_back(i);
                std::vector<unsigned> transparent;
                for (unsigned i = 0; i < meshes.size(); ++i)
                    if (meshes[i].translucent)
                        transparent.push_back(i);
                std::sort(transparent.begin(), transparent.end(), [&](unsigned a, unsigned b) {
                    const auto eye = Vec3{camera.m[12], camera.m[13], camera.m[14]};
                    return length(centers[frame][a] - eye) > length(centers[frame][b] - eye);
                });
                order.insert(order.end(), transparent.begin(), transparent.end());
                for (auto i : order) {
                    auto &mesh = meshes[i];
                    mesh.referenceTransform = references[frame][i];
                    const auto matrix = pv * poses[frame][i];
                    lighting.apply(mesh, poses[frame][i]);
                    glUniformMatrix4fv(mvp, 1, GL_FALSE, matrix.m);
                    glUniform2fv(uv, 1, offsets[frame][i].data());
                    glUniform2fv(mirror, 1, mesh.textureMirror.data());
                    glUniform1i(mode, mesh.courseMaterial.mode);
                    glUniform1i(cutout, mesh.courseMaterial.cutout);
                    glUniform3fv(primitive, 1, mesh.courseMaterial.primitive.data());
                    glUniform1f(glGetUniformLocation(shader, "courseAlpha"), mesh.courseMaterial.primitiveAlpha);
                    glUniform1i(translucent, mesh.translucent);
                    if (mesh.visibleFaces == 3)
                        glDisable(GL_CULL_FACE);
                    else {
                        glEnable(GL_CULL_FACE);
                        glCullFace(mesh.visibleFaces == 1 ? GL_BACK : GL_FRONT);
                    }
                    if (mesh.courseMaterial.depthTest)
                        glEnable(GL_DEPTH_TEST);
                    else
                        glDisable(GL_DEPTH_TEST);
                    glDepthMask(mesh.courseMaterial.depthWrite ? GL_TRUE : GL_FALSE);
                    if (mesh.translucent) {
                        glEnable(GL_BLEND);
                        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    } else
                        glDisable(GL_BLEND);
                    const int texture = frameTextures[frame][i];
                    glBindTexture(GL_TEXTURE_2D, texture < 0 ? white : textures.at(texture));
                    glBindVertexArray(mesh.vao);
                    glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr);
                }
            }
            for (auto &mesh : meshes)
                destroy(mesh);
            glDeleteTextures(GLsizei(textures.size()), textures.data());
            ++row;
        }
        glDisable(GL_SCISSOR_TEST);
        glFinish();
        std::vector<uint8_t> pixels(width * height * 4);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("FX preview GLES error");
        for (unsigned row = 0; row < models.size(); ++row)
            for (unsigned frame = 0; frame < 3; ++frame) {
                unsigned background = 0, drawn = 0;
                for (int y = int(row) * cell; y < (int(row) + 1) * cell; ++y)
                    for (int x = int(frame) * cell; x < (int(frame) + 1) * cell; ++x) {
                        const auto *p = pixels.data() + (y * width + x) * 4;
                        const bool clear = std::abs(int(p[0]) - 31) <= 1 &&
                                           std::abs(int(p[1]) - 38) <= 1 &&
                                           std::abs(int(p[2]) - 48) <= 1;
                        background += clear;
                        drawn += !clear;
                    }
                if (background < 100 || drawn < 20)
                    throw std::runtime_error("FX preview missing background or visible geometry");
            }
        std::ofstream out(argv[2], std::ios::binary);
        out << "P6\n" << width << ' ' << height << "\n255\n";
        for (int y = height - 1; y >= 0; --y)
            for (int x = 0; x < width; ++x)
                out.write(reinterpret_cast<char *>(pixels.data() + (y * width + x) * 4), 3);
        if (!out)
            throw std::runtime_error("Unable to save FX preview");
        std::cout << "PASS " << models.size() << " original track effect models rendered at "
                  << (models.size() == 1 && models[0] == 49 ? "0/.05/.1" : "0/.1/.2") << " seconds\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
