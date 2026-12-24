// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <cstdint>
namespace rq {
// Values remain in the original game's coordinates and 0..255 colour units
// until the renderer converts them. Terrain flags: point source=4,
// spatial intensity stripes=8, replace persistent default=16.
struct TerrainLight {
    uint16_t flags = 0;
    Vec3 ambient{64, 64, 64}, colour{255, 255, 255}, direction{0, 0, -1};
    Vec3 stripeAxis{0, 1, 0};
};
struct TerrainLightingState {
    TerrainLight fallback, target, current, previous;
    uint32_t behaviorSource = UINT32_MAX;
    uint32_t flags = 0x80000000;
    float remaining = 0;
};
struct TerrainLightBinding {
    uint32_t source = 0;
    TerrainLight light;
};
struct RenderLight {
    Vec3 ambient{64.f / 255, 64.f / 255, 64.f / 255}, colour{1, 1, 1}, direction{0, 120.f / 128, 0};
    Vec3 secondaryColour{}, secondaryDirection{};
};
// Retail 0x483840 truncates colour and length-120 direction to signed shorts;
// the renderer negates the direction, then divides it by128 in its dot product.
inline RenderLight renderTerrainLight(const TerrainLight &light) {
    auto quantize = [](Vec3 v, float divisor) {
        return Vec3{int16_t(v.x) / divisor, int16_t(v.y) / divisor, int16_t(v.z) / divisor};
    };
    const float size = length(light.direction);
    const auto direction = size < .01f ? Vec3{0, 0, -1} : light.direction * (120 / size);
    return {quantize(light.ambient, 255), quantize(light.colour, 255),
            gameDirectionToVR(quantize(direction, -128))};
}
// Retail 0x451800. A null/zero-flags behavior selects the most recently authored
// default. The caller invokes this on behavior changes, not every mesh change.
inline void loadTerrainLight(TerrainLightingState &state, const TerrainLight *behavior, double dt) {
    if (behavior && behavior->flags) {
        auto light = *behavior;
        light.stripeAxis = normalize(light.stripeAxis);
        if (!(light.flags & 4))
            light.direction = normalize(light.direction);
        if (light.flags & 16)
            state.fallback = light;
        state.target = light;
    } else
        state.target = state.fallback;
    state.flags = (state.flags & ~12u) | ((state.target.flags & 4) ? 8u : 0u) |
                  ((state.target.flags & 8) ? 4u : 0u) | 3u;
    state.remaining = float(1 + 2 * dt);
}
// Primary-bank portion of retail 0x451160. Scrape's random second light is
// intentionally separate; this routine never consumes the physics RNG.
inline void updateTerrainLight(TerrainLightingState &state, Vec3 position, double dt) {
    if (state.flags & 1) {
        if (state.flags & 0x80000000) {
            state.current = state.target;
            state.current.direction = normalize(state.current.direction);
            state.flags &= ~0x80000003u;
        } else {
            if (state.flags & 2) {
                state.previous = state.current;
                state.flags &= ~2u;
            }
            state.current = state.target;
        }
    }
    if (state.flags & 8)
        state.current.direction = normalize(position - state.target.direction);
    if (state.flags & 4) {
        const auto axis = state.target.stripeAxis;
        const double coordinate =
            double(position.x) * axis.x + double(position.y) * axis.y + double(position.z) * axis.z;
        const double period = coordinate * double(.01f);
        const int whole = int(period - (period < 0 ? double(.9999989867210388f) : 0));
        const float intensity = float(std::abs(50 - (coordinate - whole * 100.0)) * double(.02f));
        state.current.colour = state.target.colour * intensity;
    }
    if (state.flags & 1) {
        state.remaining = float(double(state.remaining) - 2 * dt);
        if (state.remaining < 0) {
            state.remaining = 0;
            state.flags &= ~1u;
        }
        const float old = state.remaining, next = 1 - old;
        state.current.ambient = state.current.ambient * next + state.previous.ambient * old;
        state.current.colour = state.current.colour * next + state.previous.colour * old;
        state.current.direction = state.current.direction * next + state.previous.direction * old;
    }
}
inline RenderLight advanceTerrainLight(TerrainLightingState &state, const TerrainLightBinding *binding,
                                       Vec3 position, double dt) {
    // No terrain while airborne preserves the previous light. A real mesh with
    // no behavior (source zero) instead requests the persistent default.
    if (binding && binding->source != state.behaviorSource) {
        state.behaviorSource = binding->source;
        loadTerrainLight(state, &binding->light, dt);
    }
    updateTerrainLight(state, position, dt);
    return renderTerrainLight(state.current);
}
} // namespace rq
