// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_hud.hpp"
#include "frontend_font.hpp"
#include <map>
#include <utility>
namespace rq {
// The player's own HUD sprites and font glyphs, enlarged into one texture.
struct RaceHudArtwork {
    struct Image {float u0=0,v0=0,u1=0,v1=0;int width=0,height=0;};
    RaceHudLabels labels;
    FrontendFonts fonts;
    std::array<Image,35> slots{};
    std::array<Image,3> countdown{}; // The symbols for 1, 2 and 3.
    std::map<std::pair<unsigned,unsigned char>,Image> glyphs;
    Texture atlas;
};
RaceHudArtwork loadRaceHudArtwork(const std::string &executable,const std::string &spriteBlock);
Texture decodeRaceHudEngineSprite(const Bytes &asset); // Format 2,0: 16-colour palette.

// A gently curved screen fixed to the seat, facing it, in real metres.
constexpr float raceHudDistance=1.8f,raceHudWidthDegrees=58;
constexpr unsigned raceHudQuads=768;
// The lap/time/position bar sits above the track view, tilted to face the seat.
constexpr float raceHudBarDegrees=36,raceHudBarCentre=32;
// The speed dial and engine panel are turned outwards, clear of the track ahead.
constexpr float raceHudSideDegrees=14;
Vec3 raceHudPoint(float x,float y,bool bar=false,float asideDegrees=0);
// Indexed quads (0,1,2,0,2,3). Returns the number of quads written.
unsigned buildRaceHudVertices(const RaceHudArtwork &,const RaceHudFrame &,const RaceHudState &,std::vector<Vertex> &);
Mesh raceHudBuffer(unsigned quads=raceHudQuads); // Empty mesh with room for this many quads.
constexpr unsigned raceCountdownQuads=128; // One countdown symbol, or the final lap message.
unsigned buildRaceMessageVertices(const RaceHudArtwork &,const RaceHudText &,std::vector<Vertex> &);
unsigned buildRaceCountdownVertices(const RaceHudArtwork &,const RaceCountdownSymbol &,std::vector<Vertex> &);
Mesh raceHudMapMesh();  // The original map position, for renderOriginalRadar's texture.
} // namespace rq
