// SPDX-License-Identifier: AGPL-3.0-or-later
// Authored combiner/render-mode interpretation follows SW_RACER_RE/n64_shader.*.
#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
namespace rq {
struct CourseMaterial {
    // 0: existing non-course shading; 1: shade; 2: texture*shade, shade alpha;
    // 3: texture*shade, texture alpha; 4: texture*shade*primitive, shade alpha;
    // 5: texture*shade, texture alpha*primitive alpha; 6: mode4 with texture alpha;
    // 7: primitive RGB, texture alpha*primitive alpha;
    // 8: primitive RGB, shade alpha*texture alpha*primitive alpha (front-end hologram);
    // 9: shade*primitive RGB, same alpha (planet cloud layer);
    // 10: primitive RGB, shade alpha*primitive alpha (track-preview lines).
    // 11: texture*primitive RGBA (shop environment glow).
    // 12: primitive RGB, inverse texture alpha*primitive alpha (floor shadow).
    int mode = 0;
    bool blend = false, cutout = false, depthWrite = true, depthTest = true;
    std::array<float, 3> primitive{{1, 1, 1}};
    float primitiveAlpha = 1;
};
inline CourseMaterial decodeCourseMaterial(const std::array<uint32_t, 4> &c, uint32_t render,
                                           std::array<uint8_t, 4> primitive) {
    CourseMaterial result;
    if (c == std::array<uint32_t, 4>{0x1f1f1f04, 0x07070704, 0x1f1f1f04, 0x07070704})
        result.mode = 1;
    else if (c == std::array<uint32_t, 4>{0x011f041f, 0x07070704, 0x1f1f1f00, 0x07070700} ||
             c == std::array<uint32_t, 4>{0x02010d01, 0x02010001, 0x001f041f, 0x07070704} ||
             c == std::array<uint32_t, 4>{0x011f041f, 0x07070704, 0x011f041f, 0x07070704})
        result.mode = 2;
    else if (c == std::array<uint32_t, 4>{0x011f041f, 0x07070701, 0x1f1f1f00, 0x07070700})
        result.mode = 3;
    else if (c == std::array<uint32_t, 4>{0x011f041f, 0x07070704, 0x001f031f, 0x07070704})
        result.mode = 4;
    else if (c == std::array<uint32_t, 4>{0x011f041f, 0x01070307, 0x1f1f1f00, 0x07070700})
        result.mode = 5;
    else if (c == std::array<uint32_t, 4>{0x011f041f, 0x07070701, 0x001f031f, 0x07070700})
        result.mode = 6;
    else if (c == std::array<uint32_t, 4>{0x1f1f1f03, 0x03070107, 0x1f1f1f00, 0x07070700} ||
             c == std::array<uint32_t, 4>{0x1f1f1f03, 0x01070307, 0x1f1f1f00, 0x07070700})
        result.mode = 7; // Primitive RGB, texture alpha * primitive alpha (spark spray).
    else if (c == std::array<uint32_t, 4>{0x1f1f1f03, 0x04070107, 0x1f1f1f00, 0x00070307})
        result.mode = 8;
    else if (c == std::array<uint32_t, 4>{0x041f031f, 0x01070407, 0x1f1f1f00, 0x00070307})
        result.mode = 9;
    else if (c == std::array<uint32_t, 4>{0x1f1f1f03, 0x03070407, 0x1f1f1f00, 0x07070700})
        result.mode = 10;
    else if (c == std::array<uint32_t, 4>{0x011f031f, 0x01070307, 0x1f1f1f00, 0x07070700})
        result.mode = 11;
    else if (c == std::array<uint32_t, 4>{0x1f1f1f03, 0x07030103, 0x1f1f1f00, 0x07070700})
        result.mode = 12;
    else
        throw std::runtime_error("Unsupported course color combiner");
    const unsigned p = (render >> 28) & 3, a = (render >> 24) & 3, m = (render >> 20) & 3,
                   b = (render >> 16) & 3;
    const bool opaqueSky = p == 0 && a == 3 && m == 0 && b == 2;
    if (!opaqueSky && (p || a || m != 1 || b > 1))
        throw std::runtime_error("Unsupported course blend mode");
    result.blend = !opaqueSky && b == 0;
    // Depth writing is independent of blending (cutout foliage also writes depth).
    result.depthTest = (render & 0x10) != 0;
    result.depthWrite = (render & 0x20) != 0;
    result.cutout = (render & 3) || (render & 0x1000);
    for (unsigned i = 0; i < 3; ++i)
        result.primitive[i] = primitive[i] / 255.f;
    result.primitiveAlpha = primitive[3] / 255.f;
    return result;
}
} // namespace rq
