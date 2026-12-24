// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend_font.hpp"
namespace rq {
void FrontendHorizontalAxis::advance(bool left,bool right,float dt) {
    if(!std::isfinite(dt)||dt<0||dt>10||!std::isfinite(leftAlpha)||!std::isfinite(rightAlpha)||leftAlpha<0||rightAlpha<0||leftAlpha>255||rightAlpha>255)
        throw std::runtime_error("Invalid horizontal menu axis state");
    constexpr float speed=838.2000122070312f;
    leftAlpha=std::clamp(float(double(leftAlpha)+double(left?speed:-speed)*dt),0.f,254.f);
    rightAlpha=std::clamp(float(double(rightAlpha)+double(right?speed:-speed)*dt),0.f,254.f);
}
std::vector<FrontendStatDraw> FrontendHorizontalAxis::draws(int y,bool leftHeld,bool rightHeld) const {
    if(!std::isfinite(leftAlpha)||!std::isfinite(rightAlpha)||leftAlpha<0||rightAlpha<0||leftAlpha>255||rightAlpha>255||y<0||y>240)
        throw std::runtime_error("Invalid horizontal menu axis drawing");
    const std::array<uint8_t,4> gold{163,190,17,254},left{50,255,255,uint8_t(leftAlpha)},right{50,255,255,uint8_t(rightAlpha)},lit{50,255,255,254};
    std::vector<FrontendStatDraw> result{{174,4,19,y-14,1,1,gold},{173,3,22,y-7,1,1,left},
        {171,1,267,y-14,1,1,gold},{170,0,274,y-7,1,1,right},{176,6,48,y-4,73,1,gold}};
    if(rightHeld)result.push_back({172,2,232,y-19,1,1,lit});
    if(leftHeld)result.push_back({175,5,12,y-19,1,1,lit});return result;
}
FrontendHorizontalAxisArtwork loadFrontendHorizontalAxis(const std::string &path) {
    FrontendHorizontalAxisArtwork art;const auto block=Bytes::read(path);const unsigned ids[]{83,85,82,83,85,82,84};
    for(unsigned slot=0;slot<7;++slot) {
        auto &image=art.sprites[slot];image=decodeFrontendIntensitySprite(block.asset(ids[slot],1,0),true);
        if(slot>=3&&slot<=5)for(int y=0;y<image.height;++y)for(int x=0;x<image.width/2;++x)
            for(unsigned c=0;c<4;++c)std::swap(image.rgba[(y*image.width+x)*4+c],image.rgba[(y*image.width+image.width-1-x)*4+c]);
    }
    return art;
}
}
