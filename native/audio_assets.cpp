// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_assets.hpp"
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
namespace rq {
namespace {
uint16_t le16(const Bytes &b, size_t at) {
    b.check(at, 2);
    return uint16_t(b.data[at]) | uint16_t(b.data[at + 1]) << 8;
}
uint32_t le32(const Bytes &b, size_t at) {
    b.check(at, 4);
    return uint32_t(b.data[at]) | uint32_t(b.data[at + 1]) << 8 | uint32_t(b.data[at + 2]) << 16 |
           uint32_t(b.data[at + 3]) << 24;
}
bool tag(const Bytes &b, size_t at, const char *name) {
    b.check(at, 4);
    return std::memcmp(b.data.data() + at, name, 4) == 0;
}
std::string lower(std::string s) {
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool safeFilename(const std::string &s) {
    return s.size() > 4 && s.size() <= 128 && s.substr(s.size() - 4) == ".wav" &&
           s.find("..") == std::string::npos &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-") == std::string::npos;
}
} // namespace
PcmSound decodeOriginalWav(const Bytes &b) {
    if (b.data.size() < 12 || !tag(b, 0, "RIFF") || !tag(b, 8, "WAVE"))
        throw std::runtime_error("Unsupported WAV container");
    uint64_t end = uint64_t(le32(b, 4)) + 8;
    if (end < 12 || end > b.data.size())
        throw std::runtime_error("Truncated WAV container");
    PcmSound sound;
    bool format = false, data = false;
    size_t pcmOffset = 0, pcmBytes = 0;
    unsigned blockAlign = 0;
    for (uint64_t at = 12; at < end;) {
        if (end - at < 8)
            throw std::runtime_error("Truncated WAV chunk header");
        uint32_t size = le32(b, size_t(at + 4));
        uint64_t next = at + 8 + size + (size & 1);
        if (next > end)
            throw std::runtime_error("Truncated WAV chunk");
        size_t body = size_t(at + 8);
        if (tag(b, size_t(at), "fmt ")) {
            if (format || size < 16)
                throw std::runtime_error("Invalid WAV format chunk");
            format = true;
            sound.channels = le16(b, body + 2);
            sound.sampleRate = le32(b, body + 4);
            blockAlign = le16(b, body + 12);
            if (le16(b, body) != 1 || le16(b, body + 14) != 16 ||
                (sound.channels != 1 && sound.channels != 2) || sound.sampleRate < 8000 ||
                sound.sampleRate > 192000 || blockAlign != sound.channels * 2 ||
                le32(b, body + 8) != sound.sampleRate * blockAlign)
                throw std::runtime_error("Unsupported WAV sample format");
        } else if (tag(b, size_t(at), "data")) {
            if (data || size == 0 || size > 64 * 1024 * 1024)
                throw std::runtime_error("Invalid WAV sample data");
            data = true;
            pcmOffset = body;
            pcmBytes = size;
        }
        at = next;
    }
    if (!format || !data || pcmBytes % blockAlign)
        throw std::runtime_error("Missing or unaligned WAV samples");
    sound.samples.resize(pcmBytes / 2);
    for (size_t i = 0; i < sound.samples.size(); ++i)
        sound.samples[i] = int16_t(le16(b, pcmOffset + i * 2)) * (1.f / 32768.f);
    return sound;
}
std::vector<SoundMapEntry> parseOriginalSoundMap(const std::string &text) {
    if (text.size() > 1024 * 1024)
        throw std::runtime_error("Sound map exceeds size limit");
    std::istringstream input(text);
    std::vector<SoundMapEntry> entries;
    std::string line;
    int declared = -1;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        std::string name, flags;
        if (!(fields >> name) || name[0] == '#')
            continue;
        name = lower(name);
        if (name == "end.")
            break;
        if (name.rfind("numsounds=", 0) == 0 || name.rfind("numvoices=", 0) == 0) {
            auto value = name.substr(name.find('=') + 1);
            if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos ||
                value.size() > 5)
                throw std::runtime_error("Invalid sound map count");
            int count = std::stoi(value);
            if (count > 8192)
                throw std::runtime_error("Sound map count exceeds limit");
            if (name.rfind("numsounds=", 0) == 0) {
                if (declared != -1)
                    throw std::runtime_error("Duplicate sound map count");
                declared = count;
            }
            continue;
        }
        if (declared < 0 || entries.size() >= 8192 || !safeFilename(name))
            throw std::runtime_error("Invalid sound map filename");
        fields >> flags;
        // Duplicate filenames intentionally occupy separate original sound IDs.
        entries.push_back({name, lower(flags) == "loop"});
    }
    if (declared < 1 || entries.size() != size_t(declared))
        throw std::runtime_error("Sound map entry count mismatch");
    return entries;
}
std::vector<SoundMapEntry> readOriginalSoundMap(const std::string &dataDirectory) {
    auto bytes = Bytes::read(dataDirectory + "/sounds.map");
    return parseOriginalSoundMap(std::string(bytes.data.begin(), bytes.data.end()));
}
PcmSound loadOriginalSound(const std::string &dataDirectory, const SoundMapEntry &entry) {
    if (!safeFilename(entry.filename))
        throw std::runtime_error("Unsafe sound filename");
    for (const char *folder : {"22k", "22k/voice", "11k", "11k/voice", "music", "voice"}) {
        std::string path = dataDirectory + "/wavs/" + folder + "/" + entry.filename;
        std::ifstream probe(path, std::ios::binary);
        if (probe.good())
            return decodeOriginalWav(Bytes::read(path));
    }
    throw std::runtime_error("Missing original sound: " + entry.filename);
}
} // namespace rq
