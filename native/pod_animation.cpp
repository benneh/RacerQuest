// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_animation.hpp"
#include <stdexcept>
namespace rq {
namespace {
float sine(float degrees) {
    return float(std::sin(double(degrees) * 3.14159265358979323846 * .005555555555555556));
}
Vec3 column(const Mat4 &m, unsigned n) {
    return {m.m[n * 4], m.m[n * 4 + 1], m.m[n * 4 + 2]};
}
void translate(Mat4 &m, Vec3 direction, float distance) {
    m.m[12] = float(double(direction.x) * distance + m.m[12]);
    m.m[13] = float(double(direction.y) * distance + m.m[13]);
    m.m[14] = float(double(direction.z) * distance + m.m[14]);
}
float normalizeOriginal(Vec3 &v) {
    const float n = float(std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z));
    if (n >= .0001f)
        v = {v.x / n, v.y / n, v.z / n};
    return n;
}
void setColumn(Mat4 &m, unsigned n, Vec3 v) {
    m.m[n * 4] = v.x;
    m.m[n * 4 + 1] = v.y;
    m.m[n * 4 + 2] = v.z;
}
Vec3 scaleAdd(Vec3 base, Vec3 direction, float scale) {
    return {float(double(direction.x) * scale + base.x), float(double(direction.y) * scale + base.y),
            float(double(direction.z) * scale + base.z)};
}
Vec3 crossOriginal(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
Mat4 delayedBasis(Mat4 history, const Mat4 &body) {
    Vec3 x = scaleAdd(column(history, 0), column(body, 0), .2f);
    Vec3 y = scaleAdd(column(history, 1), column(body, 1), .2f);
    Vec3 z = scaleAdd(column(history, 2), column(body, 2), .2f);
    x = crossOriginal(y, z);
    z = crossOriginal(x, y);
    normalizeOriginal(x);
    normalizeOriginal(y);
    normalizeOriginal(z);
    setColumn(history, 0, x);
    setColumn(history, 1, y);
    setColumn(history, 2, z);
    return history;
}
Mat4 trailingBody(PodPoseState &s, const Mat4 &body, double dt) {
    const unsigned size = unsigned(s.trail.size());
    const double now = (s.trailCount ? s.trail[s.trailIndex].time : 0) + std::max(dt, 0.);
    s.trailIndex = (s.trailIndex + 1) % size;
    s.trail[s.trailIndex] = {body, now};
    s.trailCount = std::min(s.trailCount + 1, size);
    const double wanted = now - 5. / s.referenceRate;
    auto newer = s.trail[s.trailIndex];
    for (unsigned n = 1; n < s.trailCount; ++n) {
        const auto &older = s.trail[(s.trailIndex + size - n) % size];
        if (older.time <= wanted) {
            const double span = newer.time - older.time;
            const float blend = span > 0 ? float((wanted - older.time) / span) : 1.f;
            Mat4 result = older.body;
            for (unsigned i = 0; i < 12; ++i)
                result.m[i] += (newer.body.m[i] - older.body.m[i]) * blend;
            return result;
        }
        newer = older;
    }
    return newer.body;
}
void translateByBody(Mat4 &part, const Mat4 &body, Vec3 offset) {
    translate(part, column(body, 0), offset.x);
    translate(part, column(body, 1), offset.y);
    translate(part, column(body, 2), offset.z);
}
void tiltEngines(EngineAnimationState &s, std::array<Mat4, 5> &parts, const EngineAnimationInput &in, double dt, float rate) {
    double target = in.pitch < 0 ? double(in.pitch) * -15.f : 0;
    if (in.speed < 100)
        target = 0;
    const float bank = in.bank * .02222222276031971f;
    const double tilt = (target - s.tilt) * (rate > 0 ? 1. - std::pow(1. - double(.1f), dt * rate) : double(.1f)) + s.tilt;
    s.tilt = float(tilt);
    auto triangle = [](float v) { return v < 0 || v > 2 ? 0.f : v > 1 ? 2.f - v : v; };
    const float angles[] = {float((double(triangle(bank)) * .5 + 1) * tilt),
                            float((double(triangle(-bank)) * .5 + 1) * tilt)};
    const float lift = float(tilt * double(.01f));
    for (unsigned i = 0; i < 2; ++i)
        if (in.present[i]) {
            parts[i] = originalPodPartRotation(parts[i], angles[i], {1, 0, 0});
            parts[i].m[14] += lift;
        }
}
void spinout(EngineAnimationState &s, std::array<Mat4, 5> &parts, const EngineAnimationInput &in, double dt) {
    if (!(in.flags0 & 0x20) && !(in.flags1 & 0x4000000))
        return;
    const float side = in.flags1 & 0x8000 ? -1.f : in.flags1 & 0x10000 ? 1.f : 0;
    if (!side) {
        s.engineSpin = s.cockpitSpin = s.spinRate = 0;
        return;
    }
    s.spinRate = float(std::min(double(s.spinRate) + dt * .5, 1.));
    s.engineSpin = float(double(s.engineSpin) + side * dt * s.spinRate * 360.);
    const unsigned engine = side > 0 ? 0 : 1;
    // Retail changes these matrices even if their final scene-node pointer is null.
    parts[engine] = originalPodPartRotation(parts[engine], s.engineSpin, {0, 1, 0});
    s.cockpitSpin = float(double(s.cockpitSpin) + side * dt * s.spinRate * 600.);
    Vec3 axis{side * .5f, 1, 0};
    normalizeOriginal(axis);
    parts[2] = originalPodPartRotation(parts[2], s.cockpitSpin, axis);
}
} // namespace
Mat4 originalPodPartRotation(const Mat4 &part, float degrees, Vec3 axis) {
    const double radians = double(degrees) * 3.14159265358979323846 * .005555555555555556;
    float sn = float(std::sin(radians)), co = float(std::cos(radians));
    Mat4 r;
    if (axis.z >= .999f || axis.z <= -.999f) {
        if (axis.z < 0)
            sn = -sn;
        r.m[0] = r.m[5] = co;
        r.m[1] = sn;
        r.m[4] = -sn;
    } else {
        const float x2 = axis.x * axis.x, y2 = axis.y * axis.y;
        const float xc = x2 * co, yc = y2 * co, z2 = float(1. - double(x2) - y2), one = 1.f - co;
        const double denominator = 1. - double(z2);
        const double xy = double(axis.y) * axis.x * one, zx = double(axis.z) * axis.x * one,
                     zy = double(axis.z) * axis.y * one;
        r.m[0] = float((double(xc) * z2 + yc) / denominator + x2);
        r.m[5] = float((double(yc) * z2 + xc) / denominator + y2);
        r.m[10] = float(double(xc) + yc + z2);
        r.m[1] = float(double(sn) * axis.z + xy);
        r.m[4] = float(xy - double(sn) * axis.z);
        r.m[2] = float(zx - double(sn) * axis.y);
        r.m[8] = float(double(sn) * axis.y + zx);
        r.m[6] = float(double(sn) * axis.x + zy);
        r.m[9] = float(zy - double(sn) * axis.x);
    }
    Mat4 out;
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned row = 0; row < 4; ++row)
            out.m[c * 4 + row] =
                float(double(part.m[row]) * r.m[c * 4] + double(part.m[4 + row]) * r.m[c * 4 + 1] +
                      double(part.m[8 + row]) * r.m[c * 4 + 2] + double(part.m[12 + row]) * r.m[c * 4 + 3]);
    return out;
}
void updateOriginalEngineWobble(EngineAnimationState &s, std::array<Mat4, 5> &parts,
                                const EngineAnimationInput &in, double dt, float rate) {
    if (!in.detailed)
        return;
    if (!std::isfinite(dt) || ((in.present[3] || in.present[4]) && (!in.present[0] || !in.present[1])))
        throw std::runtime_error("Invalid engine animation input");
    for (auto &phase : s.phase)
        phase = float(double(phase) + dt);
    if (in.flags0 & 0x1000000)
        s.amplitude = 1;
    s.amplitude = std::clamp(float(double(s.amplitude) - dt * (in.speed > 200 ? .5 : -.5)), .4f, 1.f);
    Vec3 collision = in.wallVelocity + in.podVelocity;
    const double dx = double(in.wallVelocity.x) + in.podVelocity.x,
                 dy = double(in.wallVelocity.y) + in.podVelocity.y,
                 dz = double(in.wallVelocity.z) + in.podVelocity.z;
    const double square = dx * collision.x + dy * collision.y + dz * collision.z;
    const float magnitudeSquared = float(square);
    if (square > .5)
        normalizeOriginal(collision);
    else
        collision = {};
    const float amplitude = s.amplitude * .4f;
    float wobble[2]{};
    for (unsigned i = 0; i < 2; ++i)
        if (in.present[i]) {
            wobble[i] = sine(s.phase[i] * (i ? 79.20000457763672f : 72.f)) * amplitude;
            translate(parts[i], column(parts[i], 2), wobble[i]);
            const auto right = column(parts[i], 0);
            const double push =
                double(right.x) * collision.x + double(right.y) * collision.y + double(right.z) * collision.z;
            if (i ? push > 0 : push < 0)
                translate(parts[i], collision, float(magnitudeSquared / (double(magnitudeSquared) + 30)));
        }
    if (in.present[2]) {
        const float amplitude = s.amplitude * .2f;
        translate(parts[2], column(parts[2], 2), sine(s.phase[2] * 86.4000015258789f) * amplitude);
    }
    if (in.present[3])
        translate(parts[3], column(parts[3], 2), float((double(wobble[0]) * 2 + wobble[1]) * .5));
    if (in.present[4])
        translate(parts[4], column(parts[4], 2), float((double(wobble[1]) * 2 + wobble[0]) * .5));
    tiltEngines(s, parts, in, dt, rate);
    spinout(s, parts, in, dt);
    if (!in.sharedBody && in.present[2]) {
        const float limit = std::abs(in.cockpitOffsetY * 1.5f);
        Vec3 direction = in.bodyPosition - column(parts[2], 3);
        if (double(limit) * limit < double(direction.x) * direction.x + double(direction.y) * direction.y +
                                        double(direction.z) * direction.z) {
            const float distance = normalizeOriginal(direction);
            translate(parts[2], direction, distance - limit);
        }
    }
}
void resetOriginalPodPoseAfterRecovery(PodPoseState &s) {
    s.wobble.engineSpin = s.wobble.cockpitSpin = s.wobble.spinRate = 0;
    s.wobble.amplitude = s.cockpitBob = 1;
}
void updateOriginalPodPose(PodPoseState &s, std::array<Mat4, 5> &parts, const PodPoseInput &in, double dt) {
    if (!in.motion.detailed)
        return;
    if (s.historyIndex >= s.history.size() || !std::isfinite(dt) ||
        ((in.motion.present[3] || in.motion.present[4]) && (!in.motion.present[0] || !in.motion.present[1])))
        throw std::runtime_error("Invalid pod pose input");
    auto writeHistory = [&] {
        s.historyIndex = (s.historyIndex + 1) % s.history.size();
        s.history[s.historyIndex] = in.body;
    };
    writeHistory();
    Mat4 cockpit = in.body;
    Mat4 trailing;
    if (s.referenceRate > 0)
        trailing = trailingBody(s, in.body, dt);
    if (in.lodDistance <= 75 && !in.motion.sharedBody) {
        // Retail advances twice on the near branch. Its independently blended
        // engine history is unused; engines below retain the current body basis.
        writeHistory();
        cockpit = delayedBasis(s.referenceRate > 0 ? trailing : s.history[(s.historyIndex + 18 - 10) % 18], in.body);
    }
    if (in.motion.sharedBody) {
        parts[2] = in.body;
    } else {
        const Vec3 bodyPosition = column(in.body, 3);
        setColumn(cockpit, 3, bodyPosition);
        translateByBody(cockpit, in.body, in.cockpitOffset + in.cockpitAdjustment);
        const Vec3 forward = column(in.body, 1);
        const float projection = float(double(forward.x) * in.gravity.x + double(forward.z) * in.gravity.z +
                                       double(forward.y) * in.gravity.y);
        translate(cockpit, column(in.body, 2), float((double(projection) - s.gravityProjection) * 50.f /
                        (s.referenceRate > 0 && dt > 0 ? dt * s.referenceRate : 1.)));
        s.gravityProjection = projection;
        const Vec3 target = column(cockpit, 3) - bodyPosition;
        Vec3 direction = target - s.springPosition;
        const float distance = normalizeOriginal(direction);
        s.springVelocity = scaleAdd(s.springVelocity, direction, float(dt * distance * 20.f));
        const double step = double(float(dt)) * 33.333336f;
        const float damping = float(1. - step / (step + 10.));
        s.springVelocity = s.springVelocity * damping;
        s.springPosition = scaleAdd(s.springPosition, s.springVelocity, float(dt));
        if (!(in.motion.flags0 & 2)) {
            s.springPosition = target;
            s.springVelocity = {};
        }
        setColumn(cockpit, 3, (column(cockpit, 3) - target) + s.springPosition);
        const float pitch = std::clamp(
            float((double(s.springVelocity.x) * in.gravity.x + double(s.springVelocity.z) * in.gravity.z +
                   double(s.springVelocity.y) * in.gravity.y) *
                  -2.f),
            -50.f, 50.f);
        cockpit = originalPodPartRotation(cockpit, pitch, {1, 0, 0});
        const double slow =
            in.motion.flags0 & 0x6000000 ? 0. : std::clamp(1. - double(in.motion.speed) * .005f, 0., 1.);
        const float slowSquared = float(slow * slow);
        const double bob =
            std::clamp((double(in.groundHeight) - cockpit.m[14]) * slowSquared, -12., 12.) * .5;
        cockpit.m[14] = float(cockpit.m[14] + bob);
        s.cockpitBob = float(bob);
        parts[2] = cockpit;
        for (unsigned side = 0; side < 2; ++side) {
            Vec3 offset = in.rightEngineOffset;
            if (side)
                offset.x = -offset.x;
            offset = offset + (side ? in.leftEngineAdjustment : in.rightEngineAdjustment);
            parts[side] = originalPodPartRotation(in.body, in.motion.bank * -.5f, {0, 1, 0});
            translateByBody(parts[side], in.body, offset);
            if (in.motion.present[3] && in.motion.present[4]) {
                parts[side + 3] = parts[side];
                Vec3 extra = in.secondaryOffset;
                if (side)
                    extra.x = -extra.x;
                translateByBody(parts[side + 3], in.body, extra);
            }
        }
    }
    auto motion = in.motion;
    motion.bodyPosition = column(in.body, 3);
    motion.cockpitOffsetY = in.cockpitOffset.y;
    updateOriginalEngineWobble(s.wobble, parts, motion, dt, s.referenceRate);
}
} // namespace rq
