// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "race_rules.hpp"
#include <vector>
namespace rq {
struct StandingRacer {
    RaceScore score;
    LapGate progress;
    uint32_t flags0 = 0;
    int rank = -1;
    float gapToLeader = 0, gapToPacer = 0, gapToLocal1 = 0, gapToLocal2 = 0;
};
// Retail 0x45d410 / 0x45d480: wrap-corrected lap progress and finish-time sort key.
float originalRacerProgress(const RaceScore &score, const LapGate &progress);
float originalRacerRankValue(const RaceScore &score, const LapGate &progress);
// Retail 0x45d4a0. Local indices are -1 when absent; at most 20 racers.
// A zero-progress racer retains its gap fields and receives rank -1, as in retail.
void updateOriginalStandings(std::vector<StandingRacer> &racers, int laps, int local1, int local2 = -1);
struct FinalRaceResult {
    unsigned source=0;
    RaceScore score;
    int position=-1;
    bool estimated=false;
};
struct FinalRaceResults {
    std::vector<FinalRaceResult> rows;
    int localPlace=-1; // Frozen before the tournament tie pass, as in retail.
};
// Immutable post-race copy. Judge F2 extrapolates unfinished totals at local
// finish; ResultsMenu then sanitizes, sorts and shares equal-time positions.
FinalRaceResults makeOriginalRaceResults(const std::vector<StandingRacer> &,int laps,int local,bool tournament);
} // namespace rq
