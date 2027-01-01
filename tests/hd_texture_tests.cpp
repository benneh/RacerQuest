// SPDX-License-Identifier: AGPL-3.0-or-later
// Texture pack validation, 4x/8x choice and mirrored blocks. Argument: a scratch file path.
#include "hd_textures.hpp"
#include "racer_data.hpp"
#include "texture_address.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
using namespace rq;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
template <class T> static void put(std::vector<uint8_t> &out, size_t at, T value) {
    std::memcpy(out.data() + at, &value, sizeof value);
}
static unsigned weightAt(const uint8_t *block, unsigned i, unsigned step) {
    unsigned value = 0;
    for (unsigned b = 0; b < step; ++b) {
        const unsigned bit = 127 - (i * step + b);
        value |= unsigned(block[bit / 8] >> (bit % 8) & 1) << b;
    }
    return value;
}
int main(int argc, char **argv) try {
    require(argc == 2, "Pass a scratch file path");
    const std::string path = argv[1];
    // One 64x32 picture for an 8x4 original: levels 64x32, 32x16 and 16x8, then 8x4.
    const uint32_t count = 3;
    const size_t table = 32 + count * 24, blocks = 16 * 8 + 8 * 4 + 4 * 2 + 2 * 1;
    std::vector<uint8_t> file(table + blocks * 16);
    std::memcpy(file.data(), "RQHD", 4);
    put<uint32_t>(file, 4, 1); put<uint32_t>(file, 8, 8); put<uint32_t>(file, 12, count);
    put<uint64_t>(file, 16, file.size());
    const size_t entry = 32 + 24;
    put<uint64_t>(file, entry, table); put<uint32_t>(file, entry + 8, 64); put<uint32_t>(file, entry + 12, 32);
    put<uint32_t>(file, entry + 16, 4); put<uint32_t>(file, entry + 20, uint32_t(blocks * 16));
    for (size_t i = 0; i < blocks; ++i) {
        const size_t at = table + i * 16;
        put<uint64_t>(file, at, uint64_t(i % 2 ? 0x42 : 0x53) | uint64_t(i) << 17);
        put<uint64_t>(file, at + 8, 0x9e3779b97f4a7c15ull * (i + 1));
    }
    const auto write = [&](const std::vector<uint8_t> &data) {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
    };
    write(file);
    const auto pack = HdTexturePack::open(path);
    require(pack->scale() == 8 && pack->entry(1) && !pack->entry(0) && !pack->entry(99), "Pack table differs");
    require(!findHdTexture(1, 8, 4), "Textures are used before a pack is selected");
    selectHdTextures(pack, 8);
    auto full = findHdTexture(1, 8, 4);
    require(full && full->level(0).width == 64 && full->levelCount() == 4, "8x choice differs");
    require(!findHdTexture(1, 8, 8) && !findHdTexture(1, 7, 4) && !findHdTexture(0, 8, 4) && !findHdTexture(-1, 8, 4),
            "A texture of another shape was replaced");
    selectHdTextures(pack, 4);
    auto half = findHdTexture(1, 8, 4);
    require(half && half->level(0).width == 32 && half->level(0).height == 16 && half->levelCount() == 3, "4x choice differs");
    require(half->level(0).blocks == full->level(1).blocks, "4x does not use the second level");
    selectHdTextures(pack, 0);
    require(!findHdTexture(1, 8, 4), "Off still replaces textures");
    // Every texel of a mirrored picture must carry its source weight and end colours.
    for (int flags = 1; flags < 4; ++flags) {
        HdTexture mirrored = *full;
        mirrored.mirrorS = flags & 1; mirrored.mirrorT = flags & 2;
        for (unsigned n = 0; n < 4; ++n) {
            const auto from = full->level(n), to = mirrored.level(n);
            require(to.width == from.width * (mirrored.mirrorS ? 2 : 1) && to.height == from.height * (mirrored.mirrorT ? 2 : 1),
                    "Mirrored size differs");
            for (int y = 0; y < to.height; ++y)
                for (int x = 0; x < to.width; ++x) {
                    const int sx = x < from.width ? x : 2 * from.width - 1 - x, sy = y < from.height ? y : 2 * from.height - 1 - y;
                    const auto *a = from.blocks.data() + (size_t(sy / 4) * (from.width / 4) + sx / 4) * 16;
                    const auto *b = to.blocks.data() + (size_t(y / 4) * (to.width / 4) + x / 4) * 16;
                    const unsigned step = (a[0] & 0x7f) == 0x53 ? 3 : 2;
                    require(!std::memcmp(a, b, 8), "Mirrored block lost its colours");
                    require(weightAt(a, unsigned(sy % 4 * 4 + sx % 4), step) == weightAt(b, unsigned(y % 4 * 4 + x % 4), step),
                            "Mirrored texel differs");
                }
        }
    }
    // Block-swapped originals keep their own pixels; ordinary ones take the mirror flags.
    selectHdTextures(pack, 8);
    Texture plain; plain.width = 16; plain.height = 4; plain.rgba.assign(16 * 4 * 4, 9);
    plain.hd = findHdTexture(1, 8, 4);
    Texture swapped = plain;
    prepareCourseTexture(swapped, 0, true);
    require(!swapped.hd, "A block-swapped texture kept its scrambled replacement");
    prepareCourseTexture(plain, 0x10000000, false);
    require(plain.hd && plain.hd->mirrorS && !plain.hd->mirrorT && plain.width == 32, "Mirror flags were lost");
    // Damaged files must be refused, never read out of bounds.
    const std::function<void(std::vector<uint8_t> &)> damage[] = {
        [](auto &f) { f[0] = 'X'; }, [](auto &f) { put<uint32_t>(f, 4, 2); }, [](auto &f) { f.resize(f.size() - 16); },
        [](auto &f) { put<uint32_t>(f, 12, 4000); }, [&](auto &f) { put<uint64_t>(f, entry, f.size() - 16); },
        [&](auto &f) { put<uint64_t>(f, entry, ~uint64_t(0) - 8); }, [&](auto &f) { put<uint32_t>(f, entry + 8, 62); },
        [&](auto &f) { put<uint32_t>(f, entry + 16, 9); }, [](auto &f) { f.resize(8); }};
    for (const auto &change : damage) {
        auto bad = file;
        change(bad);
        std::remove(path.c_str()); // The open pack above keeps its own mapping.
        write(bad);
        bool refused = false;
        try { HdTexturePack::open(path); } catch (const std::exception &) { refused = true; }
        require(refused, "A damaged pack was accepted");
    }
    std::remove(path.c_str());
    std::cout << "HD texture tests passed: 8x, 4x and off, shape checks, mirrored blocks, block-swapped originals, damaged packs\n";
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
