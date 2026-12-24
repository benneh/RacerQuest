// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fireball.hpp"
#include "pod_animation.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
namespace {
Vec3 unit(Vec3 v) {
    const float n = float(std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z));
    if (n >= .0001f)
        return {v.x / n, v.y / n, v.z / n};
    return v;
}
Vec3 crossOriginal(Vec3 a, Vec3 b) {
    return {float(double(a.y) * b.z - double(a.z) * b.y), float(double(a.z) * b.x - double(a.x) * b.z),
            float(double(a.x) * b.y - double(a.y) * b.x)};
}
constexpr double radians = 3.14159265358979323846 / 180.;
std::array<float, 2> sincos(float angle) {
    return {float(std::sin(double(angle) * radians)), float(std::cos(double(angle) * radians))};
}
float acosDegrees(float value) {
    return float(90. - originalArcSinDegrees(value));
}
AxisAngle quaternion(AxisAngle a) {
    const auto trig = sincos(float(double(a[3]) * .5));
    const Vec3 axis = unit({a[0], a[1], a[2]});
    return {axis.x * trig[0], axis.y * trig[0], axis.z * trig[0], trig[1]};
}
} // namespace
bool spawnOriginalFireball(FireballState &s, OriginalRandom &random, bool available, bool done, int engine,
                           const std::array<Vec3, 3> &anchors, Vec3 pos, float scale) {
    if (!available || !done)
        return false;
    if (engine >= 3)
        throw std::runtime_error("Invalid fireball engine");
    s.engine = engine;
    Vec3 a, b;
    float *av[] = {&a.x, &a.y, &a.z}, *bv[] = {&b.x, &b.y, &b.z};
    for (unsigned i = 0; i < 3; ++i) {
        *av[i] = float(double(float(random.next())) * 4.6566128730773926e-10 * double(.99f) + double(.01f));
        if (random.next() & 1)
            *av[i] = -*av[i];
        *bv[i] = float(double(float(random.next())) * 4.6566128730773926e-10 * double(.99f) + double(.01f));
        if (random.next() & 1)
            *bv[i] = -*bv[i];
    }
    Vec3 c = crossOriginal(a, b);
    b = crossOriginal(c, a);
    Vec3 axes[] = {unit(a), unit(b), unit(c)};
    const float spread = float(double(scale) * 1.5 - scale);
    s.transform = Mat4{};
    for (unsigned i = 0; i < 3; ++i) {
        float n = float(double(float(random.next())) * 4.6566128730773926e-10 * spread + scale);
        axes[i] = axes[i] * n;
        s.transform.m[4 * i] = axes[i].x;
        s.transform.m[4 * i + 1] = axes[i].y;
        s.transform.m[4 * i + 2] = axes[i].z;
    }
    if (engine >= 0)
        pos = anchors[engine];
    s.transform.m[12] = pos.x;
    s.transform.m[13] = pos.y;
    s.transform.m[14] = pos.z;
    s.visible = true;
    return true;
}
void updateOriginalFireball(FireballState &s, bool available, bool done, const std::array<Vec3, 3> &anchors) {
    if (!available)
        return;
    if (done) {
        s.visible = false;
        s.engine = -1;
        s.transform.m[14] = -50000;
        return;
    }
    if (s.engine >= 0) {
        const auto p = anchors.at(s.engine);
        s.transform.m[12] = p.x;
        s.transform.m[13] = p.y;
        s.transform.m[14] = p.z;
    }
    s.visible = true;
}
AxisAngle originalAnimationAxisAngle(const std::vector<float> &times, const std::vector<AxisAngle> &values,
                                     float time, int key) {
    if (key < 0 || size_t(key + 1) >= times.size() || values.size() != times.size())
        throw std::runtime_error("Invalid rotation key");
    if (time > times[key + 1])
        return values[key + 1];
    if (time <= times[key])
        return values[key];
    const float t = float((double(time) - times[key]) / (double(times[key + 1]) - times[key]));
    return originalBlendAxisAngle(values[key],values[key+1],t);
}
AxisAngle originalBlendAxisAngle(AxisAngle from,AxisAngle to,float t) {
    auto a = quaternion(from), b = quaternion(to);
    double dot = 0;
    for (unsigned i = 0; i < 4; ++i)
        dot += double(a[i]) * b[i];
    if (dot < 0) {
        for (auto &v : a)
            v = -v;
        dot = -dot;
    }
    const float angle = acosDegrees(float(std::min(dot, 1.)));
    float fa = 1.f - t, fb = t;
    if (angle > 1e-5f) {
        const float sine = sincos(angle)[0];
        fa = sincos(float((1. - double(t)) * angle))[0] / sine;
        fb = sincos(t * angle)[0] / sine;
    }
    AxisAngle q;
    for (unsigned i = 0; i < 4; ++i)
        q[i] = float(double(fa) * a[i] + double(fb) * b[i]);
    const double square = (double(q[1]) * q[1] + double(q[2]) * q[2]) + double(q[0]) * q[0];
    if (std::abs(square) >= 1e-5f) {
        const float half = acosDegrees(q[3]);
        const float sine = sincos(half)[0];
        if (std::abs(sine) >= 1e-5f) {
            const Vec3 axis = unit({q[0] / sine, q[1] / sine, q[2] / sine});
            return {axis.x, axis.y, axis.z, half * 2};
        }
    }
    return {0, 0, 1, 0};
}
bool originalFireballAnimationDone(const FireballAsset &asset) {
    for (const auto &channel : asset.channels)
        if (!(channel.clock.flags & 0x10000000) || channel.clock.time >= channel.completionTime)
            return true;
    return false;
}
void restartOriginalFireballAnimation(FireballAsset &asset) {
    for (auto &channel : asset.channels) {
        // AnimationSetTime marks a reset so the next update samples time zero.
        channel.clock.flags |= 0x11000000;
        channel.clock.time = 0;
        channel.clock.key = originalAnimationKey(channel.times, 0);
        channel.clock.speed = 3;
    }
}
PodSteeringPose updateOriginalFireballAnimation(FireballAsset &asset, double dt) {
    PodSteeringPose pose;
    for (unsigned i = 0; i < asset.channels.size(); ++i) {
        auto &ch = asset.channels[i];
        auto &clock = ch.clock;
        if ((clock.flags & 0x80000000) || !(clock.flags & 0x10000000))
            continue;
        updateOriginalAnimationClock(clock, ch.times, dt);
        Mat4 matrix = ch.rest;
        if (!ch.translations.empty()) {
            const Vec3 p = originalAnimationVec3(ch.times, ch.translations, clock.time, clock.key);
            matrix.m[12] = p.x;
            matrix.m[13] = p.y;
            matrix.m[14] = p.z;
        } else {
            const auto rotation = originalAnimationAxisAngle(ch.times, ch.rotations, clock.time, clock.key);
            matrix = originalPodPartRotation(Mat4{}, std::abs(rotation[3]) >= .0001f ? rotation[3] : 0,
                                             {rotation[0], rotation[1], rotation[2]});
            for (unsigned k = 12; k < 15; ++k)
                matrix.m[k] = ch.rest.m[k];
        }
        pose.transforms[i] = matrix;
        pose.written |= uint64_t(1) << i;
    }
    return pose;
}
void SharedFireball::load(FireballAsset source) {
    asset = std::move(source);
    loaded = true;
    ownerSlot = -1;
    state = {};
    pose = {};
    materialSelection.fill(-1);
    for (unsigned i = 0; i < 8; ++i)
        initialClocks[i] = asset.channels[i].clock;
    // Loaded animations run while the shared scene node is initially hidden.
    // Their authored speed is retained until the first accepted burst.
}
bool SharedFireball::spawn(int owner, int engine, const std::array<Vec3, 3> &anchors, Vec3 position,
                           float scale, OriginalRandom &random, const std::vector<unsigned> &palette) {
    if (owner < 0)
        throw std::runtime_error("Invalid fireball owner");
    if (!spawnOriginalFireball(state, random, loaded, loaded && originalFireballAnimationDone(asset), engine,
                               anchors, position, scale))
        return false;
    ownerSlot = owner;
    restartOriginalFireballAnimation(asset);
    if (!palette.empty())
        for (auto &selected : materialSelection) {
            materialCursor = (materialCursor + 1) % unsigned(palette.size());
            selected = int(palette.at(materialCursor));
        }
    // Time-zero transforms are sampled by the next scene animation update.
    return true;
}
void SharedFireball::reset() {
    ownerSlot = -1;
    state = {};
    pose = {};
    if (loaded) {
        for (unsigned i = 0; i < 8; ++i)
            asset.channels[i].clock = initialClocks[i];
    }
}
FireballAsset::Material SharedFireball::materialForMesh(size_t index) const {
    const auto &mesh = asset.geometry.meshes.at(index);
    int selection = materialSelection.at(asset.meshGroups.at(index));
    if (selection < 0)
        return {mesh.texture, mesh.visibleFaces, mesh.effect, mesh.textureMirror};
    auto material = asset.materials.at(selection);
    const auto &m = mesh.inverseBind.m;
    if (dot(cross({m[0], m[1], m[2]}, {m[4], m[5], m[6]}), {m[8], m[9], m[10]}) < 0 &&
        material.visibleFaces != 3)
        material.visibleFaces = 3 - material.visibleFaces;
    return material;
}
void SharedFireball::advance(double dt) {
    if (!loaded)
        return;
    pose = updateOriginalFireballAnimation(asset, dt);
    if (ownerSlot >= 0 && originalFireballAnimationDone(asset)) {
        updateOriginalFireball(state, true, true, {});
        ownerSlot = -1;
    }
}
void SharedFireball::follow(int owner, const std::array<Vec3, 3> &anchors) {
    if (loaded && ownerSlot >= 0 && owner == ownerSlot)
        updateOriginalFireball(state, true, originalFireballAnimationDone(asset), anchors);
}
} // namespace rq
