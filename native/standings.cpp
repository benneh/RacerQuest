// SPDX-License-Identifier: AGPL-3.0-or-later
#include "standings.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
double resultsProgress(const RaceScore &score,const LapGate &p) {
    if(score.flags&2)return 10000.-double(score.totalTime);
    double wrap=std::abs(double(p.maximum)-p.current);if(wrap>.5)wrap=1-wrap;
    return std::max(0.,double(score.completedLaps)+p.maximum-wrap);
}
}
FinalRaceResults makeOriginalRaceResults(const std::vector<StandingRacer> &racers,int laps,int local,bool tournament) {
    if(racers.empty()||racers.size()>20||laps<1||laps>5||local<0||unsigned(local)>=racers.size()||
       !(racers[local].score.flags&2)||racers[local].rank<1||unsigned(racers[local].rank)>racers.size())
        throw std::invalid_argument("Finished race results unavailable");
    constexpr float empty=3599.99f;FinalRaceResults result;result.localPlace=racers[local].rank;
    auto sanitize=[&](float time){return !std::isfinite(time)||time<0||time>empty?empty:time;};
    for(unsigned i=0;i<racers.size();++i) {
        const auto &r=racers[i];if(r.rank< -1||r.rank>20)throw std::invalid_argument("Invalid result position");
        FinalRaceResult row;row.source=i;row.score=r.score;row.position=r.rank;
        const double progress=resultsProgress(r.score,r.progress);
        if(progress<double(laps)) {
            row.estimated=true;
            row.score.totalTime=progress>0?float(double(r.score.totalTime)/double(progress)*double(laps)):empty;
        }
        row.score.totalTime=sanitize(row.score.totalTime);
        for(int lap=0;lap<laps;++lap)row.score.lapTimes[lap]=sanitize(row.score.lapTimes[lap]);
        result.rows.push_back(row);
    }
    // Retail swaps the current item with EACH earlier greater position. Equal
    // positions can change relative order; a stable sort would differ.
    for(unsigned i=1;i<result.rows.size();++i)for(unsigned k=0;k<i;++k)
        if(result.rows[i].position<result.rows[k].position)std::swap(result.rows[i],result.rows[k]);
    if(tournament&&racers.size()>3)for(unsigned i=1;i<result.rows.size();++i)
        if(result.rows[i].score.totalTime==result.rows[i-1].score.totalTime)result.rows[i].position=result.rows[i-1].position;
    return result;
}
float originalRacerProgress(const RaceScore &score, const LapGate &p) {
    double wrap = std::abs(double(p.maximum) - p.current);
    if (wrap > .5)
        wrap = 1 - wrap;
    return float(std::max(0., double(score.completedLaps) + p.maximum - wrap));
}
float originalRacerRankValue(const RaceScore &score, const LapGate &p) {
    return (score.flags & 2) ? float(10000. - score.totalTime) : originalRacerProgress(score, p);
}
void updateOriginalStandings(std::vector<StandingRacer> &racers, int laps, int local1, int local2) {
    const int count = int(racers.size());
    if (count > 20 || local1 < -1 || local1 >= count || local2 < -1 || local2 >= count ||
        (local2 >= 0 && (local1 < 0 || local1 == local2)))
        throw std::invalid_argument("Invalid original standings roster");
    std::array<float, 20> keys{};
    float pacer = -1, localRank1 = 0, localRank2 = 0, leader = 0;
    for (int i = 0; i < count; ++i) {
        auto &r = racers[i];
        r.rank = -1;
        r.flags0 &= ~0x18000u;
        keys[i] = originalRacerRankValue(r.score, r.progress);
        if (i == local1)
            localRank1 = keys[i];
        if (i == local2)
            localRank2 = keys[i];
        if (r.flags0 & 0x100)
            pacer = (r.score.flags & 2) ? originalRacerProgress(r.score, r.progress) : keys[i];
    }
    const bool hasLocal1 = local1 >= 0, hasLocal2 = local2 >= 0;
    if (hasLocal2 && localRank1 <= localRank2) {
        std::swap(local1, local2);
        std::swap(localRank1, localRank2);
    }
    struct NearestTwo {
        float firstGap = 10000, secondGap = 10000;
        int first = -1, second = -1;
        void add(double gap, int index) {
            gap = std::abs(gap);
            if (gap < firstGap) {
                secondGap = firstGap;
                second = first;
                firstGap = float(gap);
                first = index;
            } else if (gap < secondGap) {
                secondGap = float(gap);
                second = index;
            }
        }
    } near1, near2;
    int rank = 1;
    for (int processed = 0; processed < count; ++processed) {
        int selected = -1;
        float best = 0;
        for (int i = 0; i < count; ++i)
            if (best < keys[i]) {
                best = keys[i];
                selected = i;
            }
        if (selected < 0)
            continue;
        auto &r = racers[selected];
        if (r.score.flags & 2)
            keys[selected] = originalRacerProgress(r.score, r.progress);
        float progress = keys[selected];
        if (rank == 1)
            leader = progress;
        r.gapToLeader = leader - progress;
        if (!hasLocal1)
            r.gapToLocal1 = -100;
        else if (!hasLocal2) {
            if (selected == local1)
                r.gapToLocal1 = 0;
            else {
                r.gapToLocal1 = localRank1 - progress;
                near1.add(double(localRank1) - progress, selected);
            }
        } else if (selected == local1) {
            r.gapToLocal1 = 0;
            r.gapToLocal2 = localRank2 - localRank1;
        } else if (selected == local2) {
            r.gapToLocal2 = 0;
            r.gapToLocal1 = localRank1 - localRank2;
        } else {
            r.gapToLocal1 = localRank1 - progress;
            r.gapToLocal2 = localRank2 - progress;
            // x87 retains local-1's subtraction for comparisons; local-2 spills first.
            near1.add(double(localRank1) - progress, selected);
            near2.add(r.gapToLocal2, selected);
        }
        r.gapToPacer = pacer - progress;
        keys[selected] = 0;
        r.rank = rank++;
    }
    // Retail tests the scratch sort keys after clearing selected entries to zero.
    auto eligible = [&](int i) { return i >= 0 && keys[i] < double(float(laps)) - double(.1f); };
    if (hasLocal2)
        for (int i : {near2.first, near2.second})
            if (eligible(i))
                racers[i].flags0 |= 0x10000;
    for (int i : {near1.first, near1.second})
        if (eligible(i))
            racers[i].flags0 = (racers[i].flags0 | 0x8000) & ~0x10000u;
}
} // namespace rq
