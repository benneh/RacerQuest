// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "math.hpp"
#include "sound_events.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
namespace rq {
struct PodStats {
    float antiSkid, turnResponse, maxTurnRate, acceleration, maxSpeed, airBrakeInv;
    float decelerationInterval, boostThrust, heatRate, coolRate, hoverHeight;
    float repairRate, bumpMass, damageMultiplier, intersectRadius;
};
PodStats readAiPodStats(const std::string &executable, unsigned index);
struct PodModelIds {
    unsigned detailed, alternate, opponent, distant;
};
PodModelIds readPodModelIds(const std::string &executable, unsigned index);
std::string readPodName(const std::string &executable, unsigned index);
// Rest-pose translations in right, left, cockpit, secondary-right, secondary-left order.
// The secondary pair is used only when the detailed model has headers 3 and 4.
std::array<Vec3, 5> readPodAssemblyOffsets(const std::string &executable, unsigned index);
struct PodCableAttachments {
    Vec3 cockpit, engine;
};
PodCableAttachments readPodCableAttachments(const std::string &executable, unsigned index);
// Original 0x46f0e0. Inputs and output are in game coordinates; side is +/-1,
// engineLevel is +1 for primary engines and -1 for Ben's secondary pair.
Mat4 originalPodCableTransform(const PodCableAttachments &anchors, const Mat4 &cockpit, const Mat4 &engine,
                               float side, float engineLevel);
struct CourseRaceInfo {
    unsigned model, spline, planet, track, favorite;
    unsigned originalIndex=0; // Global retail track enum; track above is the planet-local ordinal.
};
// Resolve by asset IDs because the presentation catalog has a different order.
CourseRaceInfo readCourseRaceInfo(const std::string &executable, unsigned model, unsigned spline);
struct PodVisualOffsets {
    Vec3 cockpit, rightEngine;
};
PodVisualOffsets readPodVisualOffsets(const std::string &executable, unsigned index);
struct SpeedState {
    uint32_t flags0 = 0, flags1 = 0, scoreFlags = 0;
    float throttle = 0, accelThrust = 0, boostValue = 0, speedMultiplier = 1;
    float groundDistance = 20, surfaceSpeedFactor = 1, surfaceSpeedBonus = 0, pitch = 0;
};
struct OriginalRandom {
    uint32_t state = 0x2750250;
    uint32_t next();
};
// Runs at the original dispatch point so speech selection consumes the same RNG
// before subsequent damage/repair decisions. The caller binds pilot and position.
using OriginalSpeechDispatch = std::function<void(const std::array<int, 5> &, OriginalRandom &)>;
using OriginalFireballDispatch = std::function<void(int engine, float scale, OriginalRandom &)>;
struct BoostChargeState {
    unsigned stage = 0;
    float timer = 0;
};
struct BoostInputs {
    float throttle = 0, digitalThrust = 0, pitch = 0, button = 0;
};
struct BoostChargeEvent {
    bool fired = false;
    float soundPitch = 0;
};
struct HeatState {
    float temperature = 100, manualTilt = 0;
    std::array<uint32_t, 6> engineStatus{};
};
struct HeatEvent {
    int damagedPart = -1, fireballEngine = 0;
};
struct EngineDamageState {
    std::array<float, 6> damage{}, worstDamage{};
    float repairTimer = 0, warningTimer = 0, totalDamage = 0;
    float hitFlashTimer = 0, vehicleBumpTimer = 0;
};
// The original does part of its handling once per drawn frame: grip, cabin sway,
// leaning, wall scraping. Those parts change as the frame rate rises, and players
// found sliding stops working above about 30.
constexpr float originalFrameRate = 30;
// The share of a value that survives one step, when the original keeps `keep` of
// it each drawn frame. A zero rate blends once per call, exactly as the executable does.
inline float keepOriginalFrame(float keep, double dt, float rate) {
    return rate <= 0 ? keep : keep > 0 ? float(std::pow(double(keep), dt * rate)) : 0.f;
}
struct RepairEvent {
    bool repairing = false;
    int explodeSide = -1;
};
void takeOriginalEngineDamage(SpeedState &speed, HeatState &heat, EngineDamageState &state,
                              const PodStats &stats, unsigned part, float amount, bool invincible = false);
void applyOriginalEngineFireDamage(SpeedState &speed, HeatState &heat, EngineDamageState &state,
                                   const PodStats &stats, double dt, OriginalRandom &random);
RepairEvent repairOriginalEngines(SpeedState &speed, HeatState &heat, EngineDamageState &state,
                                  const PodStats &stats, double dt, OriginalRandom &random,
                                  const OriginalSpeechDispatch &speech = {},
                                  bool *repairSpeechActive = nullptr, float referenceRate = 0);
BoostChargeEvent updateOriginalBoostCharge(uint32_t &flags0, BoostChargeState &state, BoostInputs input,
                                           double dt, OriginalRandom &random);
HeatEvent updateOriginalHeat(SpeedState &speed, HeatState &state, const PodStats &stats, double dt,
                             OriginalRandom &random, const OriginalFireballDispatch &fireball = {});
struct TractionState {
    uint32_t flags1 = 0;
    Vec3 velocity;
    float surfaceGripFactor = 1, slide = 1, paceMultiplier = 1;
    // Frame rate whose grip to reproduce at any step length. Zero blends once
    // per call, exactly as the original executable does.
    float referenceRate = 0;
};
struct MotionState {
    SpeedState speed;
    TractionState traction;
    Vec3 collisionVelocity; // Retail +0x1d0: wall response accumulator.
    Vec3 opponentVelocity;  // Retail +0x1dc: additive pod-contact impulse.
    Vec3 slopeVelocity, wallPushback;
    int lodDistance = 0;
};
struct WallState {
    float turnModifier = 0, hitCooldown = 0;
    // The original answers a wall once per drawn frame. At a reference rate, later
    // steps inside the same frame still slide along the wall but add no push or damage.
    float referenceRate = 0;
    double sinceHit = 1;
};
struct WallHitEvent {
    uint32_t type = 0; // original Hitt subtype; zero means no event
    float force = 0;
};
// Original F4 Hitt branch (0x474d80). Audio/force-feedback dispatch is external.
// Returns a mask of parts selected for damage, including immune damage requests.
uint32_t applyOriginalHitDamage(SpeedState &speed, HeatState &heat, EngineDamageState &damage,
                                const PodStats &stats, WallHitEvent hit, OriginalRandom &random,
                                int lodDistance = 0, bool hasScore = true, bool invincible = false,
                                OriginalSoundRequest *impactAudio = nullptr, float currentSpeed = 0,
                                bool spatialLocalImpact = true, const OriginalSpeechDispatch &speech = {});
// Returns the original explosion-side request, or -1; a direct reset sets flags0.
int handleOriginalImpact(SpeedState &state, float previousSpeed, float currentSpeed, float speedDrop,
                         float turnModifier, bool invincible = false, float minimumSpeed = 325,
                         float minimumDrop = 140);
WallHitEvent applyOriginalWallCollision(MotionState &motion, WallState &wall, Vec3 &correction,
                                        Vec3 groundNormal, Vec3 forward, Vec3 worldDown, float speed,
                                        double dt);
struct GravityState {
    uint32_t flags0 = 0, flags1 = 0;
    Vec3 worldDown{0, 0, -1}, up{0, 0, 1};
    float rollExtent = 0, rightAxisZ = 0, fallTimer = 0, fallVelocity = 0;
    float gravityScale = 32, speed = 0, pitch = 0, fallStep = 0;
};
struct LandingEvent {
    bool emitted = false;
    float force = 0;
};
struct OrientationState {
    Vec3 right{1, 0, 0}, forward{0, 1, 0}, up{0, 0, 1}, worldDown{0, 0, -1};
    uint32_t flags0 = 0, flags1 = 0;
    float pitch = 0, turnRate = 0, tiltTarget = 0, tiltAngle = 0, manualTilt = 0;
    float referenceRate = 0; // See keepOriginalFrame.
    int lodDistance = 0, renormalizeCounter = 0;
};
Vec3 computeOriginalTilt(Vec3 forward, Vec3 right, Vec3 reference);
float originalArcCos(float value);
double originalArcSinDegrees(float value);
void calculateOriginalTilt(OrientationState &state, const PodStats &stats, Vec3 groundNormal,
                           float groundDistance, Vec3 &angles, double dt);
void rotateOriginalBasis(OrientationState &state, Vec3 angleDelta);
// Collision callback receives original game coordinates and may push the proposed position.
using TrackContact = std::function<bool(Vec3 &proposed, Vec3 previous)>;
PodStats readPodStats(const std::string &executable, unsigned index);
float originalDecelerator(float deceleration, float dt);
float updateOriginalSpeed(SpeedState &state, const PodStats &stats, double dt);
float updateOriginalBoost(SpeedState &state, const PodStats &stats, double dt);
Vec3 applyOriginalTraction(TractionState &state, const PodStats &stats, float speed, Vec3 forward, double dt);
Vec3 integrateOriginalMotion(MotionState &state, const PodStats &stats, Vec3 position, Vec3 forward,
                             double dt, const TrackContact &contact = {});
LandingEvent applyOriginalGravity(GravityState &state, const PodStats &stats, Vec3 &position,
                                  float groundDistance, double dt);
void updateOriginalTurn(float &rate, float &headingDegrees, float targetRate, float response, float modifier,
                        float contactKick, double dt);
} // namespace rq
