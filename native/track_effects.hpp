// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "mirror_track.hpp"
#include "racer_data.hpp"
namespace rq {
inline constexpr unsigned trackEffectSlotCount = 6;
// Retail0x47ddc0; slot2 on planet0 is shared attached scenery.
inline constexpr unsigned obstacleEffectModels[8][trackEffectSlotCount] = {{252, 251, 308},
                                                                           {254, 251, 196, 197, 197},
                                                                           {155, 306},
                                                                           {0, 0},
                                                                           {296, 295, 0, 306, 0, 311},
                                                                           {312, 0},
                                                                           {307, 0},
                                                                           {309, 0}};
inline bool quakeTrackEffect(unsigned type) {
    return type == 213 || type == 306;
}
inline bool attachedTrackEffect(unsigned type) {
    return type == 208 || type == 308 || type == 310;
}
inline unsigned attachedEffectSlot(unsigned type) {
    return type == 208 ? 2 : 0;
}
inline unsigned obstacleEffectSlot(unsigned type) {
    return type == 108 ? 2 : type == 501 ? 5 : type == 213 ? 3 : (type == 202 || type == 306) ? 1 : 0;
}
inline Mat4 replacementPlacement(const TrackTrigger &trigger, Vec3 movement, bool mirrored) {
    Mat4 result;
    const float n = float(std::sqrt(double(movement.x) * movement.x + double(movement.y) * movement.y));
    if (n > .001f) {
        const float inverse = 1.f / n;
        const float x = movement.x * inverse, y = movement.y * inverse;
        result.m[0] = y;
        result.m[1] = -x;
        result.m[4] = x;
        result.m[5] = y;
    }
    result.m[12] = trigger.center.x + (mirrored ? -8.f : 8.f);
    result.m[13] = trigger.center.y;
    result.m[14] = trigger.center.z - 24.f;
    return result;
}
inline bool placedTrackEffect(unsigned type) {
    return type == 314 || type == 501;
}
// NodeGetTransform copies the local matrix without parent or pivot composition.
inline Mat4 trackEffectTargetTransform(const Track &track, uint32_t source) {
    for (const auto &node : track.transformNodes)
        if (node.source == source) {
            if (node.animationTarget < 0)
                return node.local;
            auto result = track.animationTargets.at(node.animationTarget).local;
            if (track.animationMirrored) {
                Mat4 reflection;
                reflection.m[0] = -1;
                result = reflection * result * reflection;
            }
            return result;
        }
    throw std::runtime_error("Placed track effect has no target transform");
}
// Retail0x482000 uses the first leaf's stored AABB endpoints, accumulating local
// transforms without pivots or parents above the requested target.
inline Vec3 trackFirstMeshCenter(const Track &track, uint32_t target) {
    Mat4 accumulated;
    Vec3 center;
    std::function<bool(uint32_t, unsigned)> visit = [&](uint32_t source, unsigned depth) {
        if (!source)
            return false;
        if (depth > 128)
            throw std::runtime_error("Invalid first-mesh hierarchy");
        const auto type = track.nodeFlags.at(source).type;
        if (!(type & 0x4000)) {
            if (type != 12388)
                return false;
            const auto &bounds = track.nodeFirstMeshBounds.at(source);
            center = (accumulated.point(bounds[0]) + accumulated.point(bounds[1])) * .5f;
            return true;
        }
        if (type == 53348 || type == 53349)
            accumulated = accumulated * trackEffectTargetTransform(track, source);
        const auto children = track.nodeChildren.find(source);
        if (children != track.nodeChildren.end())
            for (auto child : children->second)
                if (visit(child, depth + 1))
                    return true;
        return false;
    };
    if (!visit(target, 0))
        throw std::runtime_error("Hazard target has no first mesh");
    return center;
}
inline float trackEffectStretch(const Mat4 &m) {
    float columns = 0, rows = 0;
    for (unsigned c = 0; c < 3; ++c) {
        float column = 0, row = 0;
        for (unsigned r = 0; r < 3; ++r) {
            column += std::abs(m.m[c * 4 + r]);
            row += std::abs(m.m[r * 4 + c]);
        }
        columns = std::max(columns, column);
        rows = std::max(rows, row);
    }
    return std::sqrt(columns * rows);
}
inline std::array<Track, trackEffectSlotCount>
loadObstacleEffects(const std::string &directory, unsigned planet, const Track &course, bool mirror) {
    if (planet >= 8)
        throw std::runtime_error("Invalid obstacle effect planet");
    std::array<bool, trackEffectSlotCount> needed{};
    for (const auto &[id, trigger] : course.triggers)
        if (breakableTrackTrigger(trigger.type) || placedTrackEffect(trigger.type) ||
            quakeTrackEffect(trigger.type))
            needed[obstacleEffectSlot(trigger.type)] = true;
        else if (attachedTrackEffect(trigger.type))
            needed[attachedEffectSlot(trigger.type)] = true;
        else if (trigger.type == 108) {
            if (planet != 1)
                throw std::runtime_error("Replacement hazard outside planet1");
            needed[2] = needed[3] = needed[4] = true;
        }
    std::array<Track, trackEffectSlotCount> result;
    if (std::none_of(needed.begin(), needed.end(), [](bool value) { return value; }))
        return result;
    const auto models = Bytes::read(directory + "/out_modelblock.bin");
    const auto textures = Bytes::read(directory + "/out_textureblock.bin");
    for (unsigned slot = 0; slot < needed.size(); ++slot) {
        if (!needed[slot])
            continue;
        const auto model = obstacleEffectModels[planet][slot];
        if (!model)
            throw std::runtime_error("Obstacle has no authored planet effect");
        result[slot] = model == 197
                           ? parseReplacementScenery(models.asset(model, 2, 1), textures, slot == 3 ? 1 : 0)
                           : parseTrackEffect(models.asset(model, 2, 1), textures);
        if (mirror)
            mirrorTrack(result[slot]);
        if (!((slot == 0 && (planet == 2 || planet == 5)) || (slot == 2 && planet == 0) ||
              (planet == 1 && (slot == 3 || slot == 4))))
            stopTrackEffect(result[slot]);
    }
    return result;
}
struct TrackObstacleEffects {
    struct Slot {
        Mat4 placement;
        float alpha = 1;
        bool visible = false;
    };
    struct Active {
        unsigned type = 0;
        uint32_t source = 0;
        const void *owner = nullptr;
        float elapsed = 0;
    };
    std::array<Track, trackEffectSlotCount> assets;
    std::array<Slot, trackEffectSlotCount> slots;
    std::vector<Active> active;
    std::function<void(uint32_t)> rearm;
    std::function<void(uint32_t)> consumed;
    struct Replacement {
        uint32_t source;
        Mat4 placement, initial;
        bool broken = false, visible = true;
    };
    std::vector<Replacement> replacements;
    bool mirrored = false;
    std::array<bool, trackEffectSlotCount> fades{true, true, false, true, true, false};
    struct Attachment {
        uint32_t source, target;
        unsigned slot;
        bool follows;
        Mat4 placement, initial;
    };
    std::vector<Attachment> attachments;
    std::array<bool, trackEffectSlotCount> attachedSlots{};
    std::array<bool, trackEffectSlotCount> standalone{true, true, true, true, true, true};
    std::array<std::vector<ModelAnimationClock>, trackEffectSlotCount> initialTransforms, initialTextures;
    std::array<std::vector<Mat4>, trackEffectSlotCount> initialTargets;
    void prepareAttachments(const Track &course, unsigned planet) {
        attachments.clear();
        replacements.clear();
        mirrored = course.animationMirrored;
        fades = {true, true, false, true, true, false};
        attachedSlots = {};
        standalone.fill(true);
        standalone[2] = planet == 1;
        if (planet == 1) {
            standalone[3] = standalone[4] = false;
            fades[3] = fades[4] = false;
        }
        if (planet == 2 || planet == 5)
            standalone[0] = false; // Retail does not append this root to the scene separately.
        for (auto head : course.triggerInitializationHeads)
            for (auto p = head; p; p = course.triggers.at(p).next) {
                const auto &t = course.triggers.at(p);
                if (t.type == 108) {
                    const auto matrix = replacementPlacement(t, {}, mirrored);
                    replacements.push_back({t.source, matrix, matrix});
                    attachedSlots[3] = attachedSlots[4] = true;
                }
                if (!attachedTrackEffect(t.type))
                    continue;
                const unsigned slot = attachedEffectSlot(t.type);
                if (assets[slot].meshes.empty())
                    throw std::runtime_error("Missing attached scenery asset");
                const auto matrix = trackEffectTargetTransform(course, t.target);
                attachments.push_back({t.source, t.target, slot, t.type != 310, matrix, matrix});
                attachedSlots[slot] = true;
            }
        for (unsigned slot = 0; slot < assets.size(); ++slot) {
            initialTransforms[slot].clear();
            initialTextures[slot].clear();
            initialTargets[slot].clear();
            for (const auto &a : assets[slot].transformAnimations)
                initialTransforms[slot].push_back(a.clock);
            for (const auto &a : assets[slot].textureAnimations)
                initialTextures[slot].push_back(a.clock);
            for (const auto &target : assets[slot].animationTargets)
                initialTargets[slot].push_back(target.local);
        }
        reset();
    }
    void placeAttachments(const Track &course) {
        for (auto &instance : attachments)
            if (instance.follows)
                instance.placement = trackEffectTargetTransform(course, instance.target);
    }
    void reset() {
        active.clear();
        slots = {};
        for (unsigned slot = 0; slot < assets.size(); ++slot) {
            auto &asset = assets[slot];
            if (attachedSlots[slot]) {
                for (unsigned i = 0; i < asset.transformAnimations.size(); ++i)
                    asset.transformAnimations[i].clock = initialTransforms[slot].at(i);
                for (unsigned i = 0; i < asset.textureAnimations.size(); ++i)
                    asset.textureAnimations[i].clock = initialTextures[slot].at(i);
                for (unsigned i = 0; i < asset.animationTargets.size(); ++i)
                    asset.animationTargets[i].local = initialTargets[slot].at(i);
                updateTrackTransformAnimations(asset, 0);
                updateTrackTextureAnimations(asset, 0);
                slots[slot].visible = true;
            } else
                stopTrackEffect(asset);
        }
        for (auto &instance : attachments)
            instance.placement = instance.initial;
        for (auto &instance : replacements) {
            instance.placement = instance.initial;
            instance.broken = false;
            instance.visible = true;
        }
    }
    void start(const TrackTrigger &trigger, const TrackTriggerActor &actor) {
        if (!breakableTrackTrigger(trigger.type))
            return;
        const auto index = obstacleEffectSlot(trigger.type);
        if (assets[index].meshes.empty())
            return;
        auto &slot = slots[index];
        const bool fixed = trigger.type == 102 && (actor.flags & 0x80);
        if (fixed) {
            slot.placement = {};
            slot.placement.m[0] = slot.placement.m[5] = slot.placement.m[10] = 8;
        }
        // SetTranslation preserves the preceding basis, including scale8.
        slot.placement.m[12] = trigger.center.x;
        slot.placement.m[13] = trigger.center.y;
        slot.placement.m[14] = trigger.center.z;
        slot.visible = true;
        restartTrackEffect(assets[index]);
        // A reused slot may still hold its last displayed pose. Evaluate time0
        // before this frame's draw so restart cannot flash the previous debris.
        updateTrackTransformAnimations(assets[index], 0);
        updateTrackTextureAnimations(assets[index], 0);
        active.push_back({trigger.type, trigger.source, fixed ? nullptr : actor.owner, 0});
    }
    bool startPlaced(const TrackTrigger &trigger, const Mat4 &target) {
        if (!placedTrackEffect(trigger.type))
            return false;
        const auto index = obstacleEffectSlot(trigger.type);
        auto &asset = assets[index];
        if (asset.meshes.empty() || !trackEffectDone(asset))
            return false; // Busy: free the temporary object, leave its description armed.
        slots[index] = {target, 1, true};
        restartTrackEffect(asset);
        updateTrackTransformAnimations(asset, 0);
        updateTrackTextureAnimations(asset, 0);
        active.push_back({trigger.type, trigger.source, nullptr, 0});
        return true;
    }
    void quake(const TrackTrigger &trigger, Vec3 center, bool begin) {
        const auto index = obstacleEffectSlot(trigger.type);
        auto &asset = assets[index];
        if (begin) {
            auto &slot = slots[index];
            slot.placement.m[12] = center.x;
            slot.placement.m[13] = center.y;
            slot.placement.m[14] = center.z;
            slot.visible = true;
            slot.alpha = 1;
            restartTrackEffect(asset);
            updateTrackTransformAnimations(asset, 0);
            updateTrackTextureAnimations(asset, 0);
            active.push_back({trigger.type, trigger.source, nullptr, 0});
        } else {
            stopTrackEffect(asset);
            slots[index].visible = false;
            active.erase(std::remove_if(active.begin(), active.end(),
                                        [&](const auto &a) {
                                            return a.source == trigger.source && a.type == trigger.type;
                                        }),
                         active.end());
        }
    }
    void finishReplacement(uint32_t source) {
        for (auto &instance : replacements)
            if (instance.source == source) {
                instance.visible = true;
                break;
            }
        if (consumed)
            consumed(source);
    }
    void replace(const TrackTrigger &trigger, Vec3 movement) {
        // A second hazard finishes the first instance before reusing the shared animation.
        auto previous =
            std::find_if(active.begin(), active.end(), [](const auto &a) { return a.type == 108; });
        if (previous != active.end()) {
            finishReplacement(previous->source);
            active.erase(previous);
        }
        const auto matrix = replacementPlacement(trigger, movement, mirrored);
        for (auto &instance : replacements)
            if (instance.source == trigger.source) {
                instance.placement = matrix;
                instance.broken = true;
                instance.visible = false;
                break;
            }
        slots[2] = {matrix, 1, true};
        restartTrackEffect(assets[2]);
        updateTrackTransformAnimations(assets[2], 0);
        updateTrackTextureAnimations(assets[2], 0);
        active.push_back({108, trigger.source, nullptr, 0});
    }
    void animate(double dt) {
        for (unsigned i = 0; i < slots.size(); ++i)
            if (slots[i].visible) {
                updateTrackTransformAnimations(assets[i], dt);
                updateTrackTextureAnimations(assets[i], dt);
            }
    }
    void tick(double dt) {
        // Retail F0 checks the shared slot clock for every active object.
        for (auto it = active.begin(); it != active.end();) {
            it->elapsed += float(dt);
            const auto index = obstacleEffectSlot(it->type);
            if (!quakeTrackEffect(it->type) && trackEffectDone(assets[index])) {
                stopTrackEffect(assets[index]);
                slots[index].visible = false;
                if (it->type == 108)
                    finishReplacement(it->source);
                if (placedTrackEffect(it->type) && rearm)
                    rearm(it->source);
                it = active.erase(it);
            } else
                ++it;
        }
    }
    template <class FindActor> void place(const FindActor &findActor) {
        // Retail F2 updates in object order; the last object sharing a slot wins.
        for (const auto &event : active) {
            auto &slot = slots[obstacleEffectSlot(event.type)];
            const float alpha = event.elapsed <= 2 ? (2 - event.elapsed) * .5f : 0;
            if (event.type != 501 && event.type != 108)
                slot.alpha = float(uint8_t(alpha * 255)) / 255;
            TrackTriggerActor actor;
            if (event.owner && findActor(event.owner, actor)) {
                auto position = actor.position;
                if (event.type == 102)
                    position = position + actor.forward * 12;
                else
                    position.z += 20;
                slot.placement.m[12] = position.x;
                slot.placement.m[13] = position.y;
                slot.placement.m[14] = position.z;
            }
        }
    }
};
} // namespace rq
