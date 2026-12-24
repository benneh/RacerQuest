// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
namespace rq {
// Apply a VR seat to an unmodified detailed pod and return its instrument insert.
// These presentation profiles do not alter original physics or opponent models.
Mesh preparePlayerCockpit(PodModel &pod, unsigned pilot);
// Authored handhold centres in cockpit game coordinates, after preparation.
// Returns false for profiles that have not been visually identified.
bool cockpitHandholds(const PodModel &pod, unsigned pilot, std::array<Vec3, 2> &out);
} // namespace rq
