// SPDX-License-Identifier: AGPL-3.0-or-later
// Player-supplied HD textures, prepared by HdTexturePack.java. The original pixels stay in
// Texture::rgba, so every rule that reads them is unchanged; only the GPU upload differs.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace rq {
class HdTexturePack {
public:
    struct Entry {
        uint64_t offset = 0;
        uint32_t width = 0, height = 0, levels = 0, bytes = 0;
    };
    // Throws if the file is missing, damaged or from another version.
    static std::shared_ptr<const HdTexturePack> open(const std::string &path);
    ~HdTexturePack();
    HdTexturePack(const HdTexturePack &) = delete;
    HdTexturePack &operator=(const HdTexturePack &) = delete;
    unsigned scale() const { return packScale; }
    const Entry *entry(unsigned id) const;
    const uint8_t *bytes(const Entry &entry) const { return map + entry.offset; }

private:
    HdTexturePack() = default;
    const uint8_t *map = nullptr;
    size_t size = 0;
    unsigned packScale = 0;
    std::vector<Entry> entries;
};
struct HdTexture {
    std::shared_ptr<const HdTexturePack> pack;
    HdTexturePack::Entry entry;
    unsigned firstLevel = 0;
    bool mirrorS = false, mirrorT = false;
    bool alphaFromIntensity = false;
    struct Level {
        int width = 0, height = 0;
        std::vector<uint8_t> blocks;
    };
    unsigned levelCount() const { return entry.levels - firstLevel; }
    // Compressed ASTC 4x4 blocks, doubled for mirrored sides like the original pixels.
    Level level(unsigned index) const;
};
// Process-wide choice, read by the background loaders. A null pack or a limit below 2 is "off".
void selectHdTextures(std::shared_ptr<const HdTexturePack> pack, unsigned scaleLimit);
// Null when this texture has no HD version of the same shape.
std::shared_ptr<HdTexture> findHdTexture(int id, int width, int height);
} // namespace rq
