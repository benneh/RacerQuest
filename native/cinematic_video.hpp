// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
namespace rq {
// RGB565 SMUSH Bl16 decoder. One instance per movie, reused sequentially.
class CinematicVideo {
public:
    CinematicVideo(unsigned width,unsigned height);
    ~CinematicVideo();
    CinematicVideo(const CinematicVideo &)=delete;
    CinematicVideo &operator=(const CinematicVideo &)=delete;
    const std::vector<uint16_t> &decode(const std::vector<uint8_t> &packet);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
