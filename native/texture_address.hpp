// SPDX-License-Identifier: AGPL-3.0-or-later
// PC texture tile addressing and packed-mip layout; see SW_RACER_RE renderer_hook.cpp.
#pragma once
#include "racer_data.hpp"
namespace rq {
inline uint32_t courseTileFlags(const Bytes &model, uint32_t descriptor) {
    const auto spec = model.u32(descriptor + 28);
    // Retail leaves tile-spec words unswapped while swapping the descriptor.
    return spec ? uint32_t(model.u8(spec)) | (uint32_t(model.u8(spec + 1)) << 8) |
                      (uint32_t(model.u8(spec + 2)) << 16) | (uint32_t(model.u8(spec + 3)) << 24)
                : 0;
}
inline void prepareCourseTexture(Texture &texture, uint32_t flags, bool packedMip) {
    const int width = texture.width, height = texture.height;
    if (width <= 0 || height <= 0 || texture.rgba.size() != size_t(width) * height * 4)
        throw std::runtime_error("Invalid course texture buffer");
    const auto original = std::move(texture.rgba);
    const bool mirrorS = (flags & 0x10000000) != 0, mirrorT = (flags & 0x01000000) != 0;
    texture.mirror = {float(mirrorS), float(mirrorT)};
    // Packs redraw these twelve block-swapped textures from their scrambled rows, so the
    // pictures are unusable. Keep the original texture for them.
    if (packedMip && width % 16 == 0)
        texture.hd = nullptr;
    if (texture.hd) {
        texture.hd->mirrorS = mirrorS;
        texture.hd->mirrorT = mirrorT;
    }
    texture.width = width * (mirrorS ? 2 : 1);
    texture.height = height * (mirrorT ? 2 : 1);
    texture.clampS = (flags & 0x20000000) != 0;
    texture.clampT = (flags & 0x02000000) != 0;
    texture.rgba.resize(size_t(texture.width) * texture.height * 4);
    for (int y = 0; y < texture.height; ++y)
        for (int x = 0; x < texture.width; ++x) {
            int sx = x < width ? x : 2 * width - 1 - x, sy = y < height ? y : 2 * height - 1 - y;
            // The original base tile swaps adjacent eight-texel blocks on odd rows.
            if (packedMip && width % 16 == 0 && sy % 2)
                sx ^= 8;
            for (unsigned c = 0; c < 4; ++c)
                texture.rgba[(size_t(y) * texture.width + x) * 4 + c] =
                    original[(size_t(sy) * width + sx) * 4 + c];
        }
}
} // namespace rq
