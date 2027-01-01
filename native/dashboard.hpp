// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include <array>
#include <string>
namespace rq {
struct DashboardState {
    float speed = 0, maximumSpeed = 1, heat = 0, charge = 0;
    std::array<float, 6> damage{};
    int boostStage = 0;
    bool boosting = false, fire = false, repairing = false, canCharge = false, recovering = false;
    bool timed = false, countdown = false, finished = false, gridIntroduction = false;
    float startTime = 0, raceTime = 0, lapTime = 0;
    int lap = 1, position = 0, racers = 0;
    int lapCount = 3;
    bool throttles = false; // HOTAS: charge is on the trigger, power on the levers.
};
std::string formatRaceTime(float seconds);
Texture renderDashboard(const DashboardState &state);
inline Mesh anakinDashboardMesh() {
    // VR instrument insert attached to the seat-facing edge of Anakin's
    // cowling (mesh 12), angled down toward the seat. Putting meters on the
    // original outward-sloping surface hides them behind the rim at low seats.
    // Top anchors sit 2 mm above the source edge at the default VR scale.
    Mesh m;
    Vec3 ridge{.000609344f, .247156f, .343841f}, tip{.000609344f, .935156f, .119840f};
    for (int side = 0; side < 2; ++side) {
        Vec3 edge = side ? Vec3{.400609f, .247156f, .263840f} : Vec3{-.399391f, .231156f, .263840f};
        Vec3 n = normalize(cross(edge - ridge, tip - ridge));
        if (n.z < 0)
            n = n * -1;
        float sign = side ? 1.f : -1.f;
        Vec3 topCenter = ridge + n * .004f;
        Vec3 topEdge = ridge + (edge - ridge) * .475f + n * .004f;
        Vec3 bottomCenter = topCenter + Vec3{0, -.16f, -.17f};
        Vec3 bottomEdge = topEdge + Vec3{sign * .01f, -.16f, -.17f};
        m.vertices.push_back({gameToVR(bottomCenter), .5f, 1});
        m.vertices.push_back({gameToVR(bottomEdge), float(side), 1});
        m.vertices.push_back({gameToVR(topEdge), float(side), 0});
        m.vertices.push_back({gameToVR(topCenter), .5f, 0});
        unsigned base = side * 4;
        for (unsigned index : {0u, 1u, 2u, 0u, 2u, 3u})
            m.indices.push_back(base + index);
    }
    return m;
}
} // namespace rq
