// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
#include <vector>
namespace rq {
// Original F0 distance uses the nearest viewport camera, then truncates to int.
// An empty camera list means -1 (the original no-viewport value).
int originalSimulationDistance(Vec3 position, const std::vector<Vec3> &cameras);
// Returns true only on a route-only -> detailed transition. The caller then
// replaces position with EvaluateAtOffset(cursor, 0), before F1 saves its input.
bool enterOriginalDetailedSimulation(uint32_t flags0, uint32_t &flags1, int distance);
} // namespace rq
