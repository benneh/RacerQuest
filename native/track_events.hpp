// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "racer_data.hpp"
#include "sound_events.hpp"
#include <unordered_set>
namespace rq {
inline void modifyTrackNodeAnimations(Track &track, uint32_t node, uint32_t clear, uint32_t set,
                                      float speed) {
    const auto found = track.nodeFlags.find(node);
    if (found == track.nodeFlags.end() || !(found->second.type & 0x4000))
        return;
    if (found->second.type == 53349)
        for (auto &channel : track.transformAnimations)
            if (!(channel.clock.flags & 0x80000000) &&
                track.animationTargets.at(channel.target).source == node) {
                channel.clock.flags = (channel.clock.flags & ~clear) | set;
                channel.clock.speed = channel.clock.speed > 0 ? -speed : speed;
            }
    const auto children = track.nodeChildren.find(node);
    if (children != track.nodeChildren.end())
        for (auto child : children->second)
            modifyTrackNodeAnimations(track, child, clear, set, speed);
}
// Retail 0x47ce60: doors101/307, removal103, collapsing scenery105/312, animation start304.
// Forced camera shake is omitted for VR comfort. Remaining event types need
// their own cooldown/damage/FX behavior.
struct TrackEvents {
    std::function<void(const TrackTrigger &, const TrackTriggerActor &)> breakEffect;
    std::function<void(OriginalSoundRequest)> sound;
    std::function<bool(const TrackTrigger &)> placedEffect;
    std::function<void(const TrackTrigger &, bool)> quakeEffect;
    std::function<void(const TrackTrigger &, Vec3)> replacementEffect;
    struct Quake {
        uint32_t source;
        float elapsed = 0;
        bool emitted = false;
    };
    std::vector<Quake> quakes;
    std::unordered_map<uint32_t, uint16_t> lapFlags;
    template <class Random> void randomizeLapGates(const Track &track, Random &random) {
        lapFlags.clear();
        for (auto head : track.triggerInitializationHeads)
            for (auto p = head; p; p = track.triggers.at(p).next)
                if (track.triggers.at(p).type == 306 && double(float(random.next())) * 0x1p-31 > .5)
                    lapFlags[p] |= 8;
    }
    void tickQuakes(Track &track, double dt) {
        for (auto it = quakes.begin(); it != quakes.end();) {
            it->elapsed += float(dt);
            const auto &trigger = track.triggers.at(it->source);
            if (!it->emitted && it->elapsed > 1.5f) {
                it->emitted = true;
                it->elapsed = 0;
                const auto node = track.nodeFlags.find(trigger.target);
                if (node != track.nodeFlags.end())
                    flags->remove(trigger.target, node->second);
                if (quakeEffect)
                    quakeEffect(trigger, true);
            } else if (it->emitted && it->elapsed > 2.2f) {
                if (quakeEffect)
                    quakeEffect(trigger, false);
                created.erase(it->source);
                it = quakes.erase(it);
                continue;
            }
            ++it;
        }
    }
    std::shared_ptr<SceneFlagOverrides> flags = std::make_shared<SceneFlagOverrides>();
    std::unordered_set<uint32_t> disabled;
    std::unordered_set<uint32_t> created;
    uint32_t specialHead = 0;
    unsigned planet = ~0u;
    struct Door {
        float elapsed = 0;
        bool active = false;
    };
    std::unordered_map<uint32_t, Door> doors;
    std::unordered_map<uint32_t, Door> fireTriggers;
    void tick(double dt) {
        // Retail F0 advances active object timers even after leaving the volume.
        for (auto &[source, door] : doors)
            if (door.active)
                door.elapsed += float(dt);
        for (auto &[source, fire] : fireTriggers)
            if (fire.active)
                fire.elapsed += float(dt);
    }
    std::vector<ModelAnimationClock> initialClocks;
    std::vector<Mat4> initialTargets, initialWorld;
    bool prepared = false;
    void prepare(Track &track, unsigned coursePlanet = ~0u) {
        planet = coursePlanet;
        initialClocks.clear();
        initialTargets.clear();
        for (const auto &channel : track.transformAnimations)
            initialClocks.push_back(channel.clock);
        for (const auto &target : track.animationTargets)
            initialTargets.push_back(target.local);
        initialWorld = track.animatedWorldTransforms;
        prepared = true;
        reset(track);
    }
    void reset() {
        *flags = {};
        disabled.clear();
        created.clear();
        doors.clear();
        fireTriggers.clear();
        specialHead = 0;
        quakes.clear();
        lapFlags.clear();
    }
    void reset(Track &track) {
        reset();
        if (!prepared)
            return;
        if (initialClocks.size() != track.transformAnimations.size() ||
            initialTargets.size() != track.animationTargets.size())
            throw std::runtime_error("Track event animation binding changed");
        for (unsigned i = 0; i < initialClocks.size(); ++i)
            track.transformAnimations[i].clock = initialClocks[i];
        for (unsigned i = 0; i < initialTargets.size(); ++i)
            track.animationTargets[i].local = initialTargets[i];
        track.animatedWorldTransforms = initialWorld;
        // Retail initializes each surface list in traversal order, including
        // shared descriptions. Repeated subtree visits can reverse speed again.
        for (auto head : track.triggerInitializationHeads)
            for (auto at = head; at;) {
                const auto &trigger = track.triggers.at(at);
                at = trigger.next;
                // Original initialization overwrites one global head in traversal
                // order. Range evaluation later follows its entire linked suffix.
                if (trigger.type == 104 || (trigger.type == 202 && planet == 1))
                    specialHead = trigger.source;
                if (trigger.type == 208 || trigger.type == 308) {
                    const bool first = created.insert(trigger.source).second;
                    for (auto &channel : track.transformAnimations)
                        if (!(channel.clock.flags & 0x80000000) &&
                            track.animationTargets.at(channel.target).source == trigger.target) {
                            if (first) {
                                channel.clock.time = 0;
                                channel.clock.key = originalAnimationKey(channel.times, 0);
                                channel.clock.flags |= 0x1000000;
                            }
                            channel.clock.speed = 1;
                        }
                }
                if (trigger.type == 310)
                    disabled.insert(trigger.source);
                if (trigger.type == 211 || trigger.type == 314 || trigger.type == 501) {
                    const auto target = track.nodeFlags.find(trigger.target);
                    if (target != track.nodeFlags.end()) {
                        auto [entry, inserted] =
                            flags->visual.try_emplace(trigger.target, target->second.visual);
                        entry->second &= ~3u;
                    }
                    if (trigger.type == 211)
                        disabled.insert(trigger.source);
                }
                if (trigger.type == 105 || trigger.type == 312)
                    modifyTrackNodeAnimations(track, trigger.target, 0x10000010, 0,
                                              trigger.type == 105 ? .6f : 1.f);
                else if (trigger.type == 307)
                    modifyTrackNodeAnimations(track, trigger.target, 0x10, 0, 1);
                else if (trigger.type == 201 || trigger.type == 202 || trigger.type == 212) {
                    const auto target = track.nodeFlags.find(trigger.target);
                    if (target != track.nodeFlags.end()) {
                        auto [entry, inserted] =
                            flags->collision.try_emplace(trigger.target, target->second.collision);
                        entry->second &= trigger.type == 201 ? ~2u : ~4u;
                    }
                }
            }
    }
    void process(Track &track, uint32_t mesh, Vec3 current, Vec3 previous, float speed, bool local,
                 unsigned lap, const TrackImpactCallback &impact = {}, const TrackTriggerActor &actor = {}) {
        uint32_t head = specialHead;
        if (mesh != globalTrackTriggerToken) {
            const auto found = track.meshTriggerHeads.find(mesh);
            if (found == track.meshTriggerHeads.end())
                return;
            head = found->second;
        }
        for (auto at = head; at;) {
            auto trigger = track.triggers.at(at);
            at = trigger.next;
            const bool collapse = trigger.type == 105 || trigger.type == 312;
            const bool door = trigger.type == 101 || trigger.type == 307;
            const bool breakable = breakableTrackTrigger(trigger.type);
            const bool placed = trigger.type == 314 || trigger.type == 501;
            const bool quake = trigger.type == 213 || trigger.type == 306;
            const bool inert = trigger.type == 107 || trigger.type == 301 || trigger.type == 503;
            if (quake) {
                trigger.flags |= 36;
                const auto extra = lapFlags.find(trigger.source);
                if (extra != lapFlags.end())
                    trigger.flags |= extra->second;
            }
            if (collapse)
                trigger.flags |= 32;
            if (trigger.type == 203)
                trigger.flags |= 32;
            if (trigger.type == 314)
                trigger.flags |= 32;
            if (trigger.type == 100 || trigger.type == 202 || trigger.type == 212)
                trigger.flags |= 2;
            if ((trigger.type != 103 && trigger.type != 104 && trigger.type != 106 && trigger.type != 203 &&
                 trigger.type != 304 && trigger.type != 108 && !collapse && !door && !breakable && !placed &&
                 !quake && !inert) ||
                disabled.count(trigger.source) || !triggerEligible(trigger, speed, local, lap))
                continue;
            // FindOrCreate precedes the range check: merely reaching a bound
            // surface initializes direct channels once, even outside the volume.
            if (created.insert(trigger.source).second)
                for (auto &channel : track.transformAnimations)
                    if (!(channel.clock.flags & 0x80000000) &&
                        track.animationTargets.at(channel.target).source == trigger.target) {
                        channel.clock.time = 0;
                        channel.clock.key = originalAnimationKey(channel.times, 0);
                        channel.clock.flags |= 0x1000000;
                        channel.clock.speed = 0;
                    }
            if (!triggerInRange(trigger, current, previous))
                continue;
            if (inert)
                continue; // Retail handler does nothing, but FindOrCreate still resets direct channels.
            if (trigger.type == 108) {
                const auto target = track.nodeFlags.find(trigger.target);
                if (target != track.nodeFlags.end()) {
                    auto [entry, inserted] = flags->visual.try_emplace(trigger.target, target->second.visual);
                    entry->second &= ~3u;
                }
                if (replacementEffect)
                    replacementEffect(trigger, current - previous);
                disabled.insert(trigger.source); // Original active object blocks FindOrCreate until consumed.
                continue;
            }
            if (quake) {
                disabled.insert(trigger.source);
                quakes.push_back({trigger.source});
                continue;
            }
            if (placed) {
                if (placedEffect && placedEffect(trigger))
                    disabled.insert(trigger.source);
                else
                    created.erase(trigger.source);
                continue;
            }
            if (trigger.type == 203) {
                auto &state = fireTriggers[trigger.source];
                if (!state.active)
                    state.elapsed = 100;
                state.active = true;
                if (state.elapsed > 3.f) {
                    state.elapsed = 0;
                    if (sound)
                        sound({48, 7, .25f, 1});
                    if (impact)
                        impact(106);
                }
                continue;
            }
            if (trigger.type == 104 || trigger.type == 106) {
                if (impact)
                    impact(trigger.type);
                continue; // Death-binder/fire volumes remain armed.
            }
            if (door) {
                auto &state = doors[trigger.source];
                state.active = true;
                if (trigger.type == 101) {
                    for (auto &channel : track.transformAnimations)
                        if (!(channel.clock.flags & 0x80000000) && (channel.clock.flags & 15) == 8 &&
                            track.animationTargets.at(channel.target).source == trigger.target) {
                            channel.clock.flags &= ~0x10u;
                            if (state.elapsed > 3.f) {
                                state.elapsed = 0;
                                channel.clock.speed = channel.clock.speed > 0 ? -20.f : 20.f;
                            }
                            break; // FindLoadedAnimation returns the first rotation channel.
                        }
                } else if (trigger.target && state.elapsed > 3.f) {
                    state.elapsed = 0;
                    modifyTrackNodeAnimations(track, trigger.target, 0x10, 0, 1);
                }
                continue;
            } else if (collapse)
                modifyTrackNodeAnimations(track, trigger.target, 0, 0x10000000, .6f);
            else if (trigger.type == 304) {
                for (auto &channel : track.transformAnimations)
                    if (!(channel.clock.flags & 0x80000000) &&
                        track.animationTargets.at(channel.target).source == trigger.target)
                        channel.clock.speed = 1;
            } else if (trigger.type == 103 || breakable) {
                if (breakable && impact)
                    impact(trigger.type);
                const auto target = track.nodeFlags.find(trigger.target);
                if (target != track.nodeFlags.end())
                    flags->remove(target->first, target->second);
                if (breakable && breakEffect)
                    breakEffect(trigger, actor);
            }
            disabled.insert(trigger.source);
        }
    }
};
// The authored flags still apply when no event has changed a node. Every
// ancestor must pass; an override replaces that node's flags, not the path.
inline bool visibleAfterTrackEvents(const std::shared_ptr<const CollisionPath> &path,
                                    const SceneFlagOverrides &flags) {
    return !path || path->accepts(6u, ~0u, &flags.visual);
}
// LoadTrackModels (0x465510) configures these viewport masks. Course variants
// share scenery; drawing branches for other variants exposes unused geometry.
// This predicate is shared by both eyes and does not change collision paths.
inline bool visibleCourseMesh(const std::shared_ptr<const CollisionPath> &path,
                              const SceneFlagOverrides &flags, unsigned variant,
                              uint32_t regions = 0xffffff00u) {
    const uint32_t all = originalCourseCollisionMask(variant) | 4u;
    return !path || path->accepts(all, regions, &flags.visual);
}
} // namespace rq
