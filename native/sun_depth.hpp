// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <GLES3/gl3.h>
#include <array>
#include <cstdint>
#include <optional>
namespace rq {
struct SunDepthResult {uint64_t epoch=0,serial=0;int x=0,y=0;unsigned blocked=50;};
// Diagnostic readback path;the live candidate keeps visibility on the GPU.
// Fence polls use zero timeout,but issuing GL readback can still cost driver
// time. All methods run on the owning GLES thread;flush once at a boundary.
class SunDepthSampler {
    struct Slot {GLuint buffer=0;GLsync fence=nullptr;uint64_t epoch=0,serial=0;int x=0,y=0;};
    std::array<Slot,3> slots{};
    GLuint depth=0,depthFbo=0,mask=0,maskFbo=0,program=0,vao=0;
    int allocatedWidth=0,allocatedHeight=0;
    uint64_t activeEpoch=0,serial=0;
    std::optional<SunDepthResult> latest;
    void epoch(uint64_t value);
    void init(int width,int height);
  public:
    SunDepthSampler()=default;
    ~SunDepthSampler(){clear();}
    SunDepthSampler(const SunDepthSampler &)=delete;
    SunDepthSampler &operator=(const SunDepthSampler &)=delete;
    void clear(); // Must precede destruction of the owning GLES context.
    void prepare(int width,int height); // Compile/allocate during loading, before racing.
    std::optional<SunDepthResult> poll(uint64_t epoch);
    // x/y use a640x480virtual viewport, top-left origin. Samples keep the
    // original8x8angular footprint as the real eye resolution changes.
    // A full ring returns false rather than waiting or replacing a live PBO.
    bool enqueue(GLuint sourceFbo,int width,int height,int x,int y,uint64_t epoch);
    unsigned pending() const;
};
}
