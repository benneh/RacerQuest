// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace rq {
// The original single-player race HUD: 0x460950 (timer, lap, position, speed),
// 0x4603f0 (frame), 0x45fe70 (boost dial) and 0x4611f0 (engine panel).
// Coordinates are the original 320x240 screen; VR placement is separate.
struct RaceHudLabels {
    std::string lapTime,newRecord,finalLap,time,lap,position,boost,fire,overheat,temperature,warning,repairing,repair;
};
RaceHudLabels readRaceHudLabels(const std::string &executable);

struct RaceHudInput {
    double dt=0;
    bool paused=false;
    // False holds the blink phase and random shimmer. The original changed both on
    // every frame, which is uncomfortable and unsafe at headset refresh rates.
    bool blink=true;
    uint32_t flags0=0,flags1=0;
    int boostStage=0;
    float boostCharge=0,temperature=100,speed=0,maxSpeed=1;
    std::array<float,6> damage{};
    int position=0,racers=1,laps=1,completed=0;
    float totalTime=0,currentLap=0,lastLap=0,bestLap=3000;
    bool boostHint=false; // First course only.
};
struct RaceHudState {
    float dialLight=0,dial=0,heatDial=0;
    float slide=0,velocity=0,hold=1,pulse=1,repairTime=0;
    float hitFlash=0;
    std::array<uint32_t,6> status{};
    unsigned hintFrames=0;
    OriginalRandom random,held;
};
struct RaceHudSprite {int slot=0,x=0,y=0;float sx=1,sy=1;std::array<uint8_t,4> colour{};};
struct RaceHudText {
    int x=0,y=0;
    bool timed=false; // `text` holds only markup; the time is appended when drawn.
    float seconds=0;
    std::array<uint8_t,4> colour{};
    std::string text;
};
struct RaceHudFrame {std::vector<RaceHudSprite> sprites;std::vector<RaceHudText> texts;};
RaceHudFrame advanceRaceHud(RaceHudState &,const RaceHudInput &,const RaceHudLabels &);
// The large FINAL LAP message inside 0x460950, for two seconds as the last lap starts.
// Returns false when it is not due. advanceRaceHud includes the same message.
bool originalFinalLapMessage(const RaceHudInput &,const RaceHudLabels &,OriginalRandom &,RaceHudText &);

// The sprite branch of the countdown lights (0x462da0): the symbols for 3, 2 and 1.
// Each starts at double size and shrinks away over its second. Its sound is
// updateOriginalCountdownSound, which uses the same time windows.
struct RaceCountdownSymbol {int number=0;float size=0;std::array<uint8_t,4> colour{};}; // Number 0 draws nothing.
// Changes when the original would draw its next frame. It has no frame limiter: every frame
// waits for the monitor (Flip at 0x489aeb, default refresh rate), so this is 60 a second.
int originalCountdownFrame(float time);
RaceCountdownSymbol originalCountdownSymbol(uint32_t clockFlags,float time,bool paused,OriginalRandom &);
} // namespace rq
