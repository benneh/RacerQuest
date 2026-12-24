// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "route.hpp"
namespace rq {
// Original F0 restores non-player throttle eligibility after wall cooldown.
void prepareOriginalThrottleFlags(uint32_t &flags0, float wallCooldown);
struct TrackAiSettings {
    float level = 1, spread = 20;
    int script = -1, splineVariant = 0;
};
// Original 0x4667e0. Planet and within-planet indices use the retail judge catalog.
TrackAiSettings originalTrackAiSettings(int planet, int track, int difficulty, bool demo = false);
struct ProximityPod {
    Vec3 position;
    uint32_t flags0 = 0;
    bool disabled = false;
};
struct PodProximityResult {
    float turnTarget = 0, speedLoss = 0;
    int nearest = -1, count = 0;
};
// Original 0x450e70 selection and 0x46b430 steering, for one active Test manager.
PodProximityResult originalPodProximity(const std::vector<ProximityPod> &pods, int self, Vec3 forward,
                                        Vec3 down, float turnTarget);
struct AutopilotState {
    uint32_t flags0 = 0x92, flags1 = 0;
    Vec3 position, forward{0, 1, 0}, down{0, 0, -1};
    float groundDistance = 20, lookAhead = .01f, lookAheadDistanceSq = 8100;
    int lodDistance = 0;
    float progress = 0, maximumProgress = 0, pace = 1, maximumTurn = 80;
    float throttle = 0, pitch = 0, turnTarget = 0;
};
// Original 0x46aec0 and 0x46af20, including retail RNG consumption and fork scripts.
void updateOriginalAutopilot(AutopilotState &state, const Route &route, RouteCursor &cursor, int trackScript,
                             OriginalRandom &random);
struct AiPacingState {
    float pace = 1, target = 1, decisionTimer = 0, offsetTarget = 0, lookAheadDistanceSq = 8100;
    int rankBaseline = 2, rankTarget = 2;
};
struct AiPacingInput {
    uint32_t flags0 = 0x82, flags1 = 0;
    int rank = 2;
    float gapToPacer = 0, gapToLocal1 = 0, gapToLocal2 = 0;
    float trackLength = 1, level = 1, spread = 20, rankSpeedFactor = 0;
};
// Original 0x46b670. Standings supply signed lap gaps; this routine does not sort racers.
void updateOriginalAiPacing(AiPacingState &state, PodStats &stats, const AiPacingInput &input, double dt,
                            OriginalRandom &random);
} // namespace rq
