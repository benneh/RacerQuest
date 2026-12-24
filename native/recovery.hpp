// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "route.hpp"
namespace rq {
// Original F0 prefix: AI with no sustained forward progress requests recovery
// after five seconds (two for the course favorite), outside recovery/immunity.
void requestOriginalAiStallRecovery(uint32_t &flags0, float &idleTime);
// Native fallback for an original counter blind spot: forwardTicks can remain
// high while a pod is stationary against a wall, preventing its idle timer.
// Track physical displacement only while active AI is requesting throttle.
struct StationaryAiRecovery {
    Vec3 anchor;
    double elapsed = 0;
    bool active = false;
    bool update(Vec3 position, uint32_t flags0, float throttle, bool computerRacing, double dt);
};
// The original search tries a live downward ray, then coarse baked mesh samples,
// then a live ray slightly before the coarse candidate. The callback also checks
// nearby pods. Returning false exhausts no state: cursor and pose remain unchanged.
using RecoveryCandidate = std::function<bool(const RouteCursor &, const RoutePose &, bool liveRay)>;
bool findOriginalRecoveryPosition(const Route &route, RouteCursor &cursor, RoutePose &pose, bool liveRay,
                                  const RecoveryCandidate &candidate, unsigned maxAttempts = 256);
RoutePose originalResetPose(const RoutePose &pose);
void resetOriginalMovement(MotionState &motion, GravityState &gravity, OrientationState &orientation,
                           WallState &wall, HeatState &heat, float &speed, float &turnRate, float &autoTilt,
                           const RoutePose &pose);
void repairOriginalRecoveryDamage(HeatState &heat, EngineDamageState &damage);
struct ExplosionEvent {
    bool started = false;
    unsigned side = 0;
    std::array<unsigned, 2> sounds{};
    std::array<float, 2> pitches{};
};
// Debris dispatch runs before sound/speech selection to preserve shared RNG order.
ExplosionEvent startOriginalExplosion(SpeedState &speed, float &timer, unsigned side, OriginalRandom &random,
                                      const OriginalSpeechDispatch &speech = {},
                                      const OriginalFireballDispatch &fireball = {});
// Complete DeathSpeed dispatch: explosion runs before the forced-throttle latch.
ExplosionEvent applyOriginalImpact(SpeedState &state, float maximumSpeed, float currentSpeed, float force,
                                   float turnModifier, float &timer, OriginalRandom &random,
                                   const OriginalSpeechDispatch &speech = {},
                                   const OriginalFireballDispatch &fireball = {});
void advanceOriginalExplosion(SpeedState &state, float speed, float &timer, double dt);
void advanceOriginalRecoveryImmunity(SpeedState &state, float &timer, double dt);
struct DeathCameraClock {
    unsigned stage = 0;
    float timer = 1;
    bool active = false;
};
// Preserve the original death camera's control-release clock, independently of
// its third-person camera motion, which is replaced by the VR presentation.
bool advanceOriginalDeathClock(DeathCameraClock &clock, SpeedState &state, float &immunity, double dt);
} // namespace rq
