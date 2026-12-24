// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <unordered_map>
namespace rq {
using NodeFlagOverrides = std::unordered_map<uint32_t, uint32_t>;
struct SceneNodeFlags {
    uint32_t visual = 0, collision = 0;
    uint32_t type = 0;
};
// Per-race changes are separate from authored data. Copies/mirrors of a Track
// retain immutable paths without sharing mutable race state.
struct SceneFlagOverrides {
    NodeFlagOverrides visual, collision;
    void remove(uint32_t source, SceneNodeFlags authored) {
        auto [v, unusedV] = visual.try_emplace(source, authored.visual);
        auto [c, unusedC] = collision.try_emplace(source, authored.collision);
        v->second &= ~3u;
        c->second &= ~2u;
    }
};
// Original recursive collision traversal checks every child on the path, but
// not the supplied root. Shared paths preserve that rule after flattening.
struct CollisionPath {
    uint32_t flags = 0;
    std::shared_ptr<const CollisionPath> parent;
    uint32_t source = 0;
    bool accepts(uint32_t all, uint32_t any, const NodeFlagOverrides *overrides = nullptr) const {
        if (overrides && overrides->empty())
            overrides = nullptr;
        for (auto p = this; p; p = p->parent.get()) {
            auto flags = p->flags;
            if (overrides) {
                const auto found = overrides->find(p->source);
                if (found != overrides->end())
                    flags = found->second;
            }
            if ((flags & all) != all || !(flags & any))
                return false;
        }
        return true;
    }
};
inline uint32_t originalCourseCollisionMask(unsigned variant) {
    if (variant > 3)
        throw std::invalid_argument("Invalid original course variant");
    return 2u | (variant == 1 ? 0x20u : variant == 2 ? 0x40u : 0x10u);
}
} // namespace rq
