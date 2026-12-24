// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
namespace rq {
struct CourseRegionBinding {
    uint32_t source = 0, clear = 0, set = 0;
};
// Camera behavior update 0x451a80, initialized by 0x4543f0 and sent to
// viewport any-match flags by 0x453e00. Masks are persistent, not per-mesh.
struct CourseRegionState {
    uint32_t mask = 0xffffff00u;
    CourseRegionBinding previous;
    void advance(const CourseRegionBinding *ground, bool force = false) {
        // Airborne retains the last surface. A forced refresh reuses it.
        if (!ground && !force)
            return;
        const auto binding = ground ? *ground : previous;
        if (!force && binding.source == previous.source)
            return;
        previous = binding;
        // A real surface without a behavior changes the cached source only.
        if (binding.source)
            mask = ((mask & ~binding.clear) | binding.set) & 0xffffff00u;
    }
};
} // namespace rq
