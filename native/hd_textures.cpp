// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hd_textures.hpp"
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
namespace rq {
namespace {
constexpr size_t headerBytes = 32, entryBytes = 24;
std::mutex selectionLock;
std::shared_ptr<const HdTexturePack> selectedPack;
unsigned selectedLimit = 0;
template <class T> T little(const uint8_t *p) {
    T value;
    std::memcpy(&value, p, sizeof value); // Every supported headset is little-endian.
    return value;
}
size_t levelBytes(uint32_t width, uint32_t height) { return size_t(width / 4) * (height / 4) * 16; }
// AstcEncoder writes 4x4 weight grids of 3 or 2 bits from the last bit backwards, or a constant
// colour. Reordering the weights mirrors a block without decoding it.
void mirrorBlock(const uint8_t *from, uint8_t *to, bool s, bool t) {
    std::memcpy(to, from, 16);
    const unsigned mode = little<uint16_t>(from) & 0x7ff;
    if (mode != 0x53 && mode != 0x42)
        return;
    const unsigned step = mode == 0x53 ? 3 : 2;
    const uint64_t high = little<uint64_t>(from + 8), mask = (1u << step) - 1;
    uint64_t out = high & (~uint64_t(0) >> (16 * step));
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned source = i ^ (s ? 3 : 0) ^ (t ? 12 : 0);
        out |= (high >> (64 - (source + 1) * step) & mask) << (64 - (i + 1) * step);
    }
    std::memcpy(to + 8, &out, 8);
}
} // namespace
HdTexturePack::~HdTexturePack() {
    if (map)
        munmap(const_cast<uint8_t *>(map), size);
}
std::shared_ptr<const HdTexturePack> HdTexturePack::open(const std::string &path) {
    std::shared_ptr<HdTexturePack> pack(new HdTexturePack);
    const int file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0)
        throw std::runtime_error("Cannot open the HD texture pack");
    struct stat info {};
    void *mapped = MAP_FAILED;
    if (!fstat(file, &info) && info.st_size >= off_t(headerBytes))
        mapped = mmap(nullptr, size_t(info.st_size), PROT_READ, MAP_PRIVATE, file, 0);
    ::close(file);
    if (mapped == MAP_FAILED)
        throw std::runtime_error("Cannot read the HD texture pack");
    pack->map = static_cast<const uint8_t *>(mapped);
    pack->size = size_t(info.st_size);
    const auto *p = pack->map;
    pack->packScale = little<uint32_t>(p + 8);
    const uint32_t count = little<uint32_t>(p + 12);
    if (std::memcmp(p, "RQHD", 4) || little<uint32_t>(p + 4) != 1 || pack->packScale < 2 ||
        pack->packScale > 64 || count > 4096 || headerBytes + count * entryBytes > pack->size ||
        little<uint64_t>(p + 16) != pack->size)
        throw std::runtime_error("The HD texture pack is damaged. Add it again");
    pack->entries.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        const auto *at = p + headerBytes + i * entryBytes;
        Entry e;
        e.offset = little<uint64_t>(at);
        e.width = little<uint32_t>(at + 8);
        e.height = little<uint32_t>(at + 12);
        e.levels = little<uint32_t>(at + 16);
        e.bytes = little<uint32_t>(at + 20);
        if (!e.levels)
            continue;
        size_t needed = 0;
        bool valid = e.levels <= 12 && e.width <= 4096 && e.height <= 4096;
        for (uint32_t n = 0; valid && n < e.levels; ++n) {
            const uint32_t w = e.width >> n, h = e.height >> n;
            valid = w >= 4 && h >= 4 && w % 4 == 0 && h % 4 == 0;
            needed += levelBytes(w, h);
        }
        if (!valid || needed != e.bytes || e.offset > pack->size || e.bytes > pack->size - e.offset)
            throw std::runtime_error("The HD texture pack is damaged. Add it again");
        pack->entries[i] = e;
    }
    return pack;
}
const HdTexturePack::Entry *HdTexturePack::entry(unsigned id) const {
    return id < entries.size() && entries[id].levels ? &entries[id] : nullptr;
}
HdTexture::Level HdTexture::level(unsigned index) const {
    const unsigned wanted = firstLevel + index;
    if (!pack || wanted >= entry.levels)
        throw std::runtime_error("Invalid HD texture level");
    const uint8_t *source = pack->bytes(entry);
    for (unsigned n = 0; n < wanted; ++n)
        source += levelBytes(entry.width >> n, entry.height >> n);
    const int width = int(entry.width >> wanted), height = int(entry.height >> wanted);
    Level out;
    out.width = width * (mirrorS ? 2 : 1);
    out.height = height * (mirrorT ? 2 : 1);
    if (!mirrorS && !mirrorT) {
        out.blocks.assign(source, source + levelBytes(width, height));
        return out;
    }
    const int across = width / 4, down = height / 4, wide = out.width / 4, tall = out.height / 4;
    out.blocks.resize(size_t(wide) * tall * 16);
    for (int y = 0; y < tall; ++y)
        for (int x = 0; x < wide; ++x) {
            const bool s = x >= across, t = y >= down;
            const int fromX = s ? 2 * across - 1 - x : x, fromY = t ? 2 * down - 1 - y : y;
            mirrorBlock(source + (size_t(fromY) * across + fromX) * 16,
                        out.blocks.data() + (size_t(y) * wide + x) * 16, s, t);
        }
    return out;
}
void selectHdTextures(std::shared_ptr<const HdTexturePack> pack, unsigned scaleLimit) {
    std::lock_guard<std::mutex> hold(selectionLock);
    selectedPack = scaleLimit >= 2 ? std::move(pack) : nullptr;
    selectedLimit = scaleLimit;
}
std::shared_ptr<HdTexture> findHdTexture(int id, int width, int height) {
    std::shared_ptr<const HdTexturePack> pack;
    unsigned limit;
    {
        std::lock_guard<std::mutex> hold(selectionLock);
        pack = selectedPack;
        limit = selectedLimit;
    }
    const auto *entry = pack && id >= 0 ? pack->entry(unsigned(id)) : nullptr;
    if (!entry || width <= 0 || height <= 0 || entry->width % width || entry->height % height)
        return nullptr;
    unsigned scale = entry->width / unsigned(width);
    if (scale < 2 || scale != entry->height / unsigned(height))
        return nullptr;
    auto result = std::make_shared<HdTexture>();
    result->entry = *entry;
    while (scale > limit && result->firstLevel + 1 < entry->levels) {
        scale /= 2;
        ++result->firstLevel;
    }
    result->pack = std::move(pack);
    return result;
}
} // namespace rq
