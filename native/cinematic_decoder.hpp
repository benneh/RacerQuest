// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "cinematic_stream.hpp"
#include "cinematic_video.hpp"
#include "cinematic_audio.hpp"
namespace rq {
struct CinematicAudioBlock {
    uint64_t startSample=0; // Source-rate frame index within the continuous PCM stream.
    CinematicPcm pcm;
};
struct CinematicDecodedFrame {
    uint32_t index=0;
    uint64_t timeMicroseconds=0;
    // Empty means retain the last picture, not skip this frame's duration.
    std::vector<uint16_t> picture;
    std::vector<CinematicAudioBlock> audio;
};
// Synchronous bounded decode unit for a background worker. Never call next()
// from the OpenXR frame loop or audio callback: it reads/decompresses files.
class CinematicDecoder {
public:
    explicit CinematicDecoder(const std::string &path);
    const CinematicInfo &info()const{return stream.info();}
    uint64_t durationMicroseconds()const{return uint64_t(info().frames)*info().frameMicroseconds;}
    bool next(CinematicDecodedFrame &frame);
private:
    CinematicStream stream;
    CinematicVideo video;
    uint64_t nextAudioSample=0;
};
}
