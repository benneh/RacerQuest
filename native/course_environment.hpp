// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include <array>
namespace rq {
struct CourseEnvironmentBinding {
    uint32_t source = 0;
    uint16_t flags = 0;
    uint8_t fogFlags = 0;
    std::array<int, 3> colour{};
    int16_t fogStart = 0, farDistance = 0;
    uint32_t weatherFlags = 0;
};
struct CourseFog {
    bool enabled = false;
    float start = 0, end = 1;
    Vec3 colour{};
};
// Single-player camera environment, 0x451a80 / 0x4538d0. Camera orientation
// and headset FOV are deliberately outside this state.
struct CourseEnvironment {
    CourseEnvironmentBinding previous;
    uint32_t flags = 0x10;
    float farDistance = 5000, farTarget = -1, fogStart = 990, fogTarget = -1;
    std::array<int, 3> colour{}, targetColour{};
    Vec3 background{.32f, .48f, .65f}; // Port's initial clear colour until authored fog supplies one.
    void advance(const CourseEnvironmentBinding *ground, bool force = false) {
        if (!ground && !force) return;
        const auto binding = ground ? *ground : previous;
        if (!force && binding.source == previous.source) return;
        previous = binding;
        if (!binding.source) return;
        if (binding.flags & 2) flags |= 4;
        if (binding.flags & 4) flags &= ~4u;
        if (binding.fogFlags & 2) {
            flags |= 1;
            farTarget = float(binding.farDistance);
        }
        if (binding.fogFlags & 1) {
            flags = (flags & ~2u) | (binding.fogStart > 0 ? 2u : 0u);
            fogTarget = float(std::min<int>(binding.fogStart, 996));
            targetColour = binding.colour;
        }
    }
    void tick(double dt) {
        const auto approach = [dt](float &value, float &target, double speed) {
            const bool increasing = value <= target;
            const double next = double(value) + (increasing ? speed : -speed) * dt;
            value = float(next);
            if (increasing ? next > target : next < target) {
                value = target;
                target = -1;
            }
        };
        if ((flags & 1) && farTarget > 0) approach(farDistance, farTarget, 2000);
        if ((flags & 2) && fogTarget >= 0) approach(fogStart, fogTarget, 5);
        if (flags & 0x10)
            colour = targetColour;
        else
            for (unsigned i = 0; i < 3; ++i) {
                if (colour[i] > targetColour[i])
                    colour[i] = std::max(targetColour[i], int(double(colour[i]) - dt * 195));
                else if (colour[i] < targetColour[i])
                    colour[i] = std::min(targetColour[i], int(double(colour[i]) + dt * 195));
            }
        if (flags & 2) {
            flags &= ~0x10u;
            background = {colour[0] / 255.f, colour[1] / 255.f, colour[2] / 255.f};
        }
    }
    bool skyVisible() const { return !(flags & 4); }
    // Original 0x409380 uses the game's 5-unit near plane, even though VR's
    // near clipping plane is closer to keep hands/cockpit visible.
    CourseFog fog() const {
        if (!(flags & 2)) return {};
        const double normalized = double(int16_t(int(fogStart))) * double(.001f);
        const float start = normalized >= 1 ? farDistance : float(5. / (1. - normalized));
        if (start >= farDistance) return {};
        const float end = float(double(start) + double(farDistance - start) * .7);
        return {true, std::max(start, 5.f), end,
                {colour[0] / 255.f, colour[1] / 255.f, colour[2] / 255.f}};
    }
};
} // namespace rq
