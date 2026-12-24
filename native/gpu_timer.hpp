// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <EGL/egl.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
namespace rq {
struct GpuTiming {
    unsigned samples = 0, skipped = 0, disjoint = 0;
    double totalMs = 0;
    float maximumMs = 0, p95Ms = 0;
    float averageMs() const {
        return samples ? float(totalMs / samples) : 0;
    }
};
// Sums separate eye draw intervals, excluding swapchain waits. Results are read
// only after both queries report availability. Never waits, finishes or flushes.
// Covers app rendering only, not the compositor or full display-frame deadline.
class GpuFrameTimer {
    struct Slot {
        std::array<GLuint, 2> ids{};
        unsigned mask = 0;
        bool queued = false, valid = true;
    };
    std::array<Slot, 8> slots{};
    PFNGLGETQUERYOBJECTUI64VEXTPROC get64 = nullptr;
    int current = -1, eye = -1;
    GpuTiming stats;
    std::array<float, 512> recent{};
    unsigned recentCount = 0;

  public:
    bool init() {
        GLint count = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        bool supported = false;
        for (GLint i = 0; i < count; ++i) {
            const auto *name = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
            if (name && std::strcmp(name, "GL_EXT_disjoint_timer_query") == 0)
                supported = true;
        }
        if (!supported)
            return false;
        get64 =
            reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
        if (!get64)
            return false;
        for (auto &slot : slots)
            glGenQueries(2, slot.ids.data());
        return true;
    }
    bool available() const {
        return get64 != nullptr;
    }
    void shutdown() {
        if (eye >= 0)
            glEndQuery(GL_TIME_ELAPSED_EXT);
        eye = current = -1;
        if (get64)
            for (auto &slot : slots) {
                glDeleteQueries(2, slot.ids.data());
                slot = {};
            }
        get64 = nullptr;
    }
    void poll() {
        if (!get64)
            return;
        GLint broken = 0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &broken);
        if (broken) {
            ++stats.disjoint;
            for (auto &slot : slots)
                if (slot.queued)
                    slot.valid = false;
        }
        for (auto &slot : slots)
            if (slot.queued) {
                bool ready = true;
                for (unsigned i = 0; i < 2; ++i)
                    if (slot.mask & (1u << i)) {
                        GLuint done = 0;
                        glGetQueryObjectuiv(slot.ids[i], GL_QUERY_RESULT_AVAILABLE, &done);
                        ready = ready && done != 0;
                    }
                if (!ready)
                    continue;
                if (slot.valid && slot.mask == 3) {
                    GLuint64 nanos[2]{};
                    for (unsigned i = 0; i < 2; ++i)
                        get64(slot.ids[i], GL_QUERY_RESULT, &nanos[i]);
                    const float ms = float((double(nanos[0]) + double(nanos[1])) / 1000000.);
                    if (std::isfinite(ms) && ms >= 0) {
                        stats.totalMs += ms;
                        ++stats.samples;
                        stats.maximumMs = std::max(stats.maximumMs, ms);
                        recent[recentCount++ % recent.size()] = ms;
                    }
                }
                slot.queued = false;
            }
    }
    void beginFrame() {
        if (!get64)
            return;
        poll();
        current = -1;
        for (unsigned i = 0; i < slots.size(); ++i)
            if (!slots[i].queued) {
                current = int(i);
                slots[i].mask = 0;
                slots[i].valid = true;
                break;
            }
        if (current < 0)
            ++stats.skipped;
    }
    void beginEye(unsigned index) {
        if (current < 0 || index >= 2 || eye >= 0)
            return;
        eye = int(index);
        glBeginQuery(GL_TIME_ELAPSED_EXT, slots[current].ids[index]);
    }
    void endEye() {
        if (eye < 0)
            return;
        glEndQuery(GL_TIME_ELAPSED_EXT);
        slots[current].mask |= 1u << eye;
        eye = -1;
    }
    void endFrame() {
        endEye();
        if (current >= 0)
            slots[current].queued = slots[current].mask != 0;
        current = -1;
    }
    GpuTiming take() {
        auto out = stats;
        const auto count = std::min<size_t>(recentCount, recent.size());
        if (count) {
            auto sorted = recent;
            std::sort(sorted.begin(), sorted.begin() + count);
            out.p95Ms = sorted[size_t(std::ceil(count * .95)) - 1];
        }
        stats = {};
        recentCount = 0;
        return out;
    }
};
} // namespace rq
