// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ai.hpp"
#include <algorithm>
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
void prepareOriginalThrottleFlags(uint32_t &flags0, float wallCooldown) {
    flags0 &= ~0x80000u;
    if (!(flags0 & 0x20) && wallCooldown <= 0)
        flags0 |= 0x10;
}
TrackAiSettings originalTrackAiSettings(int planet, int track, int difficulty, bool demo) {
    constexpr float table[8][4][2] = {{{8.64f, 20}, {11.2f, 38}, {0, 0}, {0, 0}},
                                      {{8.784f, 35}, {9.700001f, 38}, {10.8f, 38}, {11.35f, 32}},
                                      {{8.775f, 26}, {9.700001f, 35}, {9.991f, 40}, {0, 0}},
                                      {{9.9328f, 36}, {10.85f, 35}, {10.3f, 35}, {0, 0}},
                                      {{10.0395f, 37}, {10.f, 34}, {10.05f, 35}, {10.45f, 27}},
                                      {{8.459999f, 23}, {9.224999f, 40}, {9.700001f, 35}, {0, 0}},
                                      {{8.801999f, 25}, {10.4f, 30}, {10.6f, 33}, {0, 0}},
                                      {{8.865f, 32}, {9.9425f, 30}, {10.1f, 33}, {0, 0}}};
    if (planet < 0 || planet >= 8 || track < 0 || track >= 4)
        throw std::out_of_range("Invalid original AI track index");
    TrackAiSettings s;
    s.level = table[planet][track][0] * .1f;
    s.spread = table[planet][track][1];
    if (planet == 1 && track != 3) {
        s.script = 1;
        s.splineVariant = track + 1;
    }
    if (planet == 3 && track == 1)
        s.script = 6;
    if (planet == 3 && track == 2)
        s.script = 5;
    if (planet == 4 && track != 3)
        s.script = track + 2;
    if (difficulty == -1)
        s.level *= .9f;
    if (difficulty == 1)
        s.level *= 1.1f;
    if (demo)
        s.spread = 2;
    return s;
}
PodProximityResult originalPodProximity(const std::vector<ProximityPod> &pods, int self, Vec3 forward,
                                        Vec3 down, float turnTarget) {
    if (self < 0 || size_t(self) >= pods.size())
        throw std::out_of_range("Invalid proximity self index");
    PodProximityResult result;
    result.turnTarget = turnTarget;
    float nearestSquared = 2500;
    Vec3 delta;
    for (size_t i = 0; i < pods.size(); ++i) {
        if (int(i) == self || pods[i].disabled)
            continue;
        Vec3 d = pods[i].position - pods[self].position;
        float sq = float(double(d.z) * d.z + double(d.y) * d.y + double(d.x) * d.x);
        if (sq >= 2500)
            continue;
        result.count = std::min(result.count + 1, 4);
        if (sq <= nearestSquared) {
            nearestSquared = sq;
            delta = d;
            result.nearest = int(i);
        }
    }
    if (!result.count)
        return result;
    Vec3 crossed{float(double(forward.y) * delta.z - double(forward.z) * delta.y),
                 float(double(forward.z) * delta.x - double(forward.x) * delta.z),
                 float(double(forward.x) * delta.y - double(forward.y) * delta.x)};
    float distance = std::sqrt(nearestSquared);
    float closeness = float((50.0 - distance) * double(.2f));
    float force = float(double(closeness) * closeness * double(.1f) * 8);
    float side = float(double(down.y) * crossed.y + double(down.z) * crossed.z + double(down.x) * crossed.x);
    float sign = 1;
    if (result.count == 1 && (pods[result.nearest].flags0 & 0x20) &&
        double(forward.z) * delta.z + double(forward.y) * delta.y + double(delta.x) * forward.x < 0)
        sign = -1;
    if (side > 0)
        result.turnTarget = float(double(sign) * force + turnTarget);
    if (side < 0)
        result.turnTarget = float(double(turnTarget) - double(sign) * force);
    return result;
}
void updateOriginalAutopilot(AutopilotState &s, const Route &route, RouteCursor &cursor, int script,
                             OriginalRandom &random) {
    s.throttle = (s.flags0 & 0x10) ? .98f : .48f;
    s.lookAhead = std::clamp(s.lookAhead, .01f, 2.f);
    random.next(); // Retail tests the first sample's sign, then draws the actual branch.
    cursor.branchSelector = int(double(random.next()) * 4.656612873077393e-10 * 2);
    float p = s.progress;
    if ((script == 1 && (s.maximumProgress < .01f || (p > .07f && p < .14f))) ||
        (script == 2 && ((p > .53f && p < .54f) || (p > .55f && p < .57f))) ||
        (script == 3 && p > .27f && p < .29f) || (script == 4 && p > .72f && p < .73f))
        cursor.branchSelector = 0;
    if ((script == 5 && p > .063f && p < .072f) || (script == 6 && p > .093f && p < .108f))
        cursor.branchSelector = 1;
    Vec3 current = routePoseAtOffset(route, cursor, 0).position;
    Vec3 target = routePoseAtOffset(route, cursor, s.lookAhead).position;
    bool fullGround = (double(s.lodDistance) - 400.f) * double(.0016666667070239782f) < 1 ||
                      (s.flags0 & 0x20) || (s.flags1 & 0x4000000);
    float height =
        s.position.z <= current.z ? (!(s.flags1 & 0x200) && fullGround ? s.groundDistance : 500) : 0;
    s.pitch = height > 400 ? -1 : 0;
    double dx = double(current.x) - target.x, dy = double(current.y) - target.y,
           dz = double(current.z) - target.z;
    double squared = dz * dz + dy * dy + dx * dx;
    if (squared < s.lookAheadDistanceSq)
        s.lookAhead += .01f;
    else if (squared > s.lookAheadDistanceSq)
        s.lookAhead -= .01f;
    float gravityHeight =
        float((double(s.position.y) - target.y) * s.down.y + (double(s.position.z) - target.z) * s.down.z +
              (double(s.position.x) - target.x) * s.down.x);
    Vec3 aim{float(double(s.down.x) * gravityHeight + target.x),
             float(double(s.down.y) * gravityHeight + target.y),
             float(double(s.down.z) * gravityHeight + target.z)};
    Vec3 direction = aim - s.position;
    double n = std::sqrt((double(direction.x) * direction.x + double(direction.y) * direction.y) +
                         double(direction.z) * direction.z);
    if (n <= .01f)
        return;
    direction = {float(direction.x / n), float(direction.y / n), float(direction.z / n)};
    Vec3 crossed{float(double(s.forward.y) * direction.z - double(s.forward.z) * direction.y),
                 float(double(s.forward.z) * direction.x - double(s.forward.x) * direction.z),
                 float(double(s.forward.x) * direction.y - double(s.forward.y) * direction.x)};
    double error = double(crossed.y) * s.down.y + double(crossed.x) * s.down.x + double(crossed.z) * s.down.z;
    double steer = 0;
    if (error > .02f || error < -.02f)
        steer = error * double(-1.42857146f);
    if (error > .3f)
        s.throttle = float((1 - error) * .5f * s.throttle);
    else if (error < -.3f)
        s.throttle = float((error + 1) * .5f * s.throttle);
    s.turnTarget = float(double(s.pace) * s.maximumTurn * steer);
}
void updateOriginalAiPacing(AiPacingState &s, PodStats &stats, const AiPacingInput &in, double dt,
                            OriginalRandom &random) {
    s.target = in.level;
    if (in.flags1 & 0x2000000) {
        s.target = .65f;
        stats.turnResponse = 1500;
        stats.maxTurnRate = 400;
        s.lookAheadDistanceSq =
            s.lookAheadDistanceSq <= 5625 ? 5625 : float(s.lookAheadDistanceSq - dt * 100);
    } else {
        float inverseLength = 500000.f / in.trackLength;
        float spread = in.spread * .0001f;
        float band = spread * inverseLength;
        if (in.flags0 & 0x100) {
            s.offsetTarget = 0;
            s.target *= in.rank == 1 ? 1.06f : in.gapToLocal1 > double(band) * 3 ? 1.4f : 1.1f;
        } else if (in.rank == 1) {
            s.offsetTarget = 0;
        } else {
            s.decisionTimer = float(s.decisionTimer - dt);
            if (s.decisionTimer < 0) {
                s.decisionTimer = float(double(random.next()) * 4.656612873077393e-10 * 10 + 8);
                double sample = double(random.next()) * 4.656612873077393e-10;
                int next = s.rankTarget + (sample < .15f ? -1 : sample > .85f ? 1 : 0);
                if ((sample >= .15f || next >= 2) && std::abs(next - s.rankBaseline) <= 2)
                    s.rankTarget = next;
            }
            if (in.rankSpeedFactor > 0) {
                float base = s.target * 1.06f;
                s.target = float((1 - (double(s.rankTarget) - 1) * in.rankSpeedFactor) * base);
            } else {
                s.offsetTarget =
                    float(((double(s.rankTarget) - 1) * spread - double(.0008f)) * inverseLength);
                double value;
                if (in.gapToPacer > double(band) * .25 && (in.flags0 & 0x18000)) {
                    float gap = in.flags0 & 0x8000 ? in.gapToLocal1 : in.gapToLocal2;
                    value = double(gap) * (gap > 0 ? 10.3f : 10.02f);
                } else
                    value = (double(in.gapToPacer) - s.offsetTarget) * 10;
                s.target = std::clamp(float(value * 40 / inverseLength + double(1.045f)), .5f, 1.6f);
            }
        }
    }
    if (s.pace < s.target)
        s.pace = std::min(float(s.pace + dt * .2), s.target);
    else if (s.pace > s.target)
        s.pace = std::max(float(s.pace - dt * .2), s.target);
}
} // namespace rq
