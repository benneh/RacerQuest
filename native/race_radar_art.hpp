// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_radar.hpp"
#include "frontend_font.hpp"
#include "physics.hpp"
#include <array>
namespace rq {
struct RadarArtwork {FrontendFont font;Texture background;};
struct RadarBackground {bool visible=false;int x=232,y=60;float sx=15.625f,sy=3.90625f;std::array<uint8_t,4> colour{};};
RadarBackground originalRadarBackground(float alpha);
RadarArtwork loadOriginalRadarArtwork(const std::string &executable,const std::string &spriteBlock);
struct RadarGlyph {
    int x=0,y=0,offsetX=0,offsetY=0,width=0,height=0,u=0,v=0,flags=0,page=0;
    std::array<uint8_t,4> colour{};
};
//0x44ff30: consumes two RNG values when unpaused,even for an empty queue.
std::vector<RadarGlyph> originalRadarGlyphs(const RadarArtwork &,const std::vector<RadarDot> &,
                                         float alpha,bool paused,OriginalRandom &);
// Crop of original logical coordinates224..304,42..126 at4x resolution.
// Source glyphs/background are retained;sampling and VR placement are separate.
Texture renderOriginalRadar(const RadarArtwork &,const std::vector<RadarGlyph> &,float alpha);
Texture emptyRadarTexture();
// Eye in the animated cockpit part's coordinate frame (including rest-offset correction).
Mesh radarCockpitMesh(Vec3 cockpitLocalEye,float seatLift);
} // namespace rq
