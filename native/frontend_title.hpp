// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
namespace rq {
Texture decodeFrontendTga(const Bytes &);
struct FrontendTitleSprite {
    unsigned slot=0;int x=0,y=0;float sx=1,sy=1;
    std::array<uint8_t,4> colour{255,255,255,254};uint32_t flags=0x10000;
};
struct FrontendTitleFrame {std::vector<FrontendTitleSprite> sprites;std::array<bool,2> overlays{};};
struct FrontendTitleTimeline {
    float slide=2,episode=1,racer=1;
    void advance(float dt);
    FrontendTitleFrame frame(unsigned page=11,bool alternate=false) const;
};
struct FrontendTitleArtwork {
    // Slot77alternate settings backdrop,78/79profile backdrops,80title,
    // 81EpisodeI,82Star,83Wars,84Racer. Original sprite coordinates retained.
    std::array<Texture,8> sprites;
};
FrontendTitleArtwork loadFrontendTitleArtwork(const std::string &imagesDirectory);
}
