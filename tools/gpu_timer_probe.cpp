// Offscreen driver validation, not a game/compositor/120 Hz performance benchmark.
#include "gl_scene.hpp"
#include "gpu_timer.hpp"
#include <chrono>
#include <iostream>
#include <thread>
using namespace rq;
int main() {
    try {
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        EGLint major, minor;
        if (!eglInitialize(display, &major, &minor))
            throw std::runtime_error("EGL initialization failed");
        const EGLint attributes[] = {EGL_RENDERABLE_TYPE,
                                     EGL_OPENGL_ES3_BIT,
                                     EGL_SURFACE_TYPE,
                                     EGL_PBUFFER_BIT,
                                     EGL_RED_SIZE,
                                     8,
                                     EGL_GREEN_SIZE,
                                     8,
                                     EGL_BLUE_SIZE,
                                     8,
                                     EGL_NONE};
        EGLConfig config;
        EGLint count;
        if (!eglChooseConfig(display, attributes, &config, 1, &count) || !count)
            throw std::runtime_error("No GLES config");
        const EGLint size[] = {EGL_WIDTH, 512, EGL_HEIGHT, 512, EGL_NONE},
                     version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLSurface surface = eglCreatePbufferSurface(display, config, size);
        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        if (!eglMakeCurrent(display, surface, surface, context))
            throw std::runtime_error("GLES context failed");
        GpuFrameTimer timer;
        if (!timer.init())
            throw std::runtime_error("GPU timer extension unavailable");
        GLuint shader = program(), texture = uploadTexture(Texture{});
        Mesh quad;
        quad.vertices = {{{-1, -1, 0}, 0, 0}, {{1, -1, 0}, 1, 0}, {{1, 1, 0}, 1, 1}, {{-1, 1, 0}, 0, 1}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        auto gpu = upload(quad);
        glUseProgram(shader);
        glUniform1i(glGetUniformLocation(shader, "image"), 0);
        glUniform1f(glGetUniformLocation(shader, "sceneBrightness"), 1);
        const Mat4 identity;
        glUniformMatrix4fv(glGetUniformLocation(shader, "mvp"), 1, GL_FALSE, identity.m);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindVertexArray(gpu.vao);
        glViewport(0, 0, 512, 512);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        constexpr unsigned frames = 120;
        double queryCpuMax = 0;
        for (unsigned frame = 0; frame < frames; ++frame) {
            const auto begin = std::chrono::steady_clock::now();
            timer.beginFrame();
            queryCpuMax = std::max(
                queryCpuMax,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
            for (unsigned eye = 0; eye < 2; ++eye) {
                timer.beginEye(eye);
                glClear(GL_COLOR_BUFFER_BIT);
                for (unsigned pass = 0; pass < 8; ++pass)
                    glDrawElements(GL_TRIANGLES, gpu.count, GL_UNSIGNED_INT, nullptr);
                timer.endEye();
                glFlush();
            }
            timer.endFrame();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        // Bounded host-side observation; production never sleeps to wait for queries.
        for (unsigned n = 0; n < 50; ++n) {
            timer.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const auto stats = timer.take();
        if (stats.samples < 20 || stats.samples + stats.skipped > frames || stats.averageMs() <= 0 ||
            stats.maximumMs < stats.p95Ms || stats.p95Ms <= 0 || glGetError() != GL_NO_ERROR)
            throw std::runtime_error("Invalid GPU timing samples or GLES error");
        const auto empty = timer.take();
        if (empty.samples || empty.averageMs() != 0 || empty.p95Ms != 0)
            throw std::runtime_error("GPU statistics reset failed");
        timer.shutdown();
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("GPU query cleanup failed");
        std::cout << "PASS GPU driver queries: samples=" << stats.samples << " skipped=" << stats.skipped
                  << " disjoint=" << stats.disjoint << " mean_ms=" << stats.averageMs()
                  << " p95_ms=" << stats.p95Ms << " max_ms=" << stats.maximumMs
                  << " query_poll_cpu_max_ms=" << queryCpuMax << '\n';
        std::cout << "Scope: synthetic two-eye draw intervals; excludes game and compositor workload\n";
        destroy(gpu);
        glDeleteTextures(1, &texture);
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
