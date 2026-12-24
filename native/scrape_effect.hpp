// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "scrape_lighting.hpp"
#include "sound_events.hpp"
namespace rq {
// Retail0x46ecd0 chooses the closer engine's lateral plane, then moves only
// contacts inside its half-width. Neva's joined-body layout bypasses this.
inline Vec3 originalScrapeProximity(Vec3 point, const Mat4 &right, const Mat4 &left,
                                   float width, bool joinedBody) {
    if (joinedBody)
        return point;
    const Vec3 a{right.m[0], right.m[1], right.m[2]}, b{left.m[0], left.m[1], left.m[2]};
    const float da = dot(point - right.point({}), a), db = dot(point - left.point({}), b);
    if (db * db <= da * da) {
        const float amount = -(width * .5f + db);
        return amount > 0 ? point + b * amount : point;
    }
    const float amount = -(da - width * .5f);
    return amount < 0 ? point + a * amount : point;
}
inline ScrapeLightContact originalPodContactSpray(Vec3 position, Vec3 direction, Vec3 right) {
    return {true, position + direction * 6, direction * -1, right, .2f};
}
// Retail0x477850 and0x481100; contact.point already includes the normal offset.
inline Mat4 originalScrapeSpray(ScrapeLightContact contact, OriginalRandom &random) {
    float along = contact.size, across = std::min(contact.size, .2f);
    if (double(random.next()) * 0x1p-31 < .5) {
        const float factor = float(double(random.next()) * 0x1p-31 * .5 + .25);
        along *= factor;
        across *= factor;
    }
    Vec3 right = contact.right;
    const float alignment = dot(contact.normal, right);
    if (alignment >= .95f || alignment <= -.95f)
        right = {0, 0, 1};
    const auto y = contact.normal * -1;
    const auto z = normalize(cross(right, y));
    const auto x = normalize(cross(y, z));
    Mat4 matrix;
    const Vec3 columns[] = {x * along, y * across, z * across, contact.point};
    for (unsigned col = 0; col < 4; ++col) {
        matrix.m[col * 4] = columns[col].x;
        matrix.m[col * 4 + 1] = columns[col].y;
        matrix.m[col * 4 + 2] = columns[col].z;
    }
    return matrix;
}
// Retail0x46ee20 shares this timer across all racers. No event on equal time.
inline OriginalSoundRequest originalScrapeSound(float &next, double now, OriginalRandom &random,
                                               bool wall = true, bool detailedModel = true) {
    // 0x46ee20 returns before timer/RNG/audio work when POD+0x344 is null.
    // Single-player rivals use a rigid Part model, not the detailed pod header.
    if (!detailedModel)
        return {};
    auto reschedule = [&] { next = float(double(random.next()) * 0x1p-31 * .25 + .5 + float(now)); };
    if (wall && now + .75 < next)
        reschedule();
    if (next >= float(now))
        return {};
    const float pitch = float(double(random.next()) * 0x1p-31 * double(.19999998807907104f) +
                              double(.30000001192092896f));
    reschedule();
    return {60, 5, pitch, .6f, false, false, 10, 500};
}
} // namespace rq
