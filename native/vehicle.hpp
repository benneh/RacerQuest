// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "ai.hpp"
#include "collision.hpp"
#include "ground_contact.hpp"
#include "hover_pads.hpp"
#include "pod_shadows.hpp"
#include "physics.hpp"
#include "pod_animation.hpp"
#include "pod_collision.hpp"
#include "race_rules.hpp"
#include "race_session.hpp"
#include "recovery.hpp"
#include "simulation_lod.hpp"
#include "smoke.hpp"
#include "scrape_lighting.hpp"
#include "race_taunt.hpp"
#include "flame_runtime.hpp"
#include "force_feedback.hpp"
#include "player_pod_motion.hpp"
#include "special_motion.hpp"
#include "surface.hpp"
#include "track_route.hpp"
#include <memory>
#include <optional>

namespace rq {
struct DrivingInput {
    float throttle = 0, steering = 0;
    bool brake = false;
    float pitch = 0;
    bool boost = false, repair = false,taunt=false;
    float manualTilt = 0;
    bool slide = false;
    // Steering is a thumbstick's position, which follows the original's squared
    // curve, instead of a share of the best turn rate from a motion steering mode.
    bool stickSteering = false;
    // Throttle is a trigger's travel, which follows the original's throttle axis,
    // instead of a share of full thrust.
    bool analogThrottle = false;
};
struct AiDrivingInput {
    AiPacingInput pacing;
    int trackScript = -1;
    const std::vector<ProximityPod> *nearbyPods = nullptr;
    int self = -1;
};
// Integrated local/AI vehicle with original motion helpers and timed lap rules.
// Special surfaces and presentation remain
// incomplete; this is not yet a faithful complete race port.
struct RemotePod;
class PracticeVehicle {
    friend class RaceField;
    friend struct FlameIntegrationTest;
  public:
    using SpeechHandler =
        std::function<OriginalSoundRequest(const std::array<int, 5> &, OriginalRandom &, Vec3)>;
    using FireballHandler = std::function<void(int engine, Vec3 anchor, float scale, OriginalRandom &)>;
    using TrackFireHandler = std::function<void(const RouteCursor &, float, OriginalRandom &)>;

  private:
    PodStats stats;
    PodVisualOffsets visualOffsets;
    HoverPads hoverPads;
    HoverPads previousHoverPads;
    HoverPads spawnShadowPads;
    bool spawnShadowReady=false;
    bool previousVisualGroundReady=false;
    bool visualGroundReady = false;
    GroundContactState groundContact;
    SurfaceState surfaceState;
    SplineOrientationState splineOrientation;
    float specialPitchTarget = 0;
    MotionState motion;
    GravityState gravity;
    OrientationState orientation;
    WallState wall;
    BoostChargeState charge;
    HeatState heat;
    EngineDamageState engineDamage;
    OriginalRandom random;
    unsigned pilotIndex=0,flameSlot=0;
    float flameTimer=60;
    std::shared_ptr<FlameRuntime> flames;
    std::optional<PlayerPodMotion> flameMotion;
    // What another player's controls must be doing, read from how their pod moves.
    struct RemoteControls {
        double clock = 0, markAt = -1;
        Vec3 forward;
        float speed = 0, turnSeen = 0, throttleSeen = 0;
        bool brake = false, boost = false;
    } remoteControls;
    void estimateRemoteControls(const RemotePod &pod, double dt);
    FlameRuntime &ensureFlames();
    void emitFlame(const FlameAttackSpawn &);
    void advanceFlamePose(double dt);
    FlameAttackUpdateInput flameInput() const;
    void updateSoloFlame();
    float repairHoldTime = 0;
    float turnRate = 0, autoTilt = 0;
    std::shared_ptr<const TrackRoute> trackRoute;
    RouteCursor raceRoute;
    LapGate lapGate;
    StationaryAiRecovery stationaryAiRecovery;
    bool timed = false, clockHeld = false;
    TimedRace timedRace;
    bool computerControlled = false;
    AutopilotState autopilot;
    AiPacingState aiPacing;
    float recoveryInvincibility = 0;
    float explosionTimer = 0;
    double sincePodHit = 1;
    DeathCameraClock deathClock;
    VehicleSoundEvents pendingSounds;
    ExplosionSmokeEvents pendingExplosionSmoke;
    ScrapeLightContact pendingScrapeLight;
    ScrapeLightContact pendingPodScrape;
    std::array<Vec3, 2> visualEnginePositions;
    bool visualEnginesReady = false;
    SpeechHandler speechHandler;
    FireballHandler fireballHandler;
    TrackFireHandler trackFireHandler;
    bool repairSpeechActive = false;
    // What the player's controllers should feel of the last step.
    ForceFeedbackEvents pendingForces;
    uint32_t surfaceReaction = 0;
    float enginePull = 0;
    bool repairingEngines = false, enginesBurning = false, slideHeld = false;
    OriginalSoundRequest deferredSpeech{-1};
    OriginalSpeechDispatch speechDispatch();
    OriginalFireballDispatch fireballDispatch();
    void flushSpeech();
    bool captureExplosionSound(const ExplosionEvent &event);
    void updateRoute(Vec3 previous, const RayHit &ground, double dt);
    unsigned framePhase = 0;
    double frameDt = 0;
    float preparedTurn = 0;
    Vec3 framePrevious, proposedPosition, beforeAngles, angles;
    Vec3 bumpDirection;
    float bumpSpeed = 0;
    void prepareControls(DrivingInput input, double dt, const AiDrivingInput *ai);
    void hitDamage(WallHitEvent event);
    // LAN races: place a pod that another machine simulates, and drive it on if its player leaves.
    void followRemote(const TrackQueries &world, const std::optional<RemotePod> &pod, int laps,
                      const std::vector<Vec3> &cameras, double dt, bool started);
    void driveByComputer();
    void holdClock(bool held) { clockHeld = held; }

  public:
    void setPilot(unsigned pilot){if(pilotIndex!=pilot)flameMotion.reset();pilotIndex=pilot;}
    bool setFlamePool(SmokePool &pool){return ensureFlames().usePool(pool);}
    void resetFlames(){if(flames)flames->resetOwner(flameSlot);flameTimer=60;}
    void setFlameMotion(const PlayerPodMotion &motion){flameMotion=motion;flameMotion->initialized=false;}
    void presentFlame(const Mat4 &body,const Mat4 *engine=nullptr){if(flames)flames->present(flameSlot,recoveryEvents,body,engine);}
    void setSpeechHandler(SpeechHandler handler) {
        speechHandler = std::move(handler);
    }
    void setFireballHandler(FireballHandler handler) {
        fireballHandler = std::move(handler);
    }
    void setTrackFireHandler(TrackFireHandler handler) {
        trackFireHandler = std::move(handler);
    }
    OriginalRandom &raceRandom() { return random; }
    ScrapeLightContact takeScrapeLight() { return pendingScrapeLight.take(); }
    ScrapeLightContact takePodScrape() { return pendingPodScrape.take(); }
    // Original engine slots: 1 right, 2 left. Uses the latest displayed pose.
    Vec3 engineEffectPosition(int engine) const;
    void requestRaceSpeech(const std::array<int, 5> &candidates, OriginalRandom &raceRandom) {
        if (speechHandler) {
            auto sound = speechHandler(candidates, raceRandom, position);
            if (sound.sound >= 0)
                pendingSounds.emit(sound, position);
        }
    }
    Vec3 position, forward{0, 1, 0}, up{0, 0, 1};
    float visualTurnRate() const {
        return turnRate;
    }
    // Original 0x1f0 after movement-control modifiers, before turn-rate smoothing.
    float steeringAnimationTarget() const {
        return preparedTurn;
    }
    PodPoseInput animationInput() const;
    float speed = 0;
    bool needsReset = false, unsupportedSurface = false, engineFailed = false, crashed = false;
    unsigned boostEvents = 0, overheatEvents = 0, wallEvents = 0, damageEvents = 0;
    unsigned routeRebindings = 0, routeFailures = 0;
    unsigned recoveryEvents = 0;
    unsigned lapEvents = 0, podContactEvents = 0;
    unsigned detailedTransitions = 0;
    bool lapCrossed = false;
    float lapCrossingTime = 0;
    bool routeValid = false;
    float lapProgress = 0;
    PracticeVehicle(PodStats stats, PodVisualOffsets offsets, std::shared_ptr<const TrackRoute> route = {})
        : stats(stats), visualOffsets(offsets), trackRoute(std::move(route)) {}
    const RouteCursor &routeCursor() const {
        return raceRoute;
    }
    const LapGate &lapGateState() const {
        return lapGate;
    }
    float maximumSpeed() const {
        return stats.maxSpeed;
    }
    float engineSoundMass() const {
        return stats.bumpMass;
    }
    VehicleSoundEvents takeSoundEvents() {
        auto result = pendingSounds;
        pendingSounds = {};
        return result;
    }
    void setVisualEnginePositions(const std::array<Vec3, 2> &positions) {
        visualEnginePositions = positions;
        visualEnginesReady = true;
    }
    ForceFeedbackEvents takeForceEvents() {
        auto result = pendingForces;
        pendingForces = {};
        return result;
    }
    ForceFeedbackPod forcePod() const;
    ExplosionSmokeEvents takeExplosionSmokeEvents() {
        auto result = pendingExplosionSmoke;
        pendingExplosionSmoke = {};
        return result;
    }
    bool reset(const TrackQueries &world, Vec3 start, Vec3 direction, bool startTimedRace = false,
               bool computer = false, int aiOrdinal = 1, bool gridStart = false, Vec3 gridUp = {0, 0, 1},
               float savedBestLap = 3000, int raceLaps = TimedRace::laps);
    const AiPacingState &pacingState() const {
        return aiPacing;
    }
    const AutopilotState &autopilotState() const { return autopilot; }
    void stepAutopilot(const TrackQueries &world, const AiDrivingInput &input, double dt,
                       OriginalRandom *raceRandom = nullptr);
    const TimedRace &race() const {
        return timedRace;
    }
    bool isTimedRace() const {
        return timed;
    }
    // Place on the recovery route and begin the original timed return of control.
    // Presentation must hide this discontinuity before revealing the new pose.
    bool beginRecovery(const TrackQueries &world);
    void setSimulationViews(const std::vector<Vec3> &cameras);
    unsigned stationaryRecoveryRequests = 0;
    void checkAiStallRecovery(double dt) {
        requestOriginalAiStallRecovery(motion.speed.flags0, lapGate.idleTime);
        auto &flags = motion.speed.flags0;
        if (stationaryAiRecovery.update(position, flags, autopilot.throttle,
                                         computerControlled && (!timed || !timedRace.finished()), dt)) {
            flags |= 0x1000;
            ++stationaryRecoveryRequests;
        }
        needsReset |= (motion.speed.flags0 & 0x1000) != 0;
    }
    bool recovering() const {
        return deathClock.active;
    }
    bool exploding() const {
        return (motion.speed.flags1 & 0x4000) != 0;
    }
    void step(const TrackQueries &world, DrivingInput input, double dt, OriginalRandom *raceRandom = nullptr);
    // Field update phases mirror retail F0 -> all movement F1 -> contact F2.
    // Solo step/stepAutopilot call these in sequence for one vehicle.
    void prepareStep(DrivingInput input, double dt, OriginalRandom *raceRandom = nullptr);
    void prepareAutopilotStep(const AiDrivingInput &input, double dt, OriginalRandom *raceRandom = nullptr);
    void advanceMovement(const TrackQueries &world);
    void finishStep(const TrackQueries &world, OriginalRandom *raceRandom = nullptr,
                    const std::function<void()> &resolvePods = {});
    PodCollisionState podContactState() const;
    void setPodContactGeometry(const PodCollisionState &state);
    void applyPodImpact(float maximumSpeed, float force, OriginalRandom &raceRandom);
    const MotionState &motionState() const {
        return motion;
    }
    std::array<Mat4,3> shadowTransforms(float blend=1) const {
        return podShadowTransforms(previousHoverPads,visualGroundReady?hoverPads:spawnShadowPads,
                                   previousVisualGroundReady,visualGroundReady||spawnShadowReady,blend);
    }
    std::array<Mat4,3> visualShadowTransforms(float blend,int detailDistance,Vec3 displayPosition,
                                              Vec3 displayForward,Vec3 displayUp) const {
        if(motion.lodDistance<100||motion.lodDistance>=detailDistance)return shadowTransforms(blend);
        return projectedPodShadowTransforms(visualOffsets,displayPosition,displayForward,displayUp,
                                            stats.hoverHeight,motion.lodDistance,detailDistance);
    }
    const SurfaceState &surface() const {
        return surfaceState;
    }
    const GroundContactState &groundState() const {
        return groundContact;
    }
    const GravityState &gravityState() const {
        return gravity;
    }
    const HeatState &heatState() const {
        return heat;
    }
    const EngineDamageState &damageState() const {
        return engineDamage;
    }
    const BoostChargeState &chargeState() const {
        return charge;
    }
};
} // namespace rq
