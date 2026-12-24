// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_setup.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
std::vector<RosterEntry> originalSinglePlayerRoster(unsigned selected, unsigned favorite, int count, int mode,
                                                    OriginalRandom &random) {
    if (selected >= 23 || favorite >= 23 || count < 1 || count > 20 || mode < 0 || mode > 2)
        throw std::invalid_argument("Invalid original single-player roster request");
    std::vector<RosterEntry> out(count);
    auto pick = [&]() { return unsigned(double(random.next()) * 4.656612873077393e-10 * 23); };
    out[0].pilot = mode == 2 ? pick() : selected;
    out[0].ownership.local = mode == 0;
    for (int i = 1; i < count; ++i) {
        bool duplicate;
        do {
            duplicate = false;
            out[i].pilot = pick();
            if (i == 1 && out[0].pilot != favorite)
                out[i].pilot = favorite;
            else
                for (int j = 0; j < i; ++j)
                    if (out[j].pilot == out[i].pilot)
                        duplicate = true;
        } while (duplicate);
    }
    int favoriteSlot = -1;
    for (int i = 0; i < count; ++i)
        if (out[i].pilot == favorite && !out[i].ownership.local)
            favoriteSlot = i;
    if (favoriteSlot < 0) {
        if (mode != 0)
            favoriteSlot = 0;
        else
            for (int i = 0; i < count; ++i)
                if (!out[i].ownership.local) {
                    favoriteSlot = i;
                    break;
                }
    }
    if (favoriteSlot >= 0)
        out[favoriteSlot].ownership.favorite = true;
    return out;
}
SpawnOrder originalSpawnOrder(const std::vector<RacerOwnership> &racers, OriginalRandom &random) {
    if (racers.size() > 20)
        throw std::invalid_argument("Original roster exceeds 20 racers");
    int count = int(racers.size());
    SpawnOrder out;
    out.order.assign(count, -1);
    out.aiOrdinal.assign(count, -1);
    for (int racer = 0; racer < count; ++racer) {
        int pick = int(double(random.next()) * 4.656612873077393e-10 * (count - racer));
        int index = -1;
        while (pick >= 0)
            if (out.order[++index] == -1)
                --pick;
        out.order[index] = racer;
    }
    int ordinal = 1;
    for (int i = 0; i < count; ++i)
        if (!racers[i].local && !racers[i].favorite)
            out.aiOrdinal[i] = ordinal++;
    return out;
}
RoutePose originalGridPose(const RoutePose &start, int count, int slot) {
    if (count < 1 || count > 20 || slot < 0 || slot >= count)
        throw std::invalid_argument("Invalid original grid slot");
    int row = 0, width = 4, excess = 4 - count;
    while (slot >= width) {
        slot -= width;
        ++row;
        width = (row % 2) ? 3 : 4;
        excess += width;
    }
    if (excess > 0)
        width -= excess;
    float lateral = (float(width) - 1) * .5f * -20.f + float(slot) * 20.f;
    RoutePose out = start;
    auto component = [&](float p, float forward, float right) {
        float shifted = float(double(p) - double(forward) * 100);
        shifted = float(double(forward) * float(row * -30) + shifted);
        return float(double(right) * lateral + shifted);
    };
    out.position = {component(start.position.x, start.forward.x, start.right.x),
                    component(start.position.y, start.forward.y, start.right.y),
                    component(start.position.z, start.forward.z, start.right.z)};
    return out;
}
float originalGridHeight(float startZ, float hoverHeight, float rayDistance) {
    return float(double(startZ) - (double(rayDistance) - hoverHeight));
}
void initializeOriginalAi(AutopilotState &autopilot, AiPacingState &pacing, int ordinal) {
    if (ordinal < -1 || ordinal > 20)
        throw std::invalid_argument("Invalid original AI ordinal");
    autopilot = {};
    pacing = {};
    autopilot.lookAhead = .2f;
    pacing.decisionTimer = 10;
    int rank = ordinal < 0 ? 0 : ordinal + 1;
    if (rank > 2)
        rank = ordinal;
    if (rank > 5)
        --rank;
    pacing.rankBaseline = pacing.rankTarget = rank;
}
} // namespace rq
