// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../native/force_feedback.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace rq;
static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
static std::array<ForceFeel, 2> after(ForceFeedback f, double seconds, float steering = 0, float rate = 0) {
    f.advance(seconds);
    return f.feel(steering, rate);
}
static void rules() {
    ForceFeedback f;
    check(!f.settings.engineRumble, "Engine rumble starts off");
    f.play(ForceEffect::EngineRumble, 100);
    check(after(f, .01)[0].amplitude == 0, "Engine rumble played while off");
    f.settings.engineRumble = true;
    check(after(f, .01)[0].amplitude == 0, "Nothing plays by itself");
    // Knocks favour the side that was hit and end by themselves.
    f.play(ForceEffect::Collision, -1, 90);
    auto feel = after(f, .07);
    check(feel[1].amplitude > .7f && feel[0].amplitude < .25f, "A knock on the right belongs to the right hand");
    check(after(f, .16)[1].amplitude == 0, "A knock did not end");
    f.stopAll();
    f.play(ForceEffect::Collision, -1, 270);
    feel = after(f, .07);
    check(feel[0].amplitude > .7f && feel[1].amplitude < .25f, "A knock on the left belongs to the left hand");
    f.stopAll();
    f.play(ForceEffect::Collision, -1, 0);
    feel = after(f, .07);
    check(feel[0].amplitude == feel[1].amplitude && feel[0].amplitude > .7f, "A frontal knock belongs to both hands");
    f.stopAll();
    // The pod's left engine burns: the original pulls the stick left with 90.
    f.play(ForceEffect::EngineFire, -1, 90);
    feel = after(f, .01);
    check(feel[0].amplitude > 3 * feel[1].amplitude, "A left engine fire belongs to the left hand");
    f.stopAll();
    // Every option changes its own effects, in the original's steps.
    auto peak = [](const ForceFeedbackSettings &settings, ForceEffect effect, double at) {
        ForceFeedback g;
        g.settings = settings;
        g.play(effect);
        return after(g, at)[0].amplitude;
    };
    for (int level = 0; level <= 3; ++level) {
        const float scale = level == 0 ? 0.f : level == 1 ? .6f : level == 2 ? .8f : 1.f;
        ForceFeedbackSettings s;
        s.collisions = s.damage = s.podActions = level;
        check(std::abs(peak(s, ForceEffect::Collision, .0738) - scale) < .011f, "Collision level");
        check(std::abs(peak(s, ForceEffect::EngineBlowOut, .01) - scale) < .011f, "Damage level");
        check(std::abs(peak(s, ForceEffect::EndBoost, .6) - scale) < .011f, "Pod action level");
        s = {};
        s.terrain = level;
        check((peak(s, ForceEffect::SwampMuck, .01) > 0) == (level > 0), "Terrain level");
    }
    ForceFeedbackSettings quiet;
    quiet.strength = 1;
    quiet.collisions = 3;
    check(std::abs(peak(quiet, ForceEffect::Collision, .0738) - .6f) < .011f, "Overall strength");
    quiet.engineRumble = true;
    check(peak(quiet, ForceEffect::EngineRumble, .01) > 0, "Engine rumble option on");
    quiet.engineRumble = false;
    check(peak(quiet, ForceEffect::EngineRumble, .01) == 0, "Engine rumble option");
    // The engine hums at the original's 125 Hz.
    f.play(ForceEffect::EngineRumble, 100);
    feel = after(f, .01);
    check(std::abs(feel[0].frequency - 125) < .1f && std::abs(feel[0].amplitude - .2f) < .001f, "Engine hum");
    f.stopAll();
    // G-forces grow with steering and speed; centring stands in when they are off.
    ForceFeedbackPod pod;
    pod.maximumSpeed = 500;
    for (pod.speed = 0; pod.speed < 480; pod.speed += 10)
        f.step(pod, {}, 1 / 120.);
    const float straight = f.feel(0, 0)[0].amplitude, corner = f.feel(1, 0)[0].amplitude;
    check(corner > straight + .1f && corner < .6f, "G-forces in a corner");
    auto slow = f;
    pod.speed = 50;
    for (int i = 0; i < 5; ++i)
        slow.step(pod, {}, 1 / 120.);
    check(slow.feel(1, 0)[0].amplitude < corner - .1f, "G-forces at low speed");
    ForceFeedback centred;
    centred.settings.gForces = centred.settings.engineRumble = false;
    centred.step(pod, {}, 1 / 120.);
    check(centred.feel(1, 0)[0].amplitude > .1f && centred.feel(0, 0)[0].amplitude == 0, "Auto-centre stands in");
    centred.settings.autoCenter = 0;
    centred.stopAll();
    centred.step(pod, {}, 1 / 120.);
    check(centred.feel(1, 0)[0].amplitude == 0, "Auto-centre off");
    f.settings.enabled = false;
    check(f.feel(1, 1)[0].amplitude == 0, "Force feedback off");
    f.step(pod, {}, 1 / 120.);
    for (const auto &slot : f.state())
        check(!slot.playing, "Turning force feedback off stops everything");
    f.settings.enabled = true;
    // Blowing up: everything stops, the crash shakes, then the explosion, never above full strength.
    ForceFeedbackEvents events;
    events.hits[0] = 0x4c745364;
    events.hitCount = 1;
    events.exploded = true;
    pod.flags1 = 0x4000;
    f.step(pod, events, 1 / 120.);
    check(f.state()[4].effect == int(ForceEffect::Crashing) && f.state()[4].playing, "Crash");
    events = {};
    events.destroyed = true;
    pod.flags0 = 0x4000;
    pod.flags1 = 0;
    f.step(pod, events, 1 / 120.);
    check(f.state()[5].effect == int(ForceEffect::Exploding) && !f.state()[4].playing, "Explosion");
    for (int i = 0; i < 170; ++i) {
        f.step(pod, {}, 1 / 120.);
        for (const auto &hand : f.feel(1, 9))
            check(std::isfinite(hand.amplitude) && hand.amplitude >= 0 && hand.amplitude <= 1, "Amplitude range");
    }
    check(f.feel(0, 0)[0].amplitude == 0, "The explosion did not end");
}
int main(int argc, char **argv) {
    try {
        rules();
        std::cout << "PASS force feedback options, hands and shapes\n";
        if (argc < 2)
            return 0;
        std::ifstream in(argv[1]);
        std::string kind;
        ForceFeedback f;
        float top = 1;
        int races = 0, steps = 0, failures = 0;
        while (in >> kind) {
            if (kind == "race") {
                f = {};
                auto &s = f.settings;
                in >> s.strength >> s.autoCenter >> s.collisions >> s.damage >> s.terrain >> s.podActions >>
                    s.gForces >> s.engineRumble >> top;
                f.begin();
                ++races;
                continue;
            }
            int dt, action, a, b, c;
            ForceFeedbackPod pod;
            pod.maximumSpeed = top;
            in >> dt >> pod.flags0 >> pod.flags1 >> pod.surfaceReaction >> pod.speed >> pod.surfaceSpeedFactor >>
                pod.manualTilt >> pod.slide;
            for (auto &v : pod.damage)
                in >> v;
            for (auto &v : pod.status)
                in >> v;
            in >> action >> a >> b >> c;
            f.advance(dt * 1e-6);
            if (action == 1)
                f.play(ForceEffect(a), b, c);
            else if (action == 2)
                f.stop(ForceEffect(a));
            else if (action == 3)
                f.stopAll(a != 0);
            f.update(pod);
            ++steps;
            for (int i = 0; i < 6; ++i) {
                int effect, gain, direction, parameter;
                in >> effect >> gain >> direction >> parameter;
                const auto &slot = f.state()[i];
                const bool same = effect < 0 ? !slot.playing
                                             : slot.playing && slot.effect == effect && slot.gain == gain &&
                                                   slot.direction == direction && slot.parameter == parameter;
                if (!same && failures++ < 12)
                    std::cerr << "race " << races << " step " << steps << " slot " << i << " expected " << effect
                              << ' ' << gain << ' ' << direction << ' ' << parameter << " got "
                              << (slot.playing ? slot.effect : -1) << ' ' << slot.gain << ' ' << slot.direction
                              << ' ' << slot.parameter << '\n';
            }
            if (!in)
                throw std::runtime_error("Short fixture");
        }
        if (failures || steps < 1000)
            throw std::runtime_error(std::to_string(failures) + " mismatches in " + std::to_string(steps) + " steps");
        std::cout << "PASS " << steps << " steps of " << races << " races match the original's effects\n";
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
