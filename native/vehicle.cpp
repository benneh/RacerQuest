// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vehicle.hpp"
#include "race_field.hpp"
#include "player_control.hpp"
#include "track_impact.hpp"
#include "event_audio.hpp"
#include "movement_control.hpp"
#include "race_setup.hpp"
#include "recovery.hpp"
#include "slope.hpp"
#include "scrape_effect.hpp"
#include <stdexcept>
namespace rq {
FlameRuntime &PracticeVehicle::ensureFlames(){if(!flames)flames=std::make_shared<FlameRuntime>();return *flames;}
void PracticeVehicle::emitFlame(const FlameAttackSpawn &request) {
    if(!request.requested)return;
    for(const auto &sound:request.sounds)
        pendingSounds.emit({sound.sound,sound.priority,sound.pitch,sound.volume,
            sound.parameter!=0,sound.flags!=0,sound.minimumDistance,sound.maximumDistance},request.position);
    ensureFlames().spawn(flameSlot,recoveryEvents,request);
}
void PracticeVehicle::advanceFlamePose(double dt) {
    if(flameMotion)flameMotion->update(animationInput(),dt);
}
FlameAttackUpdateInput PracticeVehicle::flameInput() const {
    FlameAttackUpdateInput input;
    input.flags0=motion.speed.flags0;input.flags1=motion.speed.flags1;input.body=animationInput().body;
    input.detailed=flameMotion&&flameMotion->initialized;
    if(input.detailed)input.engine=flameMotion->originalParts[0];
    return input;
}
void PracticeVehicle::updateSoloFlame() {
    if(!flames)return;
    auto input=flameInput();flames->sample(flameSlot,recoveryEvents,input);
    flames->apply(flameSlot,recoveryEvents,updateOriginalFlameAttack(input,{},random));
}
PodPoseInput PracticeVehicle::animationInput() const {
    PodPoseInput input;
    const Vec3 axes[] = {orientation.right, forward, up, position};
    for (unsigned i = 0; i < 4; ++i) {
        input.body.m[i * 4] = axes[i].x;
        input.body.m[i * 4 + 1] = axes[i].y;
        input.body.m[i * 4 + 2] = axes[i].z;
    }
    input.motion.flags0 = motion.speed.flags0;
    input.motion.flags1 = motion.speed.flags1;
    input.motion.speed = speed;
    input.motion.pitch = motion.speed.pitch;
    input.motion.bank = orientation.tiltAngle;
    input.motion.wallVelocity = motion.collisionVelocity;
    input.motion.podVelocity = motion.opponentVelocity;
    input.gravity = gravity.worldDown;
    // The original hides the shadow pads beyond 100 units, where it also stops drawing the
    // detailed pod. Full rival detail draws it further away, so use the real ground there.
    const float pad = hoverPads.transforms[0].m[14];
    input.groundHeight = visualGroundReady && pad != -100000 ? pad : groundContact.groundZ;
    input.lodDistance = motion.lodDistance;
    return input;
}
void PracticeVehicle::updateRoute(Vec3 previous, const RayHit &ground, double dt) {
    lapCrossed = false;
    lapCrossingTime = 0;
    if (!trackRoute)
        return;
    auto advanced = advanceRaceRoute(trackRoute->route, raceRoute, position, previous, dt);
    int binding = trackRoute->rebind(raceRoute, position, previous, ground, motion.speed.flags1, dt);
    routeValid = (advanced.complete || binding == 1) && binding != -2;
    if (binding == 1)
        ++routeRebindings;
    if (!routeValid)
        ++routeFailures;
    else {
        lapProgress = routeLapProgress(trackRoute->route, raceRoute, trackRoute->progress);
        lapCrossed = updateOriginalLapGate(lapGate, lapProgress, advanced.forward || binding == 1,
                                           motion.speed.flags0, trackRoute->progress.finishNode, dt);
        if (lapCrossed) {
            ++lapEvents;
            lapCrossingTime = advanced.crossingTime;
        }
        updateOriginalRouteCounters(lapGate, advanced.forward, advanced.backward);
    }
}
bool PracticeVehicle::reset(const TrackQueries &world, Vec3 start, Vec3 direction, bool startTimedRace,
                            bool computer, int aiOrdinal, bool gridStart, Vec3 gridUp, float savedBestLap,int raceLaps) {
    if(raceLaps<1||raceLaps>5)throw std::invalid_argument("Invalid race lap count");
    resetFlames();if(flameMotion)flameMotion->initialized=false;
    remoteControls = {};
    framePhase = 0;
    pendingSounds = {};
    pendingExplosionSmoke = {};
    pendingScrapeLight = {};
    pendingPodScrape = {};
    visualEnginesReady = false;
    deferredSpeech = {-1};
    repairSpeechActive = false;
    pendingForces = {};
    surfaceReaction = 0;
    enginePull = 0;
    repairingEngines = enginesBurning = slideHeld = false;
    hoverPads = {};
    previousHoverPads={};previousVisualGroundReady=false;
    spawnShadowPads={};spawnShadowReady=false;
    visualGroundReady = false;
    groundContact = {};
    surfaceState = {};
    splineOrientation = {};
    specialPitchTarget = 0;
    bumpDirection = {};
    bumpSpeed = 0;
    podContactEvents = 0;
    detailedTransitions = 0;
    motion = {};
    motion.traction.referenceRate = originalFrameRate;
    computerControlled = computer;
    autopilot = {};
    aiPacing = {};
    if (computer)
        initializeOriginalAi(autopilot, aiPacing, aiOrdinal);
    motion.speed.flags0 = computer ? 0x92 : 0x22;
    timed = startTimedRace;
    clockHeld = false;
    timedRace = {};
    timedRace.lapCount = raceLaps;
    // Jdge Begin (0x463a50) loads +0x1d0 from the saved course's best lap.
    // The scoring rules then lower this same threshold for new local records.
    timedRace.bestLap = savedBestLap;
    if (timed)
        motion.speed.flags0 = computer ? 0x91 : 0x21; // Original pre-Go state.
    gravity = {};
    orientation = {};
    wall = {};
    orientation.referenceRate = wall.referenceRate = originalFrameRate;
    sincePodHit = 1;
    charge = {};
    heat = {};
    engineDamage = {};
    random = {};
    repairHoldTime = 0;
    boostEvents = overheatEvents = wallEvents = damageEvents = 0;
    routeRebindings = routeFailures = 0;
    recoveryEvents = 0;
    recoveryInvincibility = 0;
    explosionTimer = 0;
    deathClock = {};
    routeValid = false;
    lapProgress = 0;
    lapGate = {};
    stationaryAiRecovery = {};
    stationaryRecoveryRequests = 0;
    // Retail starts behind the line with .9 progress and no high-water mark.
    // This prevents the first grid-to-line crossing from awarding a completed lap.
    if (computer || gridStart)
        lapGate.current = lapGate.previous = .9f;
    lapEvents = 0;
    lapCrossed = false;
    lapCrossingTime = 0;
    turnRate = preparedTurn = autoTilt = speed = 0;
    needsReset = unsupportedSurface = engineFailed = crashed = false;
    GroundContact ground;
    if (gridStart) {
        // Retail Init casts from the grid itself, without the driving ray's
        // two-unit origin offset or the exploration reset's raised fallback.
        auto hit = world.raycast(start, {0, 0, -1}, 40);
        position = start;
        position.z = originalGridHeight(start.z, stats.hoverHeight, hit.hit ? hit.distance : -1.f);
        ground.hit = hit.hit;
        ground.surface = hit;
        if (hit.hit) {
            ground.normal = hit.normal;
            ground.groundZ = hit.point.z;
        }
        // Init preserves the supplied spline basis, including on a ray miss.
        up = gridUp;
        forward = direction;
    } else {
        ground = world.ground(start, {0, 0, -1}, {0, 0, 1}, false);
        if (!ground.hit)
            ground = world.ground(start + Vec3{0, 0, 1000}, {0, 0, -1}, {0, 0, 1}, false);
        if (!ground.hit) {
            needsReset = true;
            return false;
        }
        position = {start.x, start.y, ground.groundZ + stats.hoverHeight};
        up = ground.normal;
        forward = normalize(direction - up * dot(direction, up));
        if (length(forward) < .1f)
            forward = {0, 1, 0};
    }
    framePrevious = proposedPosition = position;
    groundContact.normal = ground.normal;
    groundContact.groundZ = ground.groundZ;
    groundContact.terrain = ground.surface.meshId;
    orientation.forward = forward;
    orientation.up = up;
    orientation.right = normalize(cross(forward, up));
    motion.speed.groundDistance = stats.hoverHeight;
    if (trackRoute) {
        raceRoute = initRoute(trackRoute->route);
        updateRoute(position, ground.surface, 0);
    }
    if(ground.hit) {
        // Countdown physics is frozen. Seed only presentation from the ray
        // already used to place the grid; leave hover/animation physics intact.
        updateOriginalHoverPads(spawnShadowPads,visualOffsets,orientation.right,forward,up,position,
                                ground.normal,position.z-ground.groundZ,0);
        spawnShadowReady=true;
    }
    return true;
}
bool PracticeVehicle::beginRecovery(const TrackQueries &world) {
    if (!needsReset || deathClock.active || !trackRoute || !routeValid || unsupportedSurface)
        return false;
    auto cursor = raceRoute;
    RoutePose pose;
    if (!trackRoute->recoveryPose(cursor, pose, world))
        return false;
    pose = originalResetPose(pose);
    if(flames)flames->retire(flameSlot);
    flameTimer=60;if(flameMotion)flameMotion->recover();
    // HandleRespawnFlag clears request/explosion flags. Control remains locked
    // until the original death-camera clock releases it roughly 2.5 seconds later.
    motion.speed.flags0 = (motion.speed.flags0 & ~0x1000u) | 0x4000;
    motion.speed.flags1 &= 0xfffe3fffu;
    resetOriginalMovement(motion, gravity, orientation, wall, heat, speed, turnRate, autoTilt, pose);
    preparedTurn = 0; // Original ResetMovement also clears target turn (0x1f0).
    pendingScrapeLight = {};
    pendingPodScrape = {};
    repairOriginalRecoveryDamage(heat, engineDamage);
    splineOrientation.tubeAngle = splineOrientation.pitchRate = specialPitchTarget = 0;
    framePhase = 0;
    framePrevious = proposedPosition = pose.position;
    position = pose.position;
    forward = pose.forward;
    up = pose.up;
    raceRoute = cursor;
    // ResetToSpline with zero offset preserves lap history, but clears motion
    // counters. The next route update observes the recovery displacement once.
    lapGate.idleTime = 0;
    lapGate.forwardTicks = 0;
    lapGate.backwardCrossings = 0;
    stationaryAiRecovery = {};
    lapCrossed = false;
    lapCrossingTime = 0;
    gravity.flags0 = orientation.flags0 = motion.speed.flags0;
    recoveryInvincibility = 10;
    deathClock = {0, 1, true};
    pendingForces.destroyed = true;
    needsReset = crashed = engineFailed = false;
    lapProgress = routeLapProgress(trackRoute->route, raceRoute, trackRoute->progress);
    ++recoveryEvents;
    return true;
}
void PracticeVehicle::setSimulationViews(const std::vector<Vec3> &cameras) {
    motion.lodDistance = orientation.lodDistance = originalSimulationDistance(position, cameras);
    if (trackRoute &&
        enterOriginalDetailedSimulation(motion.speed.flags0, motion.speed.flags1, motion.lodDistance)) {
        position = routePoseAtOffset(trackRoute->route, raceRoute, 0).position;
        proposedPosition = position;
        ++detailedTransitions;
    }
}
void PracticeVehicle::step(const TrackQueries &world, DrivingInput input, double dt,
                           OriginalRandom *raceRandom) {
    const bool validStep=std::isfinite(dt)&&dt>0&&dt<=.05;
    if(validStep&&flames)flames->beginStep(dt);
    prepareStep(input, dt, raceRandom);
    advanceMovement(world);
    finishStep(world, raceRandom);
    if(validStep){advanceFlamePose(dt);updateSoloFlame();}
    if(raceRandom)*raceRandom=random;
}
void PracticeVehicle::stepAutopilot(const TrackQueries &world, const AiDrivingInput &input, double dt,
                                    OriginalRandom *raceRandom) {
    const bool validStep=std::isfinite(dt)&&dt>0&&dt<=.05;
    if(validStep&&flames)flames->beginStep(dt);
    prepareAutopilotStep(input, dt, raceRandom);
    advanceMovement(world);
    finishStep(world, raceRandom);
    if(validStep){advanceFlamePose(dt);updateSoloFlame();}
    if(raceRandom)*raceRandom=random;
}
void PracticeVehicle::prepareStep(DrivingInput input, double dt, OriginalRandom *raceRandom) {
    if (computerControlled)
        throw std::logic_error("Computer pod needs autopilot input");
    if (raceRandom)
        random = *raceRandom;
    if (timed && timedRace.finished() && trackRoute) {
        // The finish flags transfer control to the original route autopilot.
        AiDrivingInput ai;
        ai.pacing.flags0 = motion.speed.flags0;
        ai.pacing.trackLength = trackRoute->progress.length;
        prepareControls({}, dt, &ai);
    } else
        prepareControls(input, dt, nullptr);
    if (raceRandom)
        *raceRandom = random;
}
void PracticeVehicle::prepareAutopilotStep(const AiDrivingInput &input, double dt,
                                           OriginalRandom *raceRandom) {
    if ((!computerControlled && !(timed && timedRace.finished())) || !trackRoute)
        throw std::logic_error("Autopilot requires a computer pod and route");
    if (raceRandom)
        random = *raceRandom;
    prepareControls({}, dt, &input);
    if (raceRandom)
        *raceRandom = random;
}
void PracticeVehicle::prepareControls(DrivingInput input, double dt, const AiDrivingInput *ai) {
    framePhase = 0;
    frameDt = dt;
    lapCrossed = false;
    lapCrossingTime = 0;
    if (needsReset || unsupportedSurface || !std::isfinite(dt) || dt <= 0 || dt > .05)
        return;
    auto &s = motion.speed;
    bool recoveringAtStart = deathClock.active;
    if (recoveringAtStart)
        input = {};
    // Thresholds look at where the throttle is held; movement uses its thrust.
    float throttlePosition = input.throttle;
    if (input.analogThrottle) {
        const auto axis = originalThrottleAxis(input.throttle);
        input.throttle = axis.thrust;
        throttlePosition = axis.position;
    }
    sincePodHit += dt;
    if (ai)
        orientation.manualTilt = heat.manualTilt = 0;
    const bool flameAlive=flames&&flames->alive(flameSlot,recoveryEvents);
    if(ai&&pilotIndex==2&&(s.flags0&0x80)&&speed>200&&timed&&timedRace.score.completedLaps>=2&&ai->nearbyPods&&ai->self>=0) {
        std::vector<FlameQueryObject> objects;objects.reserve(ai->nearbyPods->size());
        for(const auto &peer:*ai->nearbyPods)objects.push_back({peer.position,peer.disabled});
        const FlameAiInput flameInput{s.flags0,pilotIndex,speed,timed?timedRace.score.completedLaps:0,position,orientation.right};
        const unsigned attempts=originalAiFlameRequests(flameInput,objects,unsigned(ai->self));
        for(unsigned attempt=0;attempt<attempts;++attempt)
            emitFlame(originalFlameAttackSpawn(s.flags0,flames&&flames->alive(flameSlot,recoveryEvents),flameTimer,position,random));
    }
    flameTimer=advanceOriginalFlameTimer(flameTimer,timed?timedRace.score.totalTime:0,
        flames?flames->alive(flameSlot,recoveryEvents):flameAlive,dt);
    if (timed && !timedRace.beforeStep(s.flags0, s.flags1, throttlePosition, input.boost, speed, dt))
        return;
    // Original F0 eligibility uses previous-frame speed and death/explosion flags.
    prepareOriginalThrottleFlags(s.flags0, wall.hitCooldown);
    s.flags0 &= ~0x200000u;
    if (speed > stats.maxSpeed * .75f && !(s.flags0 & 0x7000) && !(s.flags1 & 0x4000))
        s.flags0 |= 0x200000;
    s.flags0 =
        speed > stats.maxSpeed && (s.flags0 & 0x800000) ? s.flags0 | 0x40000000 : s.flags0 & ~0x40000000u;
    float targetTurn = 0;
    // Release the player's slide when finish-line autopilot takes control.
    // Retail player control also forces sliding while airborne.
    s.flags1 = (!ai && (input.slide || (s.flags1 & 0x200))) ? s.flags1 | 8u : s.flags1 & ~8u;
    // Half throttle or less also loosens the grip, on its own or on top of a slide.
    s.flags1 = (!ai && !recoveringAtStart && throttlePosition <= .5f) ? s.flags1 | 4u : s.flags1 & ~4u;
    if (ai) {
        // Standings owns only the pacer/tether bits; retain vehicle lifetime/control flags.
        s.flags0 = (s.flags0 & ~0x18100u) | (ai->pacing.flags0 & 0x18100u);
        autopilot.flags0 = s.flags0;
        autopilot.flags1 = s.flags1;
        autopilot.position = position;
        autopilot.forward = forward;
        autopilot.down = gravity.worldDown;
        autopilot.groundDistance = s.groundDistance;
        autopilot.lodDistance = motion.lodDistance;
        autopilot.progress = lapProgress;
        autopilot.maximumProgress = lapGate.maximum;
        autopilot.pace = aiPacing.pace;
        autopilot.maximumTurn = stats.maxTurnRate;
        autopilot.lookAheadDistanceSq = aiPacing.lookAheadDistanceSq;
        autopilot.throttle = autopilot.turnTarget = 0;
        if ((s.flags0 & 15) == 2) {
            updateOriginalAutopilot(autopilot, trackRoute->route, raceRoute, ai->trackScript, random);
            s.pitch = autopilot.pitch;
            if (s.flags0 & 0x4000)
                autopilot.throttle = 0;
            if (ai->nearbyPods)
                autopilot.turnTarget = originalPodProximity(*ai->nearbyPods, ai->self, forward,
                                                            gravity.worldDown, autopilot.turnTarget)
                                           .turnTarget;
            auto pacingInput = ai->pacing;
            pacingInput.flags0 = s.flags0;
            pacingInput.flags1 = s.flags1;
            updateOriginalAiPacing(aiPacing, stats, pacingInput, dt, random);
        }
        s.speedMultiplier = motion.traction.paceMultiplier = aiPacing.pace;
        s.throttle = autopilot.throttle * s.speedMultiplier;
        targetTurn = std::clamp(autopilot.turnTarget * aiPacing.pace, -stats.maxTurnRate * aiPacing.pace,
                                stats.maxTurnRate * aiPacing.pace);
        if (s.flags1 & 0x4000000)
            s.flags0 |= 0x400;
        applyOriginalEngineFireDamage(s, heat, engineDamage, stats, dt, random);
        auto repair = repairOriginalEngines(s, heat, engineDamage, stats, dt, random, speechDispatch(),
                                            &repairSpeechActive, originalFrameRate);
        flushSpeech();
        if (repair.explodeSide >= 0 &&
            captureExplosionSound(startOriginalExplosion(s, explosionTimer, unsigned(repair.explodeSide),
                                                         random, speechDispatch(), fireballDispatch())))
            engineFailed = true;
    } else {
        float pitchInput = std::clamp(input.pitch, -1.f, 1.f);
        auto boost = updateOriginalBoostCharge(
            s.flags0, charge, {std::clamp(throttlePosition, 0.f, 1.f), 0, pitchInput, input.boost ? 1.f : 0.f},
            dt, random);
        auto boostSounds = originalBoostSounds(boost);
        for (unsigned i = 0; i < boostSounds.count; ++i)
            pendingSounds.emit(boostSounds.sounds[i], position);
        bool damagedSide = false;
        for (auto status : heat.engineStatus)
            damagedSide |= (status & 0x14) != 0;
        if (damagedSide)
            s.flags0 &= ~0x800000u;
        const float damagePull = originalDamageSteering(s.flags0, s.flags1, engineDamage, damagedSide);
        enginePull = damagePull / .6f; // Before its share of the steering is taken.
        slideHeld = input.slide;
        // ApplyEngineDamage 0x46aa30 marks the moment the first part catches fire.
        bool burning = false;
        for (auto status : heat.engineStatus)
            burning |= (status & 8) != 0;
        pendingForces.blowOut |= burning && !enginesBurning;
        enginesBurning = burning;
        repairHoldTime = input.repair ? float(repairHoldTime + dt) : 0;
        s.flags0 = repairHoldTime > .5f ? s.flags0 | 0x400 : s.flags0 & ~0x400u;
        applyOriginalEngineFireDamage(s, heat, engineDamage, stats, dt, random);
        auto repair = repairOriginalEngines(s, heat, engineDamage, stats, dt, random, speechDispatch(),
                                            &repairSpeechActive, originalFrameRate);
        flushSpeech();
        repairingEngines = repair.repairing;
        if (repair.explodeSide >= 0) {
            if (captureExplosionSound(startOriginalExplosion(s, explosionTimer, unsigned(repair.explodeSide),
                                                             random, speechDispatch(), fireballDispatch())))
                engineFailed = true;
        }
        s.throttle = std::clamp(input.throttle, -1.f, 1.f);
        // Pulling the nose up without thrust backs a stopped pod away from a wall.
        if (!recoveringAtStart && std::abs(s.throttle) <= .1f && pitchInput * .8f < -.5f && speed < 20)
            s.throttle = pitchInput * .8f * .4f;
        s.flags0 = input.brake ? s.flags0 | 0x200 : s.flags0 & ~0x200u;
        if (input.brake && speed < 70)
            s.flags0 &= ~0x10u;
        if (wall.hitCooldown <= 0 && s.throttle > .3f)
            s.flags0 |= 0x10;
        if (boost.fired && !damagedSide && (s.flags0 & 0x200000)) {
            random.next(); // original control latch consumes another sample
            s.flags0 |= 0x800000;
            ++boostEvents;
        }
        if (throttlePosition <= .5f)
            s.flags0 &= ~0x800000u;
        const auto taunt=originalRaceTaunt(s.flags0,s.flags1,pilotIndex,input.taunt,
            flames&&flames->alive(flameSlot,recoveryEvents),flameTimer,position,random);
        emitFlame(taunt.flame);
        if(taunt.fired)requestRaceSpeech(taunt.candidates,random);
        if (!recoveringAtStart) {
            if (s.flags0 & 0x2000000) {
                specialPitchTarget = std::abs(pitchInput) >= .0625f
                                         ? -stats.maxTurnRate * pitchInput * std::abs(pitchInput) * .4f
                                         : 0;
                s.pitch = 0;
            } else
                s.pitch = pitchInput * .8f;
        }
        easeOriginalManualRoll(orientation.manualTilt, damagedSide ? 0 : input.manualTilt, speed, dt, originalFrameRate);
        heat.manualTilt = orientation.manualTilt;
        targetTurn = -(input.stickSteering ? stickTurnShare : steeringTurnShare)(input.steering, damagePull, s.pitch) * stats.maxTurnRate;
        if (s.pitch > .1f || s.pitch < -.1f) {
            if (s.throttle > .5f && (s.pitch > .1f || !(s.flags1 & 0x200)))
                s.throttle += s.pitch * .4f;
        }
    }
    // Original CalcTargetTurnRate (0x46cf00) suppresses throttle during the
    // short recovery window created by a hard wall response.
    if (wall.hitCooldown > 0)
        s.throttle = 0;
    // F0 (0x46d170) decrements only after the control wrapper has observed it.
    if (wall.hitCooldown > 0)
        wall.hitCooldown -= float(dt);
    preparedTurn = targetTurn;
    framePhase = 1;
}
void PracticeVehicle::advanceMovement(const TrackQueries &queries) {
    if (framePhase != 1)
        return;
    previousHoverPads=hoverPads;previousVisualGroundReady=visualGroundReady;
    auto world = queries.forVehicle(surfaceState.collisionToggles, speed);
    const double dt = frameDt;
    MovementControlState control;
    control.turnRate = turnRate;
    control.turnTarget = preparedTurn;
    control.autoTilt = autoTilt;
    control.pitchRate = splineOrientation.pitchRate;
    control.pitchTarget = specialPitchTarget;
    control.terrain = groundContact.terrain;
    control.splineTerrain = trackRoute ? trackRoute->meshAt(raceRoute) : 0;
    unsigned damaged = 0;
    for (auto status : heat.engineStatus)
        damaged |= status & 0x14;
    // F1 publishes every proposed position before any F2 pair-contact query.
    updateOriginalMovementControl(motion, gravity, orientation, wall, control, stats, position, framePrevious,
                                  damaged, dt, [&](Vec3 before) {
                                      return integrateOriginalMotion(
                                          motion, stats, before, forward, dt,
                                          [&](Vec3 &p, Vec3 from) { return world.slideMove(p, from); });
                                  });
    turnRate = control.turnRate;
    preparedTurn = control.turnTarget;
    beforeAngles = control.beforeAngles;
    angles = control.angles;
    splineOrientation.pitchRate = control.pitchRate;
    groundContact.terrain = control.terrain;
    orientation.worldDown = gravity.worldDown;
    proposedPosition = position;
    framePhase = 2;
}
void PracticeVehicle::finishStep(const TrackQueries &queries, OriginalRandom *raceRandom,
                                 const std::function<void()> &resolvePods) {
    if (framePhase != 2)
        return;
    auto world = queries.forVehicle(surfaceState.collisionToggles, speed);
    const double dt = frameDt;
    // Retail F2 saves its own proposed position before pair contact. A preceding
    // object's contact may already have changed this proposal; this object's own
    // pair correction affects its peer and impulse, but track contact uses the copy.
    Vec3 contactPosition = proposedPosition;
    const bool wallMode = (motion.speed.flags0 & 0x2000000) != 0;
    motion.speed.flags1 &= ~0x20000000u; // F2 clears the prior cached-ground marker.
    if (resolvePods)
        resolvePods();
    if (raceRandom)
        random = *raceRandom;
    Vec3 orientationPosition = position;
    position = contactPosition;
    const Vec3 previous = framePrevious;
    auto &s = motion.speed;
    GroundContact ground;
    groundContact.splineTerrain = trackRoute ? trackRoute->meshAt(raceRoute) : 0;
    GroundContactHooks contactHooks;
    contactHooks.raycast = [&](Vec3 p, Vec3 &normal) {
        ground = world.ground(p, gravity.worldDown, groundContact.normal, (s.flags1 & 0x400) != 0,
                              groundContact.splineTerrain, (s.flags1 & 0x80) != 0);
        normal = ground.normal;
        groundContact.groundZ = ground.groundZ;
        groundContact.terrain = ground.surface.meshId;
        return ground.distance;
    };
    contactHooks.slope = [&](bool magnet, Vec3, float distance, Vec3 normal) {
        applyOriginalSlopeSteering(motion.slopeVelocity, autoTilt, normal, forward, gravity.worldDown,
                                   distance, speed, magnet, dt, originalFrameRate);
    };
    contactHooks.gravity = [&](Vec3 &p, float distance) {
        gravity.flags0 = s.flags0;
        gravity.flags1 = s.flags1;
        gravity.up = groundContact.normal;
        gravity.speed = speed;
        gravity.pitch = s.pitch;
        gravity.rightAxisZ = orientation.right.z;
        auto landing = applyOriginalGravity(gravity, stats, p, distance, dt);
        s.flags0 = gravity.flags0;
        s.flags1 = gravity.flags1;
        if (landing.emitted)
            hitDamage({0x426f746d, landing.force});
    };
    contactHooks.splineHeight = [&] {
        return trackRoute ? routePoseAtOffset(trackRoute->route, raceRoute, 0).position.z : position.z;
    };
    contactHooks.blockMove = [&](Vec3 &p, Vec3 before) { world.blockMove(p, before); };
    contactHooks.scrapeMove = [&](Vec3 &p, Vec3 before) {
        const auto hit = world.scrapeMove(p, before, stats.intersectRadius, up, orientation.manualTilt);
        pendingScrapeLight.record(hit.resolution.hit, speed, up, hit.resolution.normal,
                                 hit.resolution.point, orientation.right);
    };
    contactHooks.wallCollision = [&](Vec3 correction, Vec3 normal) {
        auto hit = applyOriginalWallCollision(motion, wall, correction, normal, forward, gravity.worldDown,
                                              speed, dt);
        if (hit.type) {
            ++wallEvents;
            hitDamage(hit);
        }
    };
    contactHooks.hoverPads = [&](Vec3 p, float distance, Vec3 normal) {
        visualGroundReady = true;
        return updateOriginalHoverPads(hoverPads, visualOffsets, orientation.right, orientation.forward,
                                       orientation.up, p, normal, distance, motion.lodDistance);
    };
    float contactDistance;
    if (wallMode) {
        ground.normal = orientation.up;
        contactDistance = updateOriginalWallContact(motion, position, previous, ground.normal, contactHooks);
    } else {
        ground.normal =
            updateOriginalGroundContact(motion, groundContact, hoverPads, position, previous, contactHooks);
        contactDistance = s.groundDistance;
    }
    if (ground.surface.meshId != groundContact.terrain)
        ground.surface = world.surface(groundContact.terrain);
    if (hoverPads.transforms[0].m[14] == -100000)
        visualGroundReady = true;
    const uint32_t contactFlags0 = s.flags0;
    Vec3 delta = position - previous;
    float previousSpeed = speed;
    speed = (wallMode || (s.flags0 & 0x4000000) ? length(delta)
                                                : std::sqrt(delta.x * delta.x + delta.y * delta.y)) /
            float(dt);
    if (dot(forward, delta) < 0)
        speed = -speed;
    if (s.flags0 & 0x5000)
        speed = 0;
    advanceOriginalExplosion(s, speed, explosionTimer, dt);
    if (!(s.flags0 & 0x80) || (s.flags1 & 0x4000000)) {
        if (captureExplosionSound(applyOriginalImpact(s, previousSpeed, speed, previousSpeed - speed,
                                                      wall.turnModifier, explosionTimer, random,
                                                      speechDispatch(), fireballDispatch())))
            crashed = true;
    } else
        s.flags1 &= ~0x10000000u;
    if ((s.flags0 & 0x1000) && !(contactFlags0 & 0x1000))
        crashed = true;
    // Original 0x47b520 consumes the impact-clamp flag after measuring actual speed.
    if (s.flags0 & 0x40000) {
        s.flags0 &= ~0x40000u;
        if (s.accelThrust > 0) {
            if (speed <= stats.maxSpeed) {
                float thrust = speed < 0 ? 0 : stats.acceleration * speed / (stats.maxSpeed - speed);
                s.accelThrust = std::min(s.accelThrust, thrust);
            } else
                s.accelThrust = .99900001f;
        }
    }
    if (updateOriginalHeat(s, heat, stats, dt, random, fireballDispatch()).damagedPart >= 0)
        ++overheatEvents;
    // Original control/contact wrapper order: measure prior tilt, integrate movement,
    // align to the surface and apply only the difference to the existing body basis.
    orientation.flags0 = s.flags0;
    orientation.flags1 = s.flags1;
    orientation.turnRate = turnRate;
    orientation.pitch = s.pitch;
    if (!wallMode) {
        if ((double(motion.lodDistance) - 400) * double(.0016666667070239782f) < 1 || (s.flags0 & 0x20) ||
            (s.flags1 & 0x4000000))
            calculateOriginalTilt(orientation, stats, ground.normal, contactDistance, angles, dt);
        angles = angles - beforeAngles;
    }
    if (wallMode || (s.flags0 & 0x4000000)) {
        if (trackRoute) {
            splineOrientation.lookAhead = autopilot.lookAhead;
            splineOrientation.turnTarget = preparedTurn;
            updateOriginalSplineOrientation(
                orientation, splineOrientation, orientationPosition, position, angles.z, dt,
                [&](float offset) {
                    return routePoseAtOffset(trackRoute->route, raceRoute, offset).position;
                });
            autopilot.lookAhead = splineOrientation.lookAhead;
            position = orientationPosition;
        }
    } else
        rotateOriginalBasis(orientation, angles);
    forward = orientation.forward;
    up = orientation.up;
    // Original F2 tags the current surface after orientation. Collision toggles
    // affect the next F1/F2 query; event dispatch preserves the surface-update order.
    SurfaceBehavior behavior{ground.surface.behaviorFlags, ground.surface.surfaceFlags,
                             ground.surface.clearCollisionFlags, ground.surface.setCollisionFlags,
                             ground.surface.meshId};
    surfaceReaction = ground.surface.hit ? behavior.reaction : 0;
    updateOriginalSurface(motion, surfaceState, ground.surface.hit ? &behavior : nullptr, position, previous,
                          speed, dt, {true, false, world.globalTriggerToken()}, [&](uint32_t mesh) {
                              world.trigger(mesh, position, previous, speed, (s.flags0 & 0x20) != 0,
                                            unsigned(timedRace.score.completedLaps), [&](unsigned type) {
                                                if (type == 106) {
                                                    if (trackFireHandler)
                                                        trackFireHandler(routeCursor(), speed, random);
                                                    return;
                                                }
                                                if (type == 104) {
                                                    const auto side = originalTrackKillSide(random);
                                                    if (captureExplosionSound(startOriginalExplosion(
                                                            s, explosionTimer, side, random,
                                                            speechDispatch(), fireballDispatch())))
                                                        crashed = true;
                                                    return;
                                                }
                                                const auto sound = applyOriginalTrackImpact(
                                                    s.accelThrust, type, dt, random,
                                                    [&](float force) { hitDamage({0x54323031, force}); });
                                                pendingSounds.emit(sound, position);
                                            }, {this, position, forward, s.flags0});
                          });
    unsupportedSurface = (s.flags0 & 0x6000000) && !trackRoute;
    needsReset = (s.flags0 & 0x1000) != 0;
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
        needsReset = true;
    else
        updateRoute(previous, ground.surface, dt);
    advanceOriginalRecoveryImmunity(s, recoveryInvincibility, dt);
    advanceOriginalDeathClock(deathClock, s, recoveryInvincibility, dt);
    if (!wallMode && (s.flags0 & 0x4000000) && contactDistance < 12)
        s.flags0 &= ~0x4000000u;
    if (timed && !clockHeld)
        timedRace.afterStep(s.flags0, s.flags1, lapCrossed, lapCrossingTime, dt);
    proposedPosition = position;
    framePhase = 0;
    if (raceRandom)
        *raceRandom = random;
}
// The messages carry no controls, and the original left those parts of a remote pod still.
// "Animate rival vehicles" shows them, so work them out: the turn rate and bank from the
// reported direction, the rest by comparing its speed with coasting and braking.
void PracticeVehicle::estimateRemoteControls(const RemotePod &pod, double dt) {
    auto &r = remoteControls;
    auto &s = motion.speed;
    r.clock += dt;
    const double at = r.clock - pod.age, span = at - r.markAt;
    if (r.markAt < 0 || span > .5 || span < 0) {
        r.markAt = at; r.forward = pod.forward; r.speed = pod.speed;
        r.turnSeen = r.throttleSeen = 0; r.brake = r.boost = false;
    } else if (span >= .05) {
        const float side = r.forward.x * pod.forward.y - r.forward.y * pod.forward.x;
        const float along = r.forward.x * pod.forward.x + r.forward.y * pod.forward.y;
        r.turnSeen = std::clamp(float(std::atan2(side, along) * 57.29577951308232 / span),
                                -stats.maxTurnRate, stats.maxTurnRate);
        const float top = stats.maxSpeed * .98f, before = std::clamp(r.speed, 0.f, top);
        auto after = [&](uint32_t flags) {
            SpeedState idle;
            idle.flags0 = flags;
            idle.accelThrust = stats.acceleration * before / (stats.maxSpeed - before);
            return updateOriginalSpeed(idle, stats, span);
        };
        const float coast = after(0), braked = after(0x200), now = std::min(pod.speed, r.speed > top ? pod.speed - r.speed + top : pod.speed);
        r.boost = pod.speed > stats.maxSpeed * 1.03f && pod.speed > r.speed * .99f;
        r.brake = before > 20 && now < (coast + braked) * .5f;
        // A moving pod that holds its speed is under power; one that coasts is not.
        r.throttleSeen = before > 20 ? std::clamp((now - coast) / std::max(before - coast, .5f), 0.f, 1.f)
                                     : now > r.speed + 1 ? 1.f : 0.f;
        r.markAt = at; r.forward = pod.forward; r.speed = pod.speed;
    }
    const float ease = float(1 - std::exp(-dt * 18));
    turnRate += (r.turnSeen - turnRate) * ease;
    preparedTurn = turnRate;
    s.throttle += (r.throttleSeen - s.throttle) * ease;
    s.flags0 = (s.flags0 & ~0x800200u) | (r.brake ? 0x200u : 0) | (r.boost ? 0x800000u : 0);
    orientation.turnRate = turnRate;
    orientation.tiltAngle = computeOriginalTilt(forward, orientation.right, gravity.worldDown).z;
}
// swrObjTest_F3 and swrRace lap progress for a remote racer: the sent flags replace
// their own bits, and the pod flies on from its last reported place at its last speed.
void PracticeVehicle::followRemote(const TrackQueries &queries, const std::optional<RemotePod> &pod, int laps,
                                   const std::vector<Vec3> &cameras, double dt, bool started) {
    previousHoverPads = hoverPads;
    previousVisualGroundReady = visualGroundReady;
    motion.lodDistance = orientation.lodDistance = originalSimulationDistance(position, cameras);
    framePhase = 0;
    framePrevious = position;
    auto &s = motion.speed;
    // Only 0x40 marks a remote racer (0x475ad0), and Go reaches every pod, remote or not.
    // Without it the cabin is fixed to the body in place of hanging from its spring.
    s.flags0 = (s.flags0 & 0xfff787cf) | 0x40;
    if (started)
        applyOriginalRaceGo(s.flags0);
    if (!pod)
        return; // still on the grid
    s.flags0 |= pod->flags0;
    s.flags1 = pod->flags1 | (s.flags1 & 0xf17bffff) | 0x10000000;
    speed = pod->speed;
    forward = orientation.forward = pod->forward;
    up = orientation.up = pod->up;
    orientation.right = normalize(cross(forward, up));
    estimateRemoteControls(*pod, dt);
    const Vec3 before = position;
    position = proposedPosition = pod->position + forward * float(speed * pod->age);
    auto world = queries.forVehicle(surfaceState.collisionToggles, speed);
    const auto ground = world.ground(position, {0, 0, -1}, groundContact.normal, false,
                                     trackRoute ? trackRoute->meshAt(raceRoute) : 0, false);
    if (ground.hit) {
        groundContact.normal = ground.normal;
        groundContact.groundZ = ground.groundZ;
        groundContact.terrain = ground.surface.meshId;
        s.groundDistance = ground.distance;
        updateOriginalHoverPads(hoverPads, visualOffsets, orientation.right, forward, up, position,
                                ground.normal, ground.distance, motion.lodDistance);
        visualGroundReady = true;
    }
    updateRoute(before, ground.surface, dt); // keeps the place on the course for a takeover
    lapCrossed = false;
    lapProgress = lapGate.current = pod->lapProgress;
    lapGate.maximum = pod->lapProgressMax;
    auto &score = timedRace.score;
    score.flags |= 1;
    score.completedLaps = std::clamp(pod->completedLaps, 0, laps);
    if (score.completedLaps < laps)
        score.lapTimes[size_t(score.completedLaps)] = pod->lapTime;
    score.totalTime = pod->totalTime;
    if (pod->finished || score.completedLaps == laps)
        score.flags |= 2;
}
void PracticeVehicle::driveByComputer() {
    computerControlled = true;
    // swrMultiplayer_MarkPodLocal: the owner changes, its handling does not.
    initializeOriginalAi(autopilot, aiPacing, -1);
    motion.speed.flags0 = (motion.speed.flags0 & ~0x6du) | 0x82;
    timedRace.score.flags |= 1;
    if (!timedRace.clock.running() && !timedRace.finished())
        timedRace.clock.flags = (timedRace.clock.flags & ~15u) | 1;
    framePrevious = proposedPosition = position;
}
void PracticeVehicle::hitDamage(WallHitEvent event) {
    if (motion.lodDistance < 500 && pendingForces.hitCount < pendingForces.hits.size())
        pendingForces.hits[pendingForces.hitCount++] = event.type;
    float before = engineDamage.totalDamage;
    OriginalSoundRequest sound{-1};
    applyOriginalHitDamage(motion.speed, heat, engineDamage, stats, event, random, motion.lodDistance, true,
                           false, &sound, speed, true, speechDispatch());
    if (sound.sound >= 0)
        pendingSounds.emit(sound, position);
    flushSpeech();
    if (engineDamage.totalDamage > before)
        ++damageEvents;
}
Vec3 PracticeVehicle::engineEffectPosition(int engine) const {
    // Retail Explode samples the last displayed engine matrix before recovery.
    // Headless simulations retain a body-relative fallback.
    Vec3 offset = visualOffsets.rightEngine;
    if (engine == 2)
        offset.x = -offset.x;
    Vec3 right = normalize(cross(forward, up));
    Vec3 source = position + right * offset.x + forward * offset.y + up * offset.z;
    if (visualEnginesReady && (engine == 1 || engine == 2))
        source = visualEnginePositions[engine - 1];
    return source;
}
OriginalFireballDispatch PracticeVehicle::fireballDispatch() {
    if (!fireballHandler)
        return {};
    return [this](int engine, float scale, OriginalRandom &rng) {
        fireballHandler(engine, engineEffectPosition(engine), scale, rng);
    };
}
ForceFeedbackPod PracticeVehicle::forcePod() const {
    ForceFeedbackPod pod;
    pod.flags0 = motion.speed.flags0;
    pod.flags1 = motion.speed.flags1;
    pod.surfaceReaction = surfaceReaction;
    pod.speed = speed;
    pod.maximumSpeed = stats.maxSpeed;
    pod.surfaceSpeedFactor = motion.speed.surfaceSpeedFactor;
    pod.manualTilt = orientation.manualTilt;
    pod.enginePull = enginePull;
    pod.slide = slideHeld;
    pod.repairing = repairingEngines;
    pod.damage = engineDamage.damage;
    pod.status = heat.engineStatus;
    return pod;
}
bool PracticeVehicle::captureExplosionSound(const ExplosionEvent &event) {
    pendingForces.exploded |= event.started;
    auto sounds = originalExplosionSounds(event);
    const Vec3 source = engineEffectPosition(event.side == 1 ? 2 : 1);
    if (event.started && event.side)
        pendingExplosionSmoke.emit(source);
    for (unsigned i = 0; i < sounds.count; ++i)
        pendingSounds.emit(sounds.sounds[i], source);
    flushSpeech();
    return event.started;
}
OriginalSpeechDispatch PracticeVehicle::speechDispatch() {
    if (!speechHandler)
        return {};
    return [this](const std::array<int, 5> &candidates, OriginalRandom &rng) {
        deferredSpeech = speechHandler(candidates, rng, position);
    };
}
void PracticeVehicle::flushSpeech() {
    if (deferredSpeech.sound >= 0)
        pendingSounds.emit(deferredSpeech, position);
    deferredSpeech = {-1};
}
PodCollisionState PracticeVehicle::podContactState() const {
    // Retail +0x1dc is the additive pod-contact velocity, distinct from the
    // +0x1d0 wall-contact accumulator used by applyOriginalWallCollision.
    return {framePrevious,       proposedPosition,    position, motion.opponentVelocity,
            bumpDirection,       stats.bumpMass,      speed,    bumpSpeed,
            motion.speed.flags0, motion.speed.flags1, false};
}
void PracticeVehicle::setPodContactGeometry(const PodCollisionState &state) {
    proposedPosition = state.proposed;
    position = state.position;
    motion.opponentVelocity = state.collisionVelocity;
    bumpDirection = state.bumpDirection;
    bumpSpeed = state.bumpSpeed;
}
void PracticeVehicle::applyPodImpact(float maximumSpeed, float force, OriginalRandom &raceRandom) {
    random = raceRandom;
    ++podContactEvents;
    pendingPodScrape = originalPodContactSpray(position, bumpDirection, orientation.right);
    // Both pods of a pair can be struck twice in one step, but touching pods
    // are only struck again in the original's next frame.
    if (sincePodHit > 0 && sincePodHit * originalFrameRate < .99) {
        raceRandom = random;
        return;
    }
    sincePodHit = 0;
    hitDamage({0x56684c74, force}); // Original VhLt dispatch precedes DeathSpeed.
    auto &s = motion.speed;
    uint32_t previousFlags = s.flags0;
    if (captureExplosionSound(applyOriginalImpact(s, maximumSpeed, speed, force, wall.turnModifier,
                                                  explosionTimer, random, speechDispatch(),
                                                  fireballDispatch())))
        crashed = true;
    if ((s.flags0 & 0x1000) && !(previousFlags & 0x1000))
        crashed = true;
    // An already-finished F2 slot may receive contact from a later slot.
    if (s.flags0 & 0x1000)
        needsReset = true;
    raceRandom = random;
}

} // namespace rq
