// SPDX-License-Identifier: AGPL-3.0-or-later
#include "smoke.hpp"
#include "pod_animation.hpp"
#include "pod_exhaust.hpp"
#include <stdexcept>
namespace rq {
SmokeState spawnOriginalSmoke(int type, uint32_t flags, float lifetime, Vec3 position, float scale) {
    if (type != 2 && type != 3 && type != 6 && type != 8)
        throw std::runtime_error("Unsupported original smoke type");
    SmokeState s;
    s.type = type;
    s.flags = flags;
    s.active = true;
    s.count = 5;
    s.lifetime = lifetime;
    s.transform = Mat4::translation(position);
    s.transform.m[0] = s.transform.m[5] = s.transform.m[10] = scale;
    s.velocity = type == 2 || type == 3 ? Vec3{0, 0, scale * 10} : Vec3{0, scale * -10, 0};
    auto &v = s.values;
    v[FadeIn] = .1f;
    v[FadeOut] = .5f;
    v[WidthStart] = scale;
    v[WidthEnd] = scale * (type == 2 || type == 3 ? 5 : 3);
    v[LengthStart] = scale * 10;
    v[LengthEnd] = scale * 5;
    v[SpinStart] = 360;
    v[SpinEnd] = -9;
    v[ScrollStart] = type == 8 ? 2.4f : 1.4f;
    v[ScrollEnd] = type == 8 ? .5f : 0;
    v[Duration] = 3;
    v[ReservedA] = 1;
    v[ReservedB] = .5f;
    v[RedStart] = v[GreenStart] = v[BlueStart] = v[AlphaStart] = v[AlphaEnd] = 1;
    return s;
}
void tickOriginalSmoke(SmokeState &s, double dt) {
    if (!s.active)
        return;
    if (s.lifetime <= 0) {
        s.lifetime = 0;
        if (!(s.flags & 1))
            s.active = false;
        return;
    }
    s.lifetime = float(double(s.lifetime) - dt);
    auto &v = s.values;
    if (v[WindowFront] < 1)
        v[WindowFront] = float(double(v[WindowFront]) + dt * 4 / v[Duration]);
    if (s.lifetime < v[Duration])
        v[WindowTail] = float(double(v[WindowTail]) + dt * 4 / v[Duration]);
}
std::array<SmokeParticle, 5> animateOriginalSmoke(SmokeState &s, double dt, uint8_t present,
                                                  uint8_t materials) {
    std::array<SmokeParticle, 5> result{};
    if (!s.active)
        return result;
    if (s.count < 0 || s.count > 5 || s.values[Duration] <= 0)
        throw std::runtime_error("Invalid smoke parameters");
    auto &v = s.values;
    auto norm = [](Vec3 a) {
        const float n = float(std::sqrt(double(a.x) * a.x + double(a.y) * a.y + double(a.z) * a.z));
        return n >= .0001f ? Vec3{a.x / n, a.y / n, a.z / n} : a;
    };
    auto crossOriginal = [](Vec3 a, Vec3 b) {
        return Vec3{float(double(a.y) * b.z - double(a.z) * b.y),
                    float(double(a.z) * b.x - double(a.x) * b.z),
                    float(double(a.x) * b.y - double(a.y) * b.x)};
    };
    for (int i = 0; i < s.count; ++i) {
        if (!(present & (1 << i)))
            continue;
        auto &p = result[i];
        const double phaseBase = double(s.lifetime) / v[Duration] + double(i) / s.count;
        const int cycle = int(phaseBase - (phaseBase < 0 ? double(.9999989867210388f) : 0.));
        const float phase = std::clamp(float(1 - (phaseBase - cycle)), 0.f, 1.f);
        const double squared = double(phase) * phase;
        const float width = float(double(v[WidthStart]) + (double(v[WidthEnd]) - v[WidthStart]) * squared);
        const float length =
            float(double(v[LengthStart]) + (double(v[LengthEnd]) - v[LengthStart]) * squared);
        const Vec3 direction = norm(s.velocity);
        Vec3 up = std::abs(double(direction.z)) > .9 ? Vec3{0, 1, 0} : Vec3{0, 0, 1};
        Vec3 across = crossOriginal(up, direction);
        up = norm(crossOriginal(direction, across));
        across = norm(across);
        const float w = width * .01f, l = length * .01f;
        const Vec3 axes[] = {across * w, up * w, direction * l};
        Mat4 matrix;
        for (unsigned c = 0; c < 3; ++c) {
            matrix.m[c * 4] = axes[c].x;
            matrix.m[c * 4 + 1] = axes[c].y;
            matrix.m[c * 4 + 2] = axes[c].z;
        }
        v[Spin0 + i] =
            float(((double(v[SpinEnd]) - v[SpinStart]) * phase + v[SpinStart]) * dt + v[Spin0 + i]);
        p.transform = originalPodPartRotation(matrix, v[Spin0 + i], {0, 0, 1});
        for (unsigned axis = 0; axis < 3; ++axis) {
            const float velocity = axis == 0 ? s.velocity.x : axis == 1 ? s.velocity.y : s.velocity.z;
            p.transform.m[12 + axis] = float(double(s.transform.m[12 + axis]) + double(phase) * velocity);
        }
        for (unsigned c = 0; c < 4; ++c)
            p.colour[c] = int(((double(v[RedEnd + c]) - v[RedStart + c]) * phase + v[RedStart + c]) * 255);
        int &alpha = p.colour[3];
        if (phase < v[FadeIn] && v[FadeIn] > 0)
            alpha = int(double(phase) / v[FadeIn] * alpha);
        if (phase > v[FadeOut] && v[FadeOut] < 1)
            alpha = int(double(alpha) - double(alpha) * (double(phase) - v[FadeOut]) / (1. - v[FadeOut]));
        if (phase > v[WindowFront])
            alpha = int(double(alpha) * (1 - (double(phase) - v[WindowFront]) * 4));
        if (phase < v[WindowFront])
            alpha = int(double(alpha) * (1 - (double(v[WindowTail]) - phase) * 4));
        for (auto &c : p.colour)
            c = std::clamp(c, 0, 255);
        p.scroll = float(((double(v[ScrollEnd]) - v[ScrollStart]) * phase + v[ScrollStart]) * dt);
        p.written = true;
        p.visible = alpha >= 2;
        p.materialWritten = (materials & (1 << i)) != 0;
    }
    return result;
}
void updateOriginalDamageSmoke(std::array<SmokeState, 2> &smoke, const DamageSmokeInput &in) {
    if (!in.detailed)
        return;
    for (unsigned side = 0; side < 2; ++side) {
        bool burning = false;
        for (unsigned p = side * 3; p < side * 3 + 3; ++p)
            burning |= (in.status[p] & 8) != 0;
        auto &s = smoke[side];
        if (!burning && !s.active)
            continue;
        const auto &engine = in.engines[1 - side];
        Vec3 pos, velocity;
        float *coords[] = {&pos.x, &pos.y, &pos.z};
        float *speeds[] = {&velocity.x, &velocity.y, &velocity.z};
        for (unsigned axis = 0; axis < 3; ++axis) {
            *coords[axis] = float(double(engine.m[12 + axis]) - 2. * engine.m[4 + axis]);
            if (in.pilot == 14)
                *coords[axis] = float(double(*coords[axis]) + (side ? 2. : -2.) * engine.m[axis]);
            *speeds[axis] = engine.m[4 + axis] * -20;
        }
        if (burning) {
            if (!s.active)
                s = spawnOriginalSmoke(6, 0, 1000, pos, 1);
            else
                s.lifetime = 5;
        }
        s.transform.m[12] = pos.x;
        s.transform.m[13] = pos.y;
        s.transform.m[14] = pos.z;
        s.velocity = velocity;
    }
    if ((in.flags0 & 0x87800) || (in.flags1 & 0x4000))
        for (auto &s : smoke)
            if (s.active)
                s.lifetime = 0;
}
void updateSmokeMaterial(PodEffectMaterial &material, const SmokeParticle &particle) {
    if (!particle.materialWritten)
        return;
    material.colour = {particle.colour[0] / 255.f, particle.colour[1] / 255.f, particle.colour[2] / 255.f};
    material.alpha = particle.colour[3] / 255.f;
    material.offset[1] =
        advanceOriginalTextureOffset(material.offset[1], material.resolution[1], particle.scroll);
}
SmokeHandle SmokePool::spawn(int type, uint32_t flags, float lifetime, Vec3 position, float scale) {
    for (unsigned i = 0; i < capacity; ++i) {
        if (states[i].active)
            continue;
        states[i] = spawnOriginalSmoke(type, flags, lifetime, position, scale);
        if (++generations[i] == 0)
            ++generations[i];
        return {int(i), generations[i]};
    }
    return {};
}
SmokeState *SmokePool::get(SmokeHandle h) {
    return h.slot >= 0 && unsigned(h.slot) < capacity && states[h.slot].active &&
                   generations[h.slot] == h.generation
               ? &states[h.slot]
               : nullptr;
}
void SmokePool::tick(double dt) {
    for (auto &state : states)
        tickOriginalSmoke(state, dt);
}
void updateOriginalDamageSmoke(SmokePool &pool, std::array<SmokeHandle, 2> &owners,
                               const DamageSmokeInput &input) {
    // Reuse the original controller calculation, then resolve its two nullable
    // owner handles through the bounded scene pool in original side order.
    std::array<SmokeState, 2> states;
    for (unsigned side = 0; side < 2; ++side)
        if (auto *state = pool.get(owners[side]))
            states[side] = *state;
    updateOriginalDamageSmoke(states, input);
    for (unsigned side = 0; side < 2; ++side) {
        auto *state = pool.get(owners[side]);
        if (!state && states[side].active) {
            owners[side] = pool.spawn(6, 0, 1000, {}, 1);
            state = pool.get(owners[side]);
        }
        if (state)
            *state = states[side];
    }
}
void spawnOriginalExplosionSmoke(SmokePool &pool, Vec3 position) {
    pool.spawn(3, 0, 2, position, 1);
    pool.spawn(3, 0, 2.2f, position, 3);
}
} // namespace rq
