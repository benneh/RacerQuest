// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <cstring>
namespace rq {
// Read only bounded table bytes from the owned executable, never executable code.
class AudioTables {
    Bytes bytes;
    size_t sections = 0;
    unsigned count = 0;
    uint32_t base = 0;
    uint16_t word(size_t at) const {
        return bytes.u8(at) | uint16_t(bytes.u8(at + 1)) << 8;
    }
    uint32_t dword(size_t at) const {
        return word(at) | uint32_t(word(at + 2)) << 16;
    }
    size_t offset(uint32_t va, unsigned size) const {
        if (va < base)
            throw std::runtime_error("Invalid audio table address");
        uint32_t rva = va - base;
        for (unsigned i = 0; i < count; ++i) {
            size_t s = sections + 40 * i;
            uint32_t start = dword(s + 12), length = dword(s + 16), raw = dword(s + 20);
            if (rva >= start && uint64_t(rva - start) + size <= length) {
                size_t result = size_t(raw) + (rva - start);
                bytes.check(result, size);
                return result;
            }
        }
        throw std::runtime_error("Audio table outside executable sections");
    }

  public:
    explicit AudioTables(const std::string &path) : bytes(Bytes::read(path)) {
        if (word(0) != 0x5a4d)
            throw std::runtime_error("Expected DOS header");
        size_t pe = dword(0x3c);
        if (dword(pe) != 0x4550 || word(pe + 4) != 0x14c || word(pe + 24) != 0x10b)
            throw std::runtime_error("Expected x86 PE audio tables");
        count = word(pe + 6);
        unsigned optional = word(pe + 20);
        if (count == 0 || count > 96 || optional < 32)
            throw std::runtime_error("Unsupported PE layout");
        base = dword(pe + 24 + 28);
        sections = pe + 24 + optional;
        bytes.check(sections, count * 40);
    }
    int16_t i16(uint32_t va) const {
        return int16_t(word(offset(va, 2)));
    }
    uint32_t u32(uint32_t va) const {
        return dword(offset(va, 4));
    }
    float f32(uint32_t va) const {
        uint32_t value = u32(va);
        float f;
        std::memcpy(&f, &value, sizeof(f));
        if (!std::isfinite(f))
            throw std::runtime_error("Invalid audio table float");
        return f;
    }
    std::string text(uint32_t va, unsigned limit = 32, bool filename = false) const {
        std::string out;
        for (unsigned i = 0; i < limit; ++i) {
            char c = char(bytes.u8(offset(va + i, 1)));
            if (!c)
                return out;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                  (filename && c == '.')))
                throw std::runtime_error("Invalid audio filename prefix");
            out += c;
        }
        throw std::runtime_error("Unterminated audio filename prefix");
    }
};
} // namespace rq
