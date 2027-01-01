// SPDX-License-Identifier: AGPL-3.0-or-later
// Original orientation helpers, adapted from pinned SW_RACER_RE and checked by
// tools/original_orientation_oracle.py against the user's executable.
#include "physics.hpp"
namespace rq {
namespace {
float originalArcSin(float value) {
    if (value > .999999f)
        return 90;
    if (value < -.999999f)
        return -90;
    float original = value;
    bool transformed = value >= .70710677f || value <= -.70710677f;
    if (transformed)
        value = std::copysign(std::sqrt(1.f - value * value), value);
    float result;
    if (std::abs(value) >= .001f) {
        float x2 = value * value, x3 = x2 * value, x5 = x3 * x2, x7 = x5 * x2;
        result = float((value - (x7 * x2 * -.047446f + x3 * -.16666667f + x5 * -.075f + x7 * -.04464286f)) *
                       180.0 * .3183098861837907);
    } else
        result = float(value * 180.0 * .3183098861837907);
    return transformed ? (original < 0 ? -90 - result : 90 - result) : result;
}
float arcCos(float value) {
    return 90 - originalArcSin(value);
}
void sinCos(float angle, float &s, float &c) {
    double radians = angle * 3.14159265358979323846 * .005555555555555556;
    s = float(std::sin(radians));
    c = float(std::cos(radians));
}
void axisAngle(Vec3 axis, float angle, Vec3 &a, Vec3 &b, Vec3 &c) {
    // VA 0x00431150 rdMatrix_BuildFromVectorAngle44 uses a special +/-Z branch.
    float s, co;
    sinCos(angle, s, co);
    if (axis.z >= .999f || axis.z <= -.999f) {
        if (axis.z < 0)
            s = -s;
        a = {co, s, 0};
        b = {-s, co, 0};
        c = {0, 0, 1};
        return;
    }
    float x2 = axis.x * axis.x, y2 = axis.y * axis.y;
    float yc = y2 * co, xc = x2 * co, z2 = (1.f - x2) - y2, one = 1.f - co;
    float xy = axis.y * axis.x * one, zx = axis.z * axis.x * one, zy = axis.z * axis.y * one;
    a = {(xc * z2 + yc) / (1.f - z2) + x2, s * axis.z + xy, zx - s * axis.y};
    b = {xy - s * axis.z, (yc * z2 + xc) / (1.f - z2) + y2, s * axis.x + zy};
    c = {s * axis.y + zx, zy - s * axis.x, xc + yc + z2};
}
} // namespace
float originalArcCos(float value) {return arcCos(value);}
// VA 0x0042f3e0: retain intermediates until the original's explicit float stores.
// Slope steering consumes the extended return before storing its resulting force.
double originalArcSinDegrees(float value) {
    if (value > .999999f)
        return 90;
    if (value < -.999999f)
        return -90;
    float original = value;
    bool transformed = value >= .70710677f || value <= -.70710677f;
    if (transformed)
        value = float(std::copysign(std::sqrt(double(float(1. - double(value) * value))), value));
    double result = value;
    if (std::abs(value) >= .001f) {
        double square = double(value) * value;
        float x2 = float(square);
        double x3 = square * value, x5 = x3 * x2, x7 = x5 * x2;
        double sum = float(x7) * double(-.04464286f) +
                     (x3 * -.16666667f + (x7 * x2 * -.047446f + x5 * -.075f));
        result -= sum;
    }
    result *= 180.0 * .3183098861837907;
    return transformed ? (original < 0 ? -90 - result : 90 - result) : result;
}
// VA 0x00476390. x is accumulated heading, y pitch and z bank, all in degrees.
Vec3 computeOriginalTilt(Vec3 forward, Vec3 right, Vec3 reference) {
    Vec3 out{0, arcCos(dot(forward, reference)) - 90, 0};
    Vec3 refCross = cross(reference, forward);
    float len = length(refCross);
    if (len > .01f) {
        out.z = arcCos(dot(right, refCross) / len);
        if (dot(cross(right, refCross), forward) > 0)
            out.z = -out.z;
    }
    return out;
}
// VA 0x00477ad0, including AlignToSurface (0x004764e0) and SetAngleFromTurnRate (0x0044af50).
void calculateOriginalTilt(OrientationState &s, const PodStats &stats, Vec3 normal, float ground,
                           Vec3 &angles, double dt) {
    bool magnet = s.flags1 & 0x400;
    float hi = stats.hoverHeight * 1.5f;
    float lo = (stats.intersectRadius + stats.intersectRadius + stats.hoverHeight) * .33333334f;
    if (!magnet)
        angles.z -= s.tiltTarget;
    Vec3 right = cross(s.forward, normal);
    float len = length(right);
    right = len > .01f ? right * (1 / len) : s.right;
    Vec3 forward = cross(normal, right);
    len = length(forward);
    forward = len > .01f ? forward * (1 / len) : s.forward;
    Vec3 target = computeOriginalTilt(forward, right, s.worldDown);
    if (magnet)
        target.z = std::clamp(target.z, -85.f, 85.f);
    float pitchDelta = target.y - angles.y;
    float pitchGain = target.y < angles.y ? .33333334f : .5f, bankGain = .125f;
    float nearGround = 1;
    if (!(s.flags0 & 0x4000000)) {
        float blend = (hi - ground) / (hi - lo);
        if (blend <= 0) {
            nearGround = 0;
            pitchDelta = angles.y > -37 ? float(dt * -22) : 0;
            if (s.pitch < 0 && angles.y < -10)
                pitchDelta = float(pitchDelta - dt * s.pitch * 20);
        } else if (blend < 1)
            nearGround = blend;
    }
    float bankDelta;
    if (s.referenceRate > 0) {
        bankDelta = nearGround > 0 ? (target.z - angles.z) * (1 - keepOriginalFrame(1 - bankGain * nearGround, dt, s.referenceRate))
                                   : angles.z * (keepOriginalFrame(1 - bankGain, dt, s.referenceRate) - 1);
        if (nearGround > 0)
            pitchDelta *= 1 - keepOriginalFrame(1 - pitchGain * nearGround, dt, s.referenceRate);
    } else if (nearGround > 0) {
        pitchDelta *= pitchGain;
        bankDelta = (target.z - angles.z) * bankGain;
        if (nearGround < 1) {
            pitchDelta *= nearGround;
            bankDelta *= nearGround;
        }
    } else
        bankDelta = angles.z * -bankGain;
    angles.y += pitchDelta;
    angles.z += bankDelta;
    if (!magnet) {
        angles.z += s.tiltTarget;
        float prior = s.tiltTarget;
        float targetBank =
            std::clamp(-(s.turnRate / stats.maxTurnRate) * ((s.flags0 & 0x80) ? 300 : 70), -80.f, 80.f);
        s.tiltTarget = float(s.tiltTarget - (targetBank - s.tiltTarget) * dt * -5);
        angles.z -= (s.tiltTarget - prior) * .2f;
        if (s.manualTilt != 0)
            angles.z = (s.manualTilt * 80 - angles.z) *
                           (s.referenceRate > 0 ? 1 - keepOriginalFrame(1 - std::abs(s.manualTilt), dt, s.referenceRate)
                                                : std::abs(s.manualTilt)) +
                       angles.z;
    }
    s.tiltAngle = angles.z;
}
// VA 0x00477c30. Preserve full versus distant-LOD paths and the original renormalization cadence.
void rotateOriginalBasis(OrientationState &s, Vec3 delta) {
    float sn, cs;
    sinCos(delta.x, sn, cs);
    auto yaw = [&](Vec3 v) { return Vec3{cs * v.x - sn * v.y, sn * v.x + cs * v.y, v.z}; };
    if ((float(s.lodDistance) - 400) * .0016666667f < 1 || (s.flags0 & 0x20) || (s.flags1 & 0x4000000)) {
        float hx = -s.forward.x, hy = s.forward.y;
        float len = std::sqrt(hx * hx + hy * hy);
        if (len < .1f) {
            hx = -s.up.x;
            hy = s.up.y;
            len = std::sqrt(hx * hx + hy * hy);
        }
        hx /= len;
        hy /= len;
        Vec3 a, b, c;
        axisAngle(s.forward, delta.z, a, b, c);
        float ps, pc;
        sinCos(delta.y, ps, pc);
        float hx2 = hx * hx, hy2 = hy * hy;
        float r00 = pc * hx2 + hy2, r11 = pc * hy2 + hx2, r01 = (1 - pc) * hx * hy;
        float r02 = hy * ps, r12 = -(hx * ps), r20 = -r12, r21 = -r02;
        auto pitch = [&](Vec3 v) {
            return Vec3{v.z * r20 + v.y * r01 + v.x * r00, v.z * r21 + v.y * r11 + v.x * r01,
                        pc * v.z + v.y * r02 + v.x * r12};
        };
        a = yaw(pitch(a));
        b = yaw(pitch(b));
        c = yaw(pitch(c));
        auto transform = [&](Vec3 v) { return c * v.z + b * v.y + a * v.x; };
        s.right = transform(s.right);
        s.forward = transform(s.forward);
        s.up = transform(s.up);
    } else {
        s.right = yaw(s.right);
        s.forward = yaw(s.forward);
        s.up = yaw(s.up);
    }
    if (--s.renormalizeCounter < 0) {
        s.right = normalize(s.right);
        s.forward = normalize(s.forward);
        s.up = normalize(s.up);
        s.renormalizeCounter = 8;
    }
}
} // namespace rq
