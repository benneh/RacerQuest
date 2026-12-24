// SPDX-License-Identifier: AGPL-3.0-or-later
// Original recovery search 0x4744b0, movement reset 0x473f40, and post-death repair.
#include "recovery.hpp"
#include <stdexcept>
#pragma clang fp contract(off)
namespace rq {
bool StationaryAiRecovery::update(Vec3 position, uint32_t flags0, float throttle, bool computerRacing,
                                  double dt) {
    const bool eligible = computerRacing && (flags0 & 0x80) && (flags0 & 15) == 2 &&
                          !(flags0 & 0x7020) && throttle > .1f;
    if (!eligible || !std::isfinite(dt) || dt <= 0 || dt > .05 ||
        !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
        *this = {};
        return false;
    }
    // Use original simulation units, independently of adjustable VR world scale.
    // Ordinary travel, including vertical motion, starts a fresh window;
    // contact/hover jitter cannot hold it open.
    if (!active || length(position - anchor) > 20) {
        anchor = position;
        elapsed = 0;
        active = true;
        return false;
    }
    elapsed += dt;
    if (elapsed < 8)
        return false;
    *this = {};
    return true;
}
void requestOriginalAiStallRecovery(uint32_t &flags0, float &idleTime) {
    if (!(flags0 & 0x80))
        return;
    if ((flags0 & 15) != 2 || (flags0 & 0x6000))
        idleTime = 0;
    else if (idleTime > 5 || ((flags0 & 0x100) && idleTime > 2))
        flags0 |= 0x1000;
}
ExplosionEvent startOriginalExplosion(SpeedState &s, float &timer, unsigned side, OriginalRandom &random,
                                      const OriginalSpeechDispatch &speech,
                                      const OriginalFireballDispatch &fireball) {
    ExplosionEvent event;
    if ((!(s.flags0 & 0x20) && !(s.flags1 & 0x4000000)) || (s.flags1 & 0x4000) || (s.flags0 & 0x7000))
        return event;
    s.flags0 &= 0xff5fffffu;
    timer = float(double(float(random.next())) * 4.6566128730773926e-10 + 2.);
    s.flags1 |= 0x4000;
    event.started = true;
    event.side = side & 2 ? 2 : side & 1 ? 1 : 0;
    if (event.side) {
        s.flags1 |= event.side == 2 ? 0x8000 : 0x10000;
        if (fireball)
            fireball(event.side == 2 ? 1 : 2, .3f, random);
        for (int i = 0; i < 2; ++i) {
            double choice = double(float(random.next())) * 4.6566128730773926e-10;
            event.sounds[i] = choice < double(.33f) ? 0x34 : choice < double(.66f) ? 0x35 : 0x36;
            event.pitches[i] =
                float(double(float(random.next())) * 4.6566128730773926e-10 * double(.2f) + double(.1f));
        }
    }
    if (speech)
        speech(event.side ? std::array<int, 5>{9, 9, 9, 9, 9} : std::array<int, 5>{13, 14, 13, 14, 13},
               random);
    return event;
}
ExplosionEvent applyOriginalImpact(SpeedState &s, float maximumSpeed, float currentSpeed, float force,
                                   float turnModifier, float &timer, OriginalRandom &random,
                                   const OriginalSpeechDispatch &speech,
                                   const OriginalFireballDispatch &fireball) {
    int side = handleOriginalImpact(s, maximumSpeed, currentSpeed, force, turnModifier);
    if (side < 0)
        return {};
    auto event = startOriginalExplosion(s, timer, unsigned(side), random, speech, fireball);
    // Explode clears the boost bit; retail DeathSpeed sets it after that call.
    s.throttle = 5;
    s.flags0 |= 0x800000;
    return event;
}
void advanceOriginalExplosion(SpeedState &s, float speed, float &timer, double dt) {
    if (s.flags1 & 0x4000) {
        timer -= float(dt);
        if (speed < 200 || timer < 0)
            s.flags0 |= 0x1000;
    }
}
void advanceOriginalRecoveryImmunity(SpeedState &s, float &timer, double dt) {
    if (timer > 0)
        timer -= float(dt);
    if (s.flags0 & 0x2000) {
        if (timer <= 0) {
            s.flags0 &= ~0x2000u;
            s.flags1 |= 0x200000;
        }
    } else if ((s.flags0 & 0x4080) == 0x4080 && timer <= 0) {
        timer = 3;
        s.flags0 = (s.flags0 & ~0x4000u) | 0x2000;
    }
}
bool advanceOriginalDeathClock(DeathCameraClock &clock, SpeedState &s, float &immunity, double dt) {
    if (!clock.active)
        return false;
    clock.timer -= float(dt);
    if (clock.stage == 0 && clock.timer < 0) {
        clock.stage = 2;
        clock.timer = 1.5f;
    } else if (clock.stage == 2 && clock.timer < 0) {
        clock.stage = 3;
        clock.timer = 0;
    } else if (clock.stage == 3) {
        immunity = 3;
        s.flags0 = (s.flags0 & ~0x4000u) | 0x2000;
        clock.active = false;
        return true;
    }
    return false;
}
bool findOriginalRecoveryPosition(const Route &r, RouteCursor &cursor, RoutePose &pose, bool live,
                                  const RecoveryCandidate &candidate, unsigned limit) {
    if (limit > 4096)
        throw std::runtime_error("Invalid recovery search budget");
    auto c = cursor;
    auto matrix = pose;
    bool originallyLive = live, first = live;
    auto quantize = [&] { c.t = float(-std::floor(double(c.t) * -10.) * .1f); };
    if (!live) {
        quantize();
        if (c.t >= 1) {
            c.t = 0;
            stepRoute(r, c, true);
        }
    }
    for (unsigned i = 0; i < limit; ++i) {
        bool valid = candidate(c, matrix, live);
        if (valid) {
            if (!live && originallyLive) {
                live = true;
                c.t -= .09f;
                matrix = evaluateRoutePose(r, c, 0);
            } else {
                cursor = c;
                pose = matrix;
                return true;
            }
        } else {
            if (!first)
                c.t += live ? .04f : .1f;
            else {
                first = false;
                live = false;
                quantize();
            }
            matrix = evaluateRoutePose(r, c, 0);
        }
    }
    return false;
}
RoutePose originalResetPose(const RoutePose &p) {
    const auto &f = p.forward;
    Vec3 minusRight = p.right * -1;
    double flat = std::sqrt(double(f.x) * f.x + double(f.y) * f.y);
    float yaw = 0, pitch = 0, bank = 0;
    if (flat >= .001f) {
        float ratio = float(f.y / flat);
        yaw = ratio <= 1 ? originalArcCos(ratio) : 0;
        if (f.x > 0)
            yaw = -yaw;
        float q = float((double(f.y) * f.y + double(f.x) * f.x) / flat);
        pitch = q < 1 ? originalArcCos(q) : 0;
    } else {
        bank = originalArcCos(-minusRight.x);
        if ((minusRight.y > 0) == (f.z > 0))
            bank = -bank;
        pitch = 90;
    }
    if (f.z < 0)
        pitch = -pitch;
    if (flat >= .001f) {
        float ratio = float((double(f.x) * minusRight.y - double(f.y) * minusRight.x) / flat);
        bank = ratio >= 1 ? 0 : ratio <= -1 ? 180 : originalArcCos(ratio);
        if (minusRight.z < 0)
            bank = -bank;
    }
    auto sine = [](float v) { return float(std::sin(double(v) * 3.14159265358979323846 / 180.)); };
    auto cosine = [](float v) { return float(std::cos(double(v) * 3.14159265358979323846 / 180.)); };
    float sa = sine(pitch), ca = cosine(pitch), sb = sine(bank), cb = cosine(bank), sg = sine(yaw),
          cg = cosine(yaw);
    RoutePose out;
    out.right = {float(double(cb) * cg - double(sb) * sg * sa), float(double(sb) * cg * sa + double(cb) * sg),
                 -sb * ca};
    out.forward = {-ca * sg, ca * cg, sa};
    out.up = {float(double(cb) * sg * sa + double(sb) * cg), float(double(sb) * sg - double(cb) * cg * sa),
              cb * ca};
    out.position = p.position;
    return out;
}
void resetOriginalMovement(MotionState &m, GravityState &g, OrientationState &o, WallState &w, HeatState &h,
                           float &speed, float &turn, float &tilt, const RoutePose &pose) {
    m.speed.flags0 &= 0xfb65fdefu;
    m.speed.flags1 &= 0xff3fffffu;
    m.speed.throttle = m.speed.accelThrust = m.speed.boostValue = m.speed.groundDistance = 0;
    m.traction.velocity = m.slopeVelocity = m.collisionVelocity = m.opponentVelocity = m.wallPushback = {};
    m.traction.flags1 = m.speed.flags1;
    g.flags0 = o.flags0 = m.speed.flags0;
    g.flags1 = o.flags1 = m.speed.flags1;
    g.gravityScale = 32;
    g.worldDown = o.worldDown = {0, 0, -1};
    g.speed = g.fallStep = g.fallVelocity = 0;
    w.turnModifier = w.hitCooldown = 0;
    h.temperature = 100;
    h.manualTilt = 0;
    speed = turn = tilt = o.turnRate = o.tiltTarget = o.tiltAngle = o.manualTilt = 0;
    o.right = pose.right;
    o.forward = pose.forward;
    o.up = pose.up;
}
void repairOriginalRecoveryDamage(HeatState &h, EngineDamageState &d) {
    for (int i = 0; i < 6; ++i) {
        h.engineStatus[i] &= ~8u;
        if (d.damage[i] > .1f)
            d.damage[i] = .1f;
    }
}
} // namespace rq
