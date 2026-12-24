#include "gl_scene.hpp"
#include <EGL/egl.h>
#include <iostream>
using namespace rq;
int main() {
    try {
        auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, nullptr, nullptr)) throw std::runtime_error("EGL init");
        const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE,
                                EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
        EGLConfig config;
        EGLint count;
        eglChooseConfig(display, attrs, &config, 1, &count);
        const EGLint dims[] = {EGL_WIDTH, 8, EGL_HEIGHT, 8, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        auto surface = eglCreatePbufferSurface(display, config, dims);
        auto context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (!eglMakeCurrent(display, surface, surface, context)) throw std::runtime_error("EGL context");
        auto shader = program();
        glUseProgram(shader);
        glViewport(0, 0, 8, 8);
        glDisable(GL_DITHER);
        glDisable(GL_BLEND);
        SceneLighting lighting;
        lighting.init(shader);
        SceneFog fog;
        fog.init(shader);
        Texture texture;
        texture.rgba = {200, 80, 40, 128};
        const auto tex = uploadTexture(texture, false);
        glBindTexture(GL_TEXTURE_2D, tex);
        glUniform1i(glGetUniformLocation(shader, "translucent"), 1);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        unsigned checks = 0;
        for (float scale : {.5f, 1.f, 2.f})
            for (float depth : {5.f, 10.f, 15.f, 20.f, 30.f})
                for (bool allowed : {true, false}) {
                    Mesh mesh;
                    const float z = depth * scale;
                    mesh.vertices = {{{-z, -z, -z}}, {{z, -z, -z}}, {{z, z, -z}}, {{-z, z, -z}}};
                    mesh.indices = {0, 1, 2, 0, 2, 3};
                    auto gpu = upload(mesh);
                    lighting.apply(gpu);
                    fog.set({true, 10, 20, {.1f, .3f, .6f}}, scale);
                    fog.apply(allowed);
                    const auto matrix = projection({-.7f, .7f, .7f, -.7f}, 100);
                    glUniformMatrix4fv(glGetUniformLocation(shader, "mvp"), 1, GL_FALSE, matrix.m);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glBindVertexArray(gpu.vao);
                    glDrawElements(GL_TRIANGLES, gpu.count, GL_UNSIGNED_INT, nullptr);
                    std::array<uint8_t, 4> pixel;
                    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                    const float blend = allowed ? std::clamp((depth - 10) / 10, 0.f, 1.f) : 0;
                    const float colour[] = {.1f, .3f, .6f};
                    for (unsigned c = 0; c < 3; ++c) {
                        const float expected = texture.rgba[c] * (1 - blend) + colour[c] * 255 * blend;
                        if (std::abs(float(pixel[c]) - expected) > 2)
                            throw std::runtime_error("Fog RGB/scale/UI isolation differs");
                    }
                    if (pixel[3] != 128) throw std::runtime_error("Fog changed source alpha");
                    destroy(gpu);
                    ++checks;
                }
        fog.set({});
        GLint enabled;
        glGetUniformiv(shader, glGetUniformLocation(shader, "fogEnabled"), &enabled);
        if (enabled || glGetError() != GL_NO_ERROR) throw std::runtime_error("Fog reset/GL error");
        std::cout << "PASS " << checks << " shared-GLES fog colour/alpha/scale/UI cases and disable reset\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
