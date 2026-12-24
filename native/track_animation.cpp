// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fireball.hpp"
#include "pod_animation.hpp"
namespace rq {
void restartTrackEffect(Track &effect) {
    auto restart = [](auto &channel) {
        channel.clock.flags |= 0x11000000;
        channel.clock.time = 0;
        channel.clock.key = originalAnimationKey(channel.times, 0);
    };
    for (auto &channel : effect.transformAnimations)
        restart(channel);
    for (auto &channel : effect.textureAnimations)
        restart(channel);
}
void stopTrackEffect(Track &effect) {
    restartTrackEffect(effect);
    for (auto &channel : effect.transformAnimations)
        channel.clock.flags &= ~0x10000000u;
    for (auto &channel : effect.textureAnimations)
        channel.clock.flags &= ~0x10000000u;
}
bool trackEffectDone(const Track &effect) {
    auto done = [](const auto &channel) {
        return !(channel.clock.flags & 0x10000000) || channel.clock.time >= channel.completionTime;
    };
    for (const auto &channel : effect.transformAnimations)
        if (done(channel))
            return true;
    for (const auto &channel : effect.textureAnimations)
        if (done(channel))
            return true;
    return false;
}
void updateTrackTransformAnimations(Track &track, double dt) {
    for (auto &channel : track.transformAnimations) {
        auto &clock = channel.clock;
        if ((clock.flags & 0x80000000) || !(clock.flags & 0x10000000))
            continue;
        updateOriginalAnimationClock(clock, channel.times, dt);
        auto &matrix = track.animationTargets.at(channel.target).local;
        if (!channel.translations.empty()) {
            Vec3 p = originalAnimationVec3(channel.times, channel.translations, clock.time, clock.key);
            if(clock.flags&0x20000000) {
                const auto from=originalAnimationVec3(channel.times,channel.translations,float(clock.transitionTime),clock.transitionKey);
                p=from*(1-clock.transitionFactor)+p*clock.transitionFactor;
            }
            matrix.m[12] = p.x;
            matrix.m[13] = p.y;
            matrix.m[14] = p.z;
        } else {
            auto a =
                originalAnimationAxisAngle(channel.times, channel.rotations, clock.time, clock.key);
            if(clock.flags&0x20000000) {
                const auto from=originalAnimationAxisAngle(channel.times,channel.rotations,float(clock.transitionTime),clock.transitionKey);
                a=originalBlendAxisAngle(from,a,clock.transitionFactor);
            }
            auto rotation =
                originalPodPartRotation(Mat4{}, std::abs(a[3]) >= .0001f ? a[3] : 0, {a[0], a[1], a[2]});
            // Retail rotation replacement retains the node's translation and scale.
            for (unsigned col = 0; col < 3; ++col) {
                const unsigned k = col * 4;
                const float scale = float(std::sqrt(double(matrix.m[k]) * matrix.m[k] +
                                                    double(matrix.m[k + 1]) * matrix.m[k + 1] +
                                                    double(matrix.m[k + 2]) * matrix.m[k + 2]));
                for (unsigned row = 0; row < 3; ++row)
                    matrix.m[k + row] = rotation.m[k + row] * scale;
            }
        }
    }
    Mat4 reflection;
    reflection.m[0] = -1;
    for (unsigned i = 0; i < track.transformNodes.size(); ++i) {
        const auto &node = track.transformNodes[i];
        Mat4 local =
            node.animationTarget < 0 ? node.local : track.animationTargets.at(node.animationTarget).local;
        if (track.animationMirrored && node.animationTarget >= 0)
            local = reflection * local * reflection;
        if (node.pivotEnabled)
            local = pivotedNodeTransform(local, node.pivot);
        track.animatedWorldTransforms[i] =
            node.parent < 0 ? local : track.animatedWorldTransforms.at(node.parent) * local;
    }
}
} // namespace rq
