// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine_plume.hpp"
#include "pod_exhaust.hpp"
namespace rq {
EnginePlumePose originalEnginePlume(const EnginePlumeInput &in, double dt) {
    EnginePlumePose out;
    if (!in.detailed)
        return out;
    const float speed = std::clamp(float(double(in.speed) * double(.001f)), 0.f, 1.f);
    const float turn = std::clamp(float(double(in.turn) * double(.01666666753590107f)), -1.f, 1.f);
    const double base = std::clamp(double(speed) * 255, 1., 50.);
    const float fade = std::clamp(float(double(in.speed) * double(.02f)), 0.f, 1.f);
    std::array<float, 2> density;
    density[0] = std::max(float((1 - std::max(-double(turn), 0.) * double(.8f)) * base), 1.f);
    density[1] = std::max(float((1 - std::max(double(turn), 0.) * double(.8f)) * base), 1.f);
    std::array<float, 2> damage;
    for (unsigned side = 0; side < 2; ++side) {
        double level = 1 - double(in.temperature) * double(.01f);
        // The right accumulator is stored as float before its comparisons.
        if (side == 0)
            level = float(level);
        for (unsigned p = side * 3; p < side * 3 + 3; ++p) {
            level = std::max(level, double(in.damage[p]));
            if (in.status[p] & 8)
                level = 1;
        }
        damage[side] = std::clamp(float((level - .5) * 2), 0.f, 1.f);
    }
    for (unsigned side = 0; side < 2; ++side) {
        auto &anchor = out.transforms[side];
        anchor = in.engines[side];
        Vec3 offset = in.profile.anchor;
        if (side)
            offset.x = -offset.x;
        // Match the original rotation's intermediate float storage.
        Vec3 v;
        float *components[] = {&v.x, &v.y, &v.z};
        for (unsigned r = 0; r < 3; ++r)
            *components[r] = float(double(offset.x) * anchor.m[r] + double(offset.y) * anchor.m[4 + r] +
                                   double(offset.z) * anchor.m[8 + r]);
        anchor.m[12] += v.x;
        anchor.m[13] += v.y;
        anchor.m[14] += v.z;
        for (unsigned r = 0; r < 3; ++r)
            std::swap(anchor.m[4 + r], anchor.m[8 + r]);
        auto &scale = out.transforms[side + 2];
        scale.m[0] = scale.m[5] = float(double(in.profile.width) * double(.01f));
        scale.m[10] = float(-(double(speed) * 3 + 9) * double(.01f));
        // Retail sends the opposite damage accumulator to each material.
        const float d = damage[1 - side];
        float rgb = float(std::min(double(d) * 4, 1.) * -255 + 255);
        const float blended = float((240. - density[side]) * d + density[side]);
        const float alpha = std::clamp(float(double(blended) * fade), 1.f, 254.f);
        if (in.flags1 & 0x4000)
            rgb = 0;
        const int c = int(std::clamp(rgb, 0.f, 255.f));
        out.colour[side] = {c, c, c, int(alpha)};
    }
    out.scroll = float((double(speed) * 3.5 + .5) * dt);
    out.written = in.present;
    out.materialWritten = in.materials & (in.present >> 2);
    out.visible = in.enabled ? in.present & 3 : 0;
    return out;
}
Mat4 enginePlumeMeshTransform(const PodModel::Plume &asset, const EnginePlumePose &pose, unsigned side,
                              Vec3 cameraPosition) {
    return originalComputedNodeTransform(pose.transforms.at(side), cameraPosition, {0, 0, 1}, asset.localUp,
                                         asset.orientation, asset.followCamera) *
           pose.transforms.at(side + 2);
}
void updateEnginePlumeMaterial(PodEffectMaterial &material, const EnginePlumePose &pose, unsigned side) {
    if (!(pose.materialWritten & (1u << side)))
        return;
    const auto &rgba = pose.colour.at(side);
    material.colour = {uint8_t(rgba[0]) / 255.f, uint8_t(rgba[1]) / 255.f, uint8_t(rgba[2]) / 255.f};
    material.alpha = uint8_t(rgba[3]) / 255.f;
    material.offset[1] =
        advanceOriginalTextureOffset(material.offset[1], material.resolution[1], pose.scroll);
}
} // namespace rq
