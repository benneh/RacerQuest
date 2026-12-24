// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "mirror_track.hpp"
namespace rq {
// Retail211 initialization: normalize X/Y only; retain the unnormalized Z
// cross-product. A non-unit authored direction therefore affects vertical scale.
inline Mat4 originalFlamePlacement(const TrackTrigger &trigger) {
    auto crossOriginal = [](Vec3 a, Vec3 b) {
        return Vec3{float(double(a.y) * b.z - double(a.z) * b.y),
                    float(double(a.z) * b.x - double(a.x) * b.z),
                    float(double(a.x) * b.y - double(a.y) * b.x)};
    };
    auto unit = [](Vec3 v) {
        const float n = float(std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z));
        return n >= .0001f ? v * (1.f / n) : v;
    };
    Vec3 y = trigger.direction, x = crossOriginal(y, {0, 0, 1}), z = crossOriginal(x, y);
    x = unit(x);
    y = unit(y);
    Mat4 result;
    const Vec3 columns[]{x, y, z};
    for (unsigned i = 0; i < 3; ++i) {
        result.m[i * 4] = columns[i].x;
        result.m[i * 4 + 1] = columns[i].y;
        result.m[i * 4 + 2] = columns[i].z;
    }
    result.m[12] = trigger.center.x;
    result.m[13] = trigger.center.y;
    result.m[14] = float(double(trigger.center.z) - double(trigger.height) * .5);
    return result;
}
struct FlameScenery {
    struct Instance {
        uint32_t source = 0, target = 0;
        Mat4 world; // VR coordinates, with the shared root scale applied.
        float stretch = 1;
    };
    EnergyBinderAsset asset;
    std::vector<Instance> instances;
};
inline FlameScenery loadFlameScenery(const std::string &directory, unsigned planet, const Track &track,
                                     bool mirrored) {
    FlameScenery result;
    for (auto head : track.triggerInitializationHeads)
        for (auto p = head; p; p = track.triggers.at(p).next) {
            const auto &trigger = track.triggers.at(p);
            if (trigger.type != 211)
                continue;
            if (planet != 4 && planet != 5)
                throw std::runtime_error("Flame spawner on unsupported planet");
            auto world = originalFlamePlacement(trigger);
            if (planet == 5)
                for (unsigned i = 0; i < 12; ++i)
                    world.m[i] *= 2.4f;
            float columns = 0, rows = 0;
            for (unsigned c = 0; c < 3; ++c) {
                float column = 0, row = 0;
                for (unsigned r = 0; r < 3; ++r) {
                    column += std::abs(world.m[c * 4 + r]);
                    row += std::abs(world.m[r * 4 + c]);
                }
                columns = std::max(columns, column);
                rows = std::max(rows, row);
            }
            result.instances.push_back(
                {trigger.source, trigger.target, gameTransformToVR(world), std::sqrt(columns * rows)});
        }
    if (result.instances.empty())
        return result;
    const auto models = Bytes::read(directory + "/out_modelblock.bin");
    const auto textures = Bytes::read(directory + "/out_textureblock.bin");
    result.asset = parseFlameSceneryAsset(models.asset(317, 2, 1), textures);
    if (mirrored)
        mirrorTrack(result.asset.geometry);
    return result;
}
} // namespace rq
