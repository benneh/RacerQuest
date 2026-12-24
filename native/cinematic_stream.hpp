// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace rq {
struct CinematicInfo {
    uint32_t frames=0, width=0, height=0, frameMicroseconds=0;
    uint32_t sampleRate=0, channels=0;
};
struct CinematicPacket {
    enum class Kind { Video, Audio };
    Kind kind;
    std::vector<uint8_t> data;
};
struct CinematicFrame {
    uint32_t index=0;
    // Empty video frames retain the previous picture; audio may precede video.
    std::vector<CinematicPacket> packets;
};
// Streaming reader for the owned game's gzip-wrapped SANM (.znm) files.
// Payload decoding/playback is separate; no full-movie allocation or conversion.
class CinematicStream {
public:
    explicit CinematicStream(const std::string &path);
    ~CinematicStream();
    CinematicStream(const CinematicStream &)=delete;
    CinematicStream &operator=(const CinematicStream &)=delete;
    const CinematicInfo &info() const;
    bool next(CinematicFrame &frame);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
