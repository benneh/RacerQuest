// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "terrain_lighting.hpp"
namespace rq {
// Latest qualifying wall contact survives fixed simulation steps until presented.
struct ScrapeLightContact {
    bool active = false;
    Vec3 point{};
    Vec3 normal{}, right{1, 0, 0};
    float size = 0;
    void record(bool hit, float speed, Vec3 up, Vec3 hitNormal, Vec3 contact,
                Vec3 bodyRight = {1, 0, 0}) {
        // Retail 0x477940: strictly above50, normal within the open +/-0.5 band.
        const double alignment = double(up.x) * hitNormal.x + double(up.y) * hitNormal.y +
                                 double(up.z) * hitNormal.z;
        if (hit && speed > 50 && alignment < .5 && -alignment < .5) {
            active = true;
            // 0x481100 offsets the spray matrix along the wall normal.
            point = contact + hitNormal * .3f;
            normal = hitNormal;
            right = bodyRight;
            size = speed * .002f;
        }
    }
    ScrapeLightContact take() {
        const auto result = *this;
        *this = {};
        return result;
    }
};
// Retail0x451160/0x483960 second-bank colour and direction. Use a separate
// presentation RNG in VR so refresh rate cannot change gameplay randomness.
inline void applyScrapeLight(RenderLight &light, ScrapeLightContact contact, Vec3 position,
                             OriginalRandom &random) {
    light.secondaryColour = light.secondaryDirection = {};
    if (!contact.active)
        return;
    const float intensity = float(double(float(random.next())) * 0x1p-31 * .5 + .5);
    TerrainLight source;
    source.colour = {float(int16_t(intensity * 200)), float(int16_t(intensity * 200)),
                     float(int16_t(intensity * 255))};
    // Original update normalizes first; the bank writer normalizes/quantizes again.
    source.direction = normalize(position - contact.point);
    const auto bank = renderTerrainLight(source);
    light.secondaryColour = bank.colour;
    light.secondaryDirection = bank.direction;
}
} // namespace rq
