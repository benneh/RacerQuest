// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pod_exhaust.hpp"
#include "pod_animation.hpp"
namespace rq {
PodExhaustPose updateOriginalPodExhaust(PodExhaustState &s, const PodExhaustInput &in, OriginalRandom &rng) {
    PodExhaustPose out;
    if (in.livePod && !in.detailed)
        return out;
    bool boost = in.livePod && ((in.flags0 & 0x800000) || (in.flags1 & 0x2000));
    std::array<float, 2> power{{std::max(in.displayPower[0], 0.f), std::max(in.displayPower[1], 0.f)}};
    if (in.debugFullPower) {
        power = {1, 1};
        boost = false;
    }
    if (in.livePod) {
        for (unsigned side = 0; side < 2; ++side) {
            double target = in.throttle;
            if (in.flags1 & 8)
                target *= .5;
            bool damaged = false;
            for (unsigned p = side * 3; p < side * 3 + 3; ++p)
                damaged |= (in.engineStatus[p] & 4) != 0;
            if (damaged)
                target *= double(.2f);
            power[side] = s.power[side] = float((target + s.power[side]) * .5);
        }
    }
    constexpr double randomScale = 4.656612873077393e-10;
    for (unsigned side = 0; side < 2; ++side) {
        if (!(in.present & (1u << side)))
            continue;
        float scale = float(double(rng.next()) * randomScale * double(.20000004768371582f) + 1);
        rng.next();
        float angle = float(in.time * 30.);
        float alpha = 1;
        if (power[side] < .25f) {
            scale *= power[side];
            if (!in.livePod)
                alpha = power[side];
        }
        if (in.pilot == 4 || in.pilot == 6 || in.pilot == 16) {
            scale = 1;
            angle = 0;
            alpha = float(double(rng.next()) * randomScale * double(.10000002384185791f) -
                          double(-.8999999761581421f));
        } else if (in.pilot == 8 || in.pilot == 10)
            angle = 0;
        auto &m = out.transforms[side];
        m = originalPodPartRotation({}, angle, {0, 1, 0});
        for (unsigned c : {0u, 2u})
            for (unsigned r = 0; r < 3; ++r)
                m.m[c * 4 + r] *= scale;
        out.alpha[side] = int(double(alpha) * 255.);
        out.written |= 1u << side;
        out.materialWritten |= 1u << side;
    }
    for (unsigned side = 0; side < 2; ++side) {
        const unsigned jet = side + 2;
        if (!(in.present & (1u << jet)))
            continue;
        rng.next();
        float scale = float(double(rng.next()) * randomScale * .25 + 1);
        rng.next();
        scale *= power[side];
        if (boost)
            scale = float(double(rng.next()) * randomScale * double(.6999998092651367f) + 3.5);
        rng.next();
        out.transforms[jet].m[5] = scale;
        out.written |= 1u << jet;
        if (in.materials & (1u << jet))
            out.materialWritten |= 1u << jet;
    }
    return out;
}
int16_t advanceOriginalTextureOffset(int16_t offset, int16_t resolution, float amount) {
    int16_t next = int16_t(int(double(resolution) * amount + offset));
    if (next > resolution)
        next = int16_t(next - resolution);
    if (next < 0)
        next = int16_t(next + resolution);
    return next;
}
void mergePodExhaustTransforms(PodSteeringPose &scene, const PodExhaustPose &pose) {
    const unsigned headers[] = {28, 42, 29, 43};
    for (unsigned i = 0; i < 4; ++i)
        if (pose.written & (1u << i)) {
            scene.transforms[headers[i]] = pose.transforms[i];
            scene.written |= uint64_t(1) << headers[i];
        }
}
void updatePodExhaustMaterial(PodEffectMaterial &material, const PodExhaustPose &pose) {
    if (material.part < 0 || !material.animated || !(pose.materialWritten & (1u << material.part)))
        return;
    material.alpha = uint8_t(pose.alpha[material.part]) / 255.f;
    if (material.part >= 2)
        material.offset[0] = advanceOriginalTextureOffset(material.offset[0], material.resolution[0], .11f);
}
void resetPodExhaustMaterial(PodEffectMaterial &material) {
    material.offset = material.initialOffset;
    material.alpha = material.initialAlpha;
    material.colour = material.initialColour;
}
} // namespace rq
