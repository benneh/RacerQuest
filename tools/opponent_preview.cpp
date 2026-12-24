// SPDX-License-Identifier: AGPL-3.0-or-later
#include "gl_scene.hpp"
#include "pod_view.hpp"
#include "racer_data.hpp"
#include <EGL/egl.h>
#include <fstream>
#include <iostream>
using namespace rq;
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("opponent_preview assets executable output-prefix");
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
        std::vector<OpponentModel> pods;
        for (unsigned i = 0; i < 23; ++i)
            pods.push_back(
                parseOpponentModel(models.asset(readPodModelIds(argv[2], i).opponent, 2, 1), textureBlock));
        GLuint shader = program(), white = uploadTexture(Texture{});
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
        for (int lod = 0; lod < 2; ++lod) {
            glViewport(0, 0, width, height);
            glClearColor(.16f, .20f, .26f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            for (unsigned pilot = 0; pilot < 23; ++pilot) {
                auto &part = pods[pilot].lod[lod];
                Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                for (auto &m : pods[pilot].lod[0].meshes)
                    for (auto &v : m.vertices) {
                        lo = {std::min(lo.x, v.p.x), std::min(lo.y, v.p.y), std::min(lo.z, v.p.z)};
                        hi = {std::max(hi.x, v.p.x), std::max(hi.y, v.p.y), std::max(hi.z, v.p.z)};
                    }
                Vec3 center = (lo + hi) * 25.f;
                Vec3 eye = center + normalize({1, .8f, 1.2f}) * (length(hi - lo) * 50.f);
                Mat4 camera = Mat4::translation(eye);
                Vec3 forward = normalize(center - eye), right = normalize(cross(forward, {0, 1, 0})),
                     up = cross(right, forward);
                Vec3 axes[] = {right, up, forward * -1};
                for (int j = 0; j < 3; ++j) {
                    camera.m[j * 4] = axes[j].x;
                    camera.m[j * 4 + 1] = axes[j].y;
                    camera.m[j * 4 + 2] = axes[j].z;
                }
                Mat4 pv = projection({-.65f, .65f, .65f, -.65f}) * inverseRigid(camera) * uniformScale(50);
                glViewport((pilot % 6) * cell, (3 - pilot / 6) * cell, cell, cell);
                glUniformMatrix4fv(mvp, 1, GL_FALSE, pv.m);
                std::vector<GLuint> textures;
                for (auto &t : part.textures)
                    textures.push_back(uploadTexture(t));
                for (auto &m : part.meshes) {
                    auto mesh = upload(m);
                    lighting.apply(mesh);
                    glBindTexture(GL_TEXTURE_2D, m.texture >= 0 ? textures[m.texture] : white);
                    glUniform2fv(glGetUniformLocation(shader, "textureMirror"), 1, mesh.textureMirror.data());
                    glBindVertexArray(mesh.vao);
                    glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr);
                    destroy(mesh);
                }
                glDeleteTextures(GLsizei(textures.size()), textures.data());
            }
            std::vector<uint8_t> pixels(width * height * 4);
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Opponent gallery GPU error");
            std::string path = std::string(argv[3]) + std::to_string(lod) + ".ppm";
            std::ofstream out(path, std::ios::binary);
            out << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                for (int x = 0; x < width; ++x)
                    out.write(reinterpret_cast<const char *>(pixels.data() + (y * width + x) * 4), 3);
            if (!out)
                throw std::runtime_error("Opponent gallery write failed");
            std::cout << path << '\n';
        }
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
