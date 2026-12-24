// SPDX-License-Identifier: AGPL-3.0-or-later
#include "model_animation.hpp"
#include <stdexcept>
namespace rq {
int originalAnimationKey(const std::vector<float> &times, float time) {
    if (times.size() < 2)
        throw std::runtime_error("Animation needs two keys");
    if (time < times.front())
        return 0;
    int key = int(times.size()) - 2;
    while (key > 0 && time < times[key])
        --key;
    return key;
}
namespace {
void update(ModelAnimationClock &s, const std::vector<float> &times, double dt, float globalSpeed,
            unsigned depth) {
    if (depth > 16)
        throw std::runtime_error("Animation transition recursion limit");
    s.flags &= ~0x40000000u;
    if (s.flags & 0x1000000)
        s.flags &= ~0x1000000u;
    else if (s.flags & 0x20000000) {
        if (!(s.transitionDuration > 0))
            throw std::runtime_error("Invalid animation transition duration");
        s.flags |= 0x40000000;
        const double factor = dt / s.transitionDuration + s.transitionFactor;
        s.transitionFactor = float(factor);
        if (factor >= 1) {
            s.flags &= ~0x20000000u;
            s.time = float((double(s.transitionFactor) - 1) * s.speed * globalSpeed * s.transitionDuration +
                           s.time);
        }
    } else
        s.time = float(double(s.speed) * globalSpeed * dt + s.time);
    float start = s.start, end = s.end, duration = s.duration;
    if (s.flags & 0x6000000) {
        if ((s.flags & 0x6000000) == 0x6000000)
            throw std::runtime_error("Ambiguous animation loop mode");
        if (s.time < s.start || s.time > s.end) {
            start = 0;
            end = duration = s.outsideDuration;
        } else if (s.flags & 0x2000000) {
            s.flags &= ~0x2000000u;
            s.flags |= 0x10;
        } else
            s.flags &= ~0x4000010u;
    }
    if (s.time > end || s.time < start) {
        const bool forward = s.time > end;
        const float boundary = forward ? end : start;
        if (!(s.flags & 0x10))
            s.time = boundary;
        else if (s.flags & 0x40) {
            if (!(s.loopTransition > 0))
                throw std::runtime_error("Invalid animation loop transition");
            s.flags |= 0x20000000;
            s.transitionDuration = s.loopTransition;
            s.transitionFactor = float((std::abs(double(s.time) - boundary) - dt) / s.loopTransition);
            s.transitionKey = originalAnimationKey(times, boundary);
            s.transitionTime = int(boundary);
            s.time = forward ? start : end;
            s.key = originalAnimationKey(times, s.time);
            update(s, times, dt, globalSpeed, depth + 1);
        } else {
            if (!(duration > 0))
                throw std::runtime_error("Invalid animation loop duration");
            unsigned wraps = 0;
            do {
                s.time = forward ? s.time - duration : s.time + duration;
                s.flags |= 0x40000000;
                if (++wraps > 10000)
                    throw std::runtime_error("Animation wrap limit");
            } while (forward ? s.time > end : s.time < start);
        }
        s.key = originalAnimationKey(times, s.time);
        return;
    }
    while (s.key > 0 && s.time < times.at(s.key))
        --s.key;
    while (s.key < int(times.size()) - 2 && s.time > times.at(s.key + 1))
        ++s.key;
}
} // namespace
void updateOriginalAnimationClock(ModelAnimationClock &clock, const std::vector<float> &times, double dt,
                                  float globalSpeed) {
    if (times.size() < 2 || clock.key < 0 || size_t(clock.key) >= times.size() - 1 || !std::isfinite(dt) ||
        !std::isfinite(globalSpeed))
        throw std::runtime_error("Invalid animation clock input");
    update(clock, times, dt, globalSpeed, 0);
}
unsigned originalAnimationTextureKey(const ModelAnimationClock &clock, const std::vector<float> &times) {
    if (times.size() < 2 || clock.key < 0 || size_t(clock.key) >= times.size() - 1)
        throw std::runtime_error("Invalid animation texture key");
    return unsigned(clock.key + (clock.time > times.at(clock.key + 1) ? 1 : 0));
}
Vec3 originalAnimationVec3(const std::vector<float> &times, const std::vector<Vec3> &values, float time,
                           int key) {
    if (times.size() < 2 || key < 0 || size_t(key) >= times.size() - 1 || values.size() != times.size())
        throw std::runtime_error("Invalid animation vector key");
    const float t0 = times.at(key), t1 = times.at(key + 1);
    const Vec3 a = values.at(key), b = values.at(key + 1);
    if (time > t1)
        return b;
    if (time <= t0)
        return a;
    const float factor = float((double(time) - t0) / (double(t1) - t0));
    const float inverse = 1.f - factor;
    const Vec3 scaled = b * factor;
    return {float(double(a.x) * inverse + scaled.x), float(double(a.y) * inverse + scaled.y),
            float(double(a.z) * inverse + scaled.z)};
}
float originalAnimationScalar(const std::vector<float> &times, const std::vector<float> &values, float time,
                              int key) {
    if (times.size() < 2 || values.size() != times.size() || key < 0 || size_t(key + 1) >= times.size())
        throw std::runtime_error("Invalid scalar animation key");
    if (time > times[key + 1])
        return values[key + 1];
    if (time <= times[key])
        return values[key];
    const float factor = float((double(time) - times[key]) / (double(times[key + 1]) - times[key]));
    return float(double(values[key]) * (1. - factor) + double(values[key + 1]) * factor);
}
int16_t originalTextureScrollOffset(float value, int resolution) {
    const double product = double(value) * resolution;
    if (resolution <= 0 || resolution > 32767 || !std::isfinite(product) || std::abs(product) >= 9e18)
        throw std::runtime_error("Invalid texture scroll resolution/value");
    const unsigned bits = uint16_t(int64_t(product));
    int offset = bits < 32768 ? int(bits) : int(bits) - 65536;
    // Retail retains the positive endpoint; ordinary modulo would turn it into zero.
    if (offset > resolution)
        offset = (offset - 1) % resolution + 1;
    if (offset < 0)
        offset = (offset % resolution + resolution) % resolution;
    return int16_t(offset);
}
Mat4 originalComputedNodeTransform(const Mat4 &parent, Vec3 cameraPosition, Vec3 cameraUp, Vec3 localUp,
                                   unsigned orientation, bool followCamera, bool enabled) {
    if (orientation > 3)
        throw std::runtime_error("Unsupported computed-node orientation");
    if (!enabled)
        return Mat4{};
    Mat4 result = parent;
    auto originalLength = [](Vec3 v) {
        return float(std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z));
    };
    auto originalNormalize = [&](Vec3 &v) {
        const float length = originalLength(v);
        if (length >= .0001f)
            v = {v.x / length, v.y / length, v.z / length};
        return length;
    };
    auto originalCross = [](Vec3 a, Vec3 b) {
        return Vec3{float(double(a.y) * b.z - double(a.z) * b.y),
                    float(double(a.z) * b.x - double(a.x) * b.z),
                    float(double(a.x) * b.y - double(a.y) * b.x)};
    };
    auto scaleAdd = [](Vec3 a, Vec3 b, float s) {
        return Vec3{float(double(b.x) * s + a.x), float(double(b.y) * s + a.y), float(double(b.z) * s + a.z)};
    };
    if (orientation) {
        const Vec3 px{parent.m[0], parent.m[1], parent.m[2]}, py{parent.m[4], parent.m[5], parent.m[6]},
            pz{parent.m[8], parent.m[9], parent.m[10]};
        Vec3 view = Vec3{parent.m[12], parent.m[13], parent.m[14]} - cameraPosition;
        originalNormalize(view);
        Vec3 x, y, z;
        float scale;
        if (orientation == 1 || orientation == 3) {
            Vec3 up = scaleAdd(scaleAdd(px * localUp.x, py, localUp.y), pz, localUp.z);
            scale = originalNormalize(up);
            x = originalCross(view, up);
            originalNormalize(x);
            if (orientation == 1) {
                z = up;
                y = originalCross(z, x);
            } else {
                y = view;
                z = originalCross(x, y);
            }
        } else {
            scale = originalLength(pz);
            y = view;
            x = originalCross(y, cameraUp);
            originalNormalize(x);
            z = originalCross(x, y);
        }
        const Vec3 axes[] = {x * scale, y * scale, z * scale};
        for (unsigned i = 0; i < 3; ++i) {
            result.m[i * 4] = axes[i].x;
            result.m[i * 4 + 1] = axes[i].y;
            result.m[i * 4 + 2] = axes[i].z;
        }
    }
    if (followCamera) {
        result.m[12] = cameraPosition.x;
        result.m[13] = cameraPosition.y;
        result.m[14] = cameraPosition.z;
    }
    return result;
}
} // namespace rq
