// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "controller_model.hpp"
#include <algorithm>
namespace rq {
struct RuntimeGrip { ControllerModel model; Texture texture; Mat4 alignment; };
// Touch materials are opaque: their texture alpha stores roughness, but the scene
// shader discards low alpha, which would hide the buttons and triggers.
inline void makeOpaque(Texture &texture) {
    for (size_t i=3;i<texture.rgba.size();i+=4) texture.rgba[i]=255;
}
// Clear the symbol printed on a round cap so it does not show through the action
// label. The bounds are the cap's UV island; its unprinted crown supplies the colour.
inline void clearCapSymbol(Texture &texture, float u0, float v0, float u1, float v1) {
    const int x=int((u0+u1)*.5f*texture.width),y=int((v0+v1)*.5f*texture.height);
    const int reach=int(std::min((u1-u0)*texture.width,(v1-v0)*texture.height)*.25f);
    if (reach<1||x-reach<0||y-reach<0||x+reach>=texture.width||y+reach>=texture.height) return;
    std::array<uint8_t,4> cap;
    std::copy_n(texture.rgba.begin()+4*(size_t(y)*texture.width+x+reach),4,cap.begin());
    for (int py=-reach;py<=reach;++py) for (int px=-reach;px<=reach;++px)
        if (px*px+py*py<=reach*reach)
            std::copy(cap.begin(),cap.end(),texture.rgba.begin()+4*(size_t(y+py)*texture.width+x+px));
}
// The caps share the faceplate's exact colour. Lighten the crown and leave the outer
// ring dark, so each round control has a visible edge.
inline void raiseCap(Texture &texture, float u0, float v0, float u1, float v1) {
    const float x=(u0+u1)*.5f*texture.width,y=(v0+v1)*.5f*texture.height;
    const float reach=std::min((u1-u0)*texture.width,(v1-v0)*texture.height)*.5f*.8f;
    for (int py=std::max(0,int(y-reach));py<=std::min(texture.height-1,int(y+reach));++py)
        for (int px=std::max(0,int(x-reach));px<=std::min(texture.width-1,int(x+reach));++px) {
            const float dx=px+.5f-x,dy=py+.5f-y;
            if (dx*dx+dy*dy>reach*reach) continue;
            auto *p=texture.rgba.data()+4*(size_t(py)*texture.width+px);
            for (int c=0;c<3;++c) p[c]=uint8_t(std::min(255,p[c]+34));
        }
}
RuntimeGrip decodeRuntimeGrip(const std::vector<uint8_t>& glb);
}
