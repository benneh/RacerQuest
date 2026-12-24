// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "ai.hpp"
namespace rq {
// Score ownership and track-favorite flag are independent of starting grid slot.
struct RacerOwnership {
    bool local = false, favorite = false;
};
struct SpawnOrder {
    std::vector<int> order;
    std::vector<int> aiOrdinal;
};
struct RosterEntry {
    unsigned pilot = 0;
    RacerOwnership ownership;
};
// Original 0x45b7d0/0x45bab0 selection. Mode 0 is a local race; 1/2 are demo variants.
std::vector<RosterEntry> originalSinglePlayerRoster(unsigned selected, unsigned favorite, int count, int mode,
                                                    OriginalRandom &random);
SpawnOrder originalSpawnOrder(const std::vector<RacerOwnership> &racers, OriginalRandom &random);
// Original 0x465840: grid slots alternate four/three-wide rows behind the start.
RoutePose originalGridPose(const RoutePose &start, int count, int slot);
// Init (0x475ad0) casts 40 units down from the authored grid position.
// A missed ray returns -1 and still receives this height adjustment.
float originalGridHeight(float startZ, float hoverHeight, float rayDistance);
// AI portion of 0x475ad0. Ordinal -1 denotes local/favorite, not a grid position.
void initializeOriginalAi(AutopilotState &autopilot, AiPacingState &pacing, int ordinal);
} // namespace rq
