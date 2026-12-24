// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
namespace rq {
// Shared by the GPU visibility diagnostic and forthcoming live sun shader.
// A640x480virtual viewport preserves the original angular sampling footprint.
// Integer mapping avoids resolution-dependent rounding at texel boundaries.
inline constexpr const char *sunVisibilityGlsl=R"(
int originalSunBlocked(highp sampler2D sourceDepth,ivec2 extent,ivec2 centre) {
    if(centre.x < -500)return 50;
    int count=0;
    for(int row=0;row<8;++row)for(int col=0;col<8;++col) {
        bool outside=col<12-centre.x||col>=632-centre.x||row<12-centre.y||row>=472-centre.y;
        if(outside){++count;continue;}
        ivec2 numerator=(2*(centre-ivec2(4)+ivec2(col,row))+ivec2(1))*extent;
        ivec2 pixel=numerator/ivec2(1280,960);pixel.y=extent.y-1-pixel.y;
        if(texelFetch(sourceDepth,pixel,0).r<1.)++count;
    }
    return count;
}
)";
}
