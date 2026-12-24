// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_setup.hpp"
namespace rq {
struct FrontendAttractRules {
    struct Track { int model=-1,spline=-1; unsigned track=0,planet=0,favorite=0,extra=0; };
    std::array<Track,25> tracks;
    double randomScale=0;
};
FrontendAttractRules readFrontendAttractRules(const std::string &executable);
struct FrontendAttractPlan {
    unsigned selectedIndex=0;
    CourseRaceInfo course{};
    unsigned seconds=30,laps=3;
    int difficulty=0;
    bool mirror=false;
    uint32_t rosterSeed=0;
    std::vector<RosterEntry> roster;
};
// Original idle request (Hang+0x64 == 2), not the separate five-race ending path.
// Commits RNG only after a valid bounded plan; does not load assets/start a race.
FrontendAttractPlan planFrontendAttract(const FrontendAttractRules &,OriginalRandom &,
    unsigned laps,bool tournament,bool mirror,unsigned difficultySetting);
// Only the original Splash expiry decision. Timer registration, input resets,
// VR visibility/focus and demo presentation belong to the caller.
bool requestFrontendAttract(float &countdown,int &fade,int &hangRequest);
}
