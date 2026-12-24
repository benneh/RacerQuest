// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ground_contact.hpp"
#pragma clang fp contract(off)
namespace rq {
float updateOriginalWallContact(MotionState &motion, Vec3 &position, Vec3 previous, Vec3 &normal,
                                const GroundContactHooks &hooks) {
    auto &s = motion.speed;
    Vec3 before = position;
    s.flags1 &= ~0x200u;
    double progress = (double(motion.lodDistance) - 400) * double(.0016666667070239782f);
    if (progress < 1 || (s.flags0 & 0x20) || (s.flags1 & 0x4000000)) {
        if (s.flags0 & 0x20) {
            hooks.scrapeMove(position, previous);
            Vec3 correction{float(double(position.x) - before.x + motion.wallPushback.x),
                            float(double(position.y) - before.y + motion.wallPushback.y),
                            float(double(position.z) - before.z + motion.wallPushback.z)};
            hooks.wallCollision(correction, normal);
        } else
            hooks.blockMove(position, before);
        return 0;
    }
    position.z = (s.flags0 & 15) == 2 ? hooks.splineHeight() : 0;
    normal = {0, 0, 1};
    if ((s.flags0 & 15) == 2)
        s.flags1 |= 2;
    return 2;
}
Vec3 updateOriginalGroundContact(MotionState &motion, GroundContactState &contact, HoverPads &pads,
                                 Vec3 &position, Vec3 previous, const GroundContactHooks &hooks) {
    auto &s = motion.speed;
    Vec3 before = position, normal{0, 0, 1};
    float distance = 2;
    auto progress = [&] { return (double(motion.lodDistance) - 400) * double(.0016666667070239782f); };
    if (progress() < 1 || (s.flags0 & 0x20) || (s.flags1 & 0x4000000)) {
        if (!(s.flags1 & 0x400000) || !(s.flags1 & 0x800000)) {
            distance = hooks.raycast(position, normal);
            s.flags1 = (s.flags1 & 0x800000) ? s.flags1 | 0x400000 : s.flags1 & ~0x400000u;
        } else {
            distance = position.z - contact.groundZ;
            normal = contact.normal;
            contact.terrain = contact.splineTerrain;
            s.flags1 |= 0x20000000;
        }
        if ((s.flags1 & 0x400) && normal.z < .05f) {
            normal.z = .05f;
            float squared = float(double(normal.y) * normal.y + double(normal.z) * normal.z +
                                  double(normal.x) * normal.x);
            float length = float(std::sqrt(double(squared)));
            if (length >= .0001f)
                normal = {normal.x / length, normal.y / length, normal.z / length};
        }
        contact.normal = normal;
        if (!(s.flags0 & 0x5000) && (std::abs(s.throttle) > .1f || !(s.flags0 & 0x2000)))
            hooks.slope((s.flags1 & 0x400) != 0, position, distance, normal);
        if (!(s.flags0 & 0x4000000))
            hooks.gravity(position, distance);
        if (distance < 0)
            distance = 2;
        if ((s.flags0 & 15) == 2 && !(s.flags0 & 0x20) && progress() >= 0 && progress() <= 1) {
            float z = hooks.splineHeight();
            position.z = float(progress() * (double(z) - position.z) + position.z);
        }
        if (!(s.flags1 & 0x800000)) {
            if (!(s.flags0 & 0x20))
                hooks.blockMove(position, before);
            else {
                Vec3 beforeScrape = position;
                hooks.scrapeMove(position, previous);
                Vec3 correction{float(double(position.x) - beforeScrape.x + motion.wallPushback.x),
                                float(double(position.y) - beforeScrape.y + motion.wallPushback.y),
                                float(double(position.z) - beforeScrape.z + motion.wallPushback.z)};
                hooks.wallCollision(correction, normal);
            }
        }
        if ((double(motion.lodDistance) - 40) * double(.01666666753590107f) >= 1) {
            for (auto &pad : pads.transforms)
                pad.m[14] = -100000;
        } else
            distance = hooks.hoverPads(position, distance, normal);
    } else {
        contact.terrain = contact.splineTerrain;
        s.flags1 |= 0x20000000;
        if ((s.flags0 & 15) == 2)
            position.z = hooks.splineHeight();
        if ((s.flags0 & 15) == 2)
            s.flags1 |= 2;
    }
    s.groundDistance = distance;
    return normal;
}
} // namespace rq
