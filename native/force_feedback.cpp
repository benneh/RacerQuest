// SPDX-License-Identifier: AGPL-3.0-or-later
#include "force_feedback.hpp"
#include <algorithm>
#include <cmath>

namespace rq {
namespace {
// The parts of each effect in the original's data/bundle.fcr. Strengths and
// stiffness run to 10000 and times are in microseconds, as DirectInput has them.
enum class Kind { Constant, Sine, Square, Spring, Damper, Friction };
constexpr int forever = -1;
struct Part {
    Kind kind;
    int strength;
    int period = 0;
    int duration = forever;
    int attackTime = 0, attackLevel = 0, fadeTime = 0, fadeLevel = 0;
    int deadBand = 0, saturation = 10000;
};
struct PartList {
    std::array<Part, 3> parts;
    int count = 0;
};
PartList partsOf(int effect) {
    using K = Kind;
    const Part crashing{K::Square, 6899, 134121, 1300000};
    const Part mass{K::Damper, 10000}; // Inertia: only a moving stick feels it.
    const Part air{K::Friction, -7500, 0, forever, 0, 0, 0, 0, 5000, 2500};
    switch (effect) {
    case 0: return {{{{K::Spring, 7000, 0, forever, 0, 0, 0, 0, 1090}}}, 1};
    case 1: return {{{{K::Constant, 5000, 0, forever, 210317, 3500}}}, 1};
    case 2: return {{{mass, {K::Spring, -5000, 0, forever, 0, 0, 0, 0, 2000, 2500}}}, 2};
    case 6: return {{{{K::Constant, 10000, 0, 1500000, 184523, 0, 660714, 5849},
                      {K::Square, 1937, 50000, 1000000, 293023, 10000, 244186, 10000}}}, 2};
    case 7: return {{{{K::Square, 6279, 39719, 200000, 0, 0, 101395, 852},
                      {K::Constant, 10000, 0, forever, 119047, 1}}}, 2};
    case 8: return {{{{K::Constant, 10000, 0, 1200000, 166666, 0, 276428, 0},
                      {K::Square, 2093, 39719, 500000, 125581, 10000, 74418, 10000}}}, 2};
    case 9: return {{{{K::Damper, 3200, 0, forever, 0, 0, 0, 0, 0, 8000}}}, 1};
    case 10: return {{{{K::Sine, 10000, 276694, 400000, 0, 0, 331162, 100}}}, 1};
    case 11: return {{{{K::Damper, 5000, 0, forever, 0, 0, 0, 0, 0, 8000}, mass,
                       {K::Sine, 5000, 1000000}}}, 3};
    case 12: return {{{air, {K::Damper, 8500, 0, forever, 0, 0, 0, 0, 2000, 9500}}}, 2};
    case 13: return {{{air}}, 1};
    case 17: return {{{{K::Spring, 5000, 0, forever, 0, 0, 0, 0, 1000}}}, 1};
    case 19: return {{{{K::Square, 2403, 23469, 140000, 0, 0, 68372, 10000},
                       {K::Square, 6434, 250610, 250000}}}, 2};
    case 20: return {{{{K::Sine, 10000, 295460, 150000}}}, 1};
    case 21: return {{{{K::Square, 10000, 80000, 150000}}}, 1};
    case 22: return {{{crashing}}, 1};
    case 23: return {{{{K::Sine, 2000, 8000}}}, 1};
    case 26: return {{{{K::Square, 3000, 100000}}}, 1};
    case 27: return {{{crashing, {K::Square, 8139, 219785, 1000000},
                       {K::Square, 10000, 30000, 1300000, 1300000, 2000}}}, 3};
    }
    return {};
}
int durationOf(int effect) {
    const auto list = partsOf(effect);
    int longest = 0;
    for (int i = 0; i < list.count; ++i) {
        if (list.parts[i].duration == forever)
            return forever;
        longest = std::max(longest, list.parts[i].duration);
    }
    return longest;
}
int startParameter(int effect) { return effect == 0 ? 7000 : effect == 17 ? 5000 : effect == 23 ? 8000 : 0; }
int slotOf(int effect) {
    constexpr int last[] = {2, 8, 11, 16, 22, 27};
    int slot = 0;
    while (effect > last[slot])
        ++slot;
    return slot;
}
float levelScale(int level) { return level == 0 ? -1.f : level == 1 ? .6f : level == 2 ? .8f : 1.f; }
float scaleOf(const ForceFeedbackSettings &s, int effect) {
    switch (effect) {
    case 0: return s.gForces ? 1.f : -1.f;
    case 23: return s.engineRumble ? 1.f : -1.f;
    case 17: return levelScale(s.autoCenter);
    case 19: case 20: return levelScale(s.collisions);
    case 1: case 21: case 22: case 26: case 27: return levelScale(s.damage);
    case 9: return levelScale(s.terrain);
    case 2: case 6: case 7: case 8: case 10: case 11: return levelScale(s.podActions);
    }
    return 1;
}
} // namespace

bool ForceFeedback::play(ForceEffect effect, int magnitude, int direction) {
    if (!settings.enabled)
        return true;
    int id = int(effect);
    if (scaleOf(settings, id) < 0) {
        if (id != 0 || scaleOf(settings, 17) < 0)
            return true;
        id = 17; // Without G-forces the stick still centres itself.
    }
    auto &slot = slots[slotOf(id)];
    if (slot.effect != id) {
        if (slot.playing && id < slot.effect)
            return false;
        slot = {id, false, 100, -1, startParameter(id), 0};
    }
    const float gain = levelScale(settings.strength) * scaleOf(settings, id);
    if (magnitude > -1) {
        const int percent = int(float(magnitude) * gain);
        if (percent <= 100) // DirectInput refuses more and keeps the last one.
            slot.gain = percent;
    }
    else if (gain < 1)
        slot.gain = int(gain * 100);
    if (direction > -1)
        slot.direction = direction;
    if (!slot.playing) {
        slot.playing = true;
        slot.started = now;
    }
    return true;
}
bool ForceFeedback::stop(ForceEffect effect) {
    auto &slot = slots[slotOf(int(effect))];
    if (slot.effect != int(effect))
        return false;
    slot.playing = false;
    return true;
}
void ForceFeedback::stopAll(bool autoCenter) {
    for (auto &slot : slots)
        slot.playing = false;
    if (autoCenter)
        play(ForceEffect::AutoCenter);
}
void ForceFeedback::begin() { fresh = true; }
void ForceFeedback::advance(double dt) {
    now += int64_t(std::llround(dt * 1e6));
    for (auto &slot : slots) {
        const int duration = slot.playing ? durationOf(slot.effect) : forever;
        if (duration != forever && now - slot.started >= duration)
            slot.playing = false;
    }
}
void ForceFeedback::adjust(ForceEffect effect, int parameter) {
    auto &slot = slots[slotOf(int(effect))];
    if (!settings.enabled || slot.effect != int(effect) || scaleOf(settings, slot.effect) < 0)
        return;
    slot.parameter = parameter;
    if (!slot.playing) {
        slot.playing = true;
        slot.started = now;
    }
}
void ForceFeedback::step(const ForceFeedbackPod &pod, const ForceFeedbackEvents &events, double dt) {
    advance(dt);
    if (!settings.enabled) {
        stopAll();
        return;
    }
    if (events.destroyed) {
        stopAll();
        play(ForceEffect::Exploding);
    }
    // Player control 0x46bec0. Braking leaves the last pull in place.
    if ((pod.flags0 & 0x10) && !(pod.flags0 & 0x200) && !(pod.flags1 & 0x2000000)) {
        if (pod.enginePull == 0)
            stop(ForceEffect::EnginePull);
        else {
            play(ForceEffect::EnginePull, int(60 + 30 * pod.enginePull), pod.enginePull >= 0 ? 270 : 90);
            pullPreempted = true;
        }
    }
    if (events.blowOut)
        play(ForceEffect::EngineBlowOut, -1, 90); // The original gives both engines this side.
    if (pod.repairing)
        play(ForceEffect::Repair);
    else
        stop(ForceEffect::Repair);
    for (unsigned i = 0; i < events.hitCount; ++i)
        switch (events.hits[i]) {
        case 0x426f746d: case 0x54323031: play(ForceEffect::HardLanding); break;
        case 0x4b506f77: play(ForceEffect::Collision, -1, 0); break;
        case 0x52744674: play(ForceEffect::Collision, -1, 45); break;
        case 0x4c744674: play(ForceEffect::Collision, -1, 315); break;
        case 0x52745364: play(ForceEffect::Collision, -1, 90); break;
        case 0x4c745364: play(ForceEffect::Collision, -1, 270); break;
        case 0x56684c74: play(ForceEffect::Collision); break;
        }
    if (events.exploded)
        stopAll();
    update(pod);
}
void ForceFeedback::update(const ForceFeedbackPod &pod) {
    if (!settings.enabled || (pod.flags0 & 0x5000))
        return;
    // Traction, 0x40b1c0.
    if (pod.flags1 & 0x4000) {
        play(ForceEffect::Crashing);
        play(ForceEffect::SwampMuck);
    } else {
        rough = pod.surfaceSpeedFactor < 1;
        if (!rough)
            adjust(ForceEffect::EngineRumble, 8000);
        else {
            const int period = int(200000 - 150000 * double(pod.surfaceSpeedFactor));
            if (std::abs(period - lastPeriod) >= 20000) {
                adjust(ForceEffect::EngineRumble, period);
                lastPeriod = period;
            }
        }
        if (pod.flags1 & 1)
            play(ForceEffect::SwampMuck);
        else
            stop(ForceEffect::SwampMuck);
        if (pod.flags1 & 0x200)
            play(ForceEffect::AirSlide);
        else {
            stop(ForceEffect::AirSlide);
            if (pod.speed > 50 && (pod.surfaceReaction & 0x20))
                play(ForceEffect::IceSlide);
        }
        float worst = -1;
        uint32_t status = 0;
        int left = 0, right = 0;
        for (int part = 0; part < 6; ++part)
            if (pod.damage[part] > worst) {
                worst = pod.damage[part];
                status |= pod.status[part];
                ++(part < 3 ? left : right);
            }
        if (status & 8)
            play(ForceEffect::EngineFire, -1, left < right ? 270 : 90);
        else
            stop(ForceEffect::EngineFire);
    }
    // Speed, 0x40b3d0.
    const float ratio = pod.speed / pod.maximumSpeed;
    const auto &centre = slots[slotOf(int(ForceEffect::AutoCenter))];
    // The original also asks for centring here but never starts it after a knock.
    const bool centring = !settings.gForces && !centre.playing;
    if ((fresh || !gForcePlaying || pullPreempted || centring) && play(ForceEffect::GForce)) {
        gForcePlaying = true;
        pullPreempted = false;
    }
    fresh = false;
    bool changed = std::abs(lastRatio - ratio) > .1f;
    if (changed)
        atLimit = false;
    else if (!atLimit && (ratio >= pod.maximumSpeed || ratio == 0))
        changed = atLimit = true;
    if (changed) {
        int spring = 0x251c;
        if (!(pod.flags0 & 0x800000)) {
            const double scaled = double(ratio) * 6500;
            spring = int(scaled < 0 ? std::floor(scaled) : std::ceil(scaled)) + 500;
            if (spring < 500)
                spring = 500;
            else if (std::abs(spring - lastSpring) < 500)
                spring = lastSpring;
        }
        adjust(ForceEffect::GForce, spring);
        lastSpring = spring;
        lastRatio = ratio;
        if (!rough) {
            const int rumble = int((double(ratio) + 1) * 50);
            if (std::abs(rumble - lastRumble) >= 10)
                lastRumble = rumble;
            play(ForceEffect::EngineRumble, lastRumble);
        }
    }
    // Boost, slide and roll, 0x40b5e0.
    const bool boost = (pod.flags0 & 0x800000) != 0;
    if (pod.flags1 & 0x2000)
        play(ForceEffect::TurboStart);
    else if (boost != boosting) {
        play(boost ? ForceEffect::StartBoost : ForceEffect::EndBoost);
        boosting = boost;
    }
    if (!(pod.flags1 & 8) || !pod.slide) {
        if (stop(ForceEffect::SlideSlip))
            gForcePlaying = false;
    } else if (!(pod.flags1 & 0x200))
        play(ForceEffect::SlideSlip);
    if (pod.manualTilt != 0 && (lastTilt == 0 || (int(lastTilt) ^ int(pod.manualTilt)) < 0))
        play(ForceEffect::RollLeft, -1, pod.manualTilt < 0 ? 90 : 270);
    lastTilt = pod.manualTilt;
}

// A joystick pushes the hand; a VR controller can only shake in it. So every force is
// felt as vibration of the same strength and shape:
// - fast rumbles set the vibration's own frequency, slower ones come as separate pulses,
// - pushes rise and fade as the push did,
// - resistance (G-forces, centring, mud) grows as the pod is steered against it, at a
//   share of full strength because it lasts for whole corners.
std::array<ForceFeel, 2> ForceFeedback::feel(float steering, float steeringRate) const {
    constexpr float resistanceShare = .35f;
    const float turn = std::min(std::abs(steering), 1.f);
    const float movement = std::min(std::abs(steeringRate) / 4, 1.f);
    std::array<float, 2> total{}, loudest{};
    std::array<float, 2> frequency{};
    float resistance = 0;
    if (!settings.enabled)
        return {};
    for (const auto &slot : slots) {
        if (!slot.playing)
            continue;
        const auto list = partsOf(slot.effect);
        const float gain = float(slot.gain) / 100;
        const int64_t age = now - slot.started;
        // Knocks are felt on the side that was hit. The others pull the stick over, so
        // they are felt on the side they pull towards, which is where the trouble is.
        float side = slot.direction < 0 || slot.effect == int(ForceEffect::EngineBlowOut)
                         ? 0 : std::sin(float(slot.direction) * 3.14159265f / 180);
        if (slot.effect != int(ForceEffect::Collision))
            side = -side;
        const std::array<float, 2> share{side > 0 ? 1 - .75f * side : 1, side < 0 ? 1 + .75f * side : 1};
        for (int i = 0; i < list.count; ++i) {
            const Part &part = list.parts[i];
            if (part.duration != forever && age >= part.duration)
                continue;
            const int set = slot.parameter && i == 0 ? slot.parameter : 0;
            const float limit = float(part.saturation) / 10000;
            if (part.kind == Kind::Spring || part.kind == Kind::Damper || part.kind == Kind::Friction) {
                const float stiffness = float(part.kind == Kind::Spring && set ? set : part.strength) / 10000;
                const float dead = float(part.deadBand) / 10000;
                if (part.kind == Kind::Friction) // A light stick takes resistance away.
                    resistance -= std::min(-stiffness, limit) * gain;
                else if (part.kind == Kind::Spring)
                    resistance += std::min(std::abs(stiffness) * std::max(turn - dead, 0.f), limit) * gain;
                else {
                    // Mud keeps a little of its drag while the stick is still.
                    const float still = slot.effect == int(ForceEffect::SwampMuck) ? .4f : 0;
                    resistance += std::min(stiffness * (still + (1 - still) * movement), limit) * gain;
                }
                continue;
            }
            float strength = float(part.strength);
            if (part.attackTime && age < part.attackTime)
                strength = part.attackLevel + (strength - part.attackLevel) * float(age) / float(part.attackTime);
            else if (part.fadeTime && part.duration != forever && age > part.duration - part.fadeTime)
                strength = part.fadeLevel + (strength - part.fadeLevel) * float(part.duration - age) / float(part.fadeTime);
            const int period = set ? set : part.period;
            float shape = 1, pitch = 0;
            if (part.kind != Kind::Constant) {
                if (period <= 33334)
                    pitch = 1e6f / float(period);
                else {
                    const float phase = float(age % period) / float(period);
                    const float half = std::fmod(phase * 2, 1.f);
                    // Each push of a slow square wave is a jolt that settles.
                    shape = part.kind == Kind::Sine ? std::sin(half * 3.14159265f) : half < .5f ? 1 : .35f;
                }
            }
            for (int hand = 0; hand < 2; ++hand) {
                const float amplitude = strength / 10000 * gain * shape * share[hand];
                total[hand] += amplitude;
                if (amplitude > loudest[hand]) {
                    loudest[hand] = amplitude;
                    frequency[hand] = pitch;
                }
            }
        }
    }
    resistance = std::max(resistance, 0.f) * resistanceShare;
    std::array<ForceFeel, 2> result;
    for (int hand = 0; hand < 2; ++hand) {
        if (resistance > loudest[hand])
            frequency[hand] = 0;
        result[hand] = {std::clamp(total[hand] + resistance, 0.f, 1.f), frequency[hand]};
    }
    return result;
}
} // namespace rq
