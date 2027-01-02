// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_field.hpp"
#include <algorithm>
#include <stdexcept>
namespace rq {
namespace {
RacerPose currentPose(const PracticeVehicle &car) {
    return {car.position, car.forward, car.up};
}
} // namespace
RaceField::RaceField(const std::string &executable, std::shared_ptr<const TrackRoute> trackRoute,
                     CourseRaceInfo course, RaceFieldConfig config)
    : route(std::move(trackRoute)), courseFavorite(course.favorite) {
    if (!route || !std::isfinite(route->progress.length) || route->progress.length <= 0)
        throw std::invalid_argument("Race field needs a valid course route");
    if(config.laps<1||config.laps>5)throw std::invalid_argument("Invalid race field lap count");
    raceLaps=config.laps;
    settings =
        originalTrackAiSettings(int(course.planet), int(course.track), config.difficulty, config.demoPacing);
    if (settings.level <= 0)
        throw std::invalid_argument("Course has no original AI settings");
    afterRoster.state = config.seed;
    const bool network = !config.networkPilots.empty();
    if (network) {
        if (config.networkPilots.size() > 20 || config.networkSlot < 0 ||
            size_t(config.networkSlot) >= config.networkPilots.size())
            throw std::invalid_argument("Invalid LAN race roster");
        for (size_t i = 0; i < config.networkPilots.size(); ++i)
            entries.push_back({config.networkPilots[i], {int(i) == config.networkSlot, false}});
    } else
        entries = originalSinglePlayerRoster(config.pilot, course.favorite, config.count, config.rosterMode,
                                             afterRoster);
    cars.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto &entry = entries[i];
        auto stats = entry.ownership.local || network ? readPodStats(executable, entry.pilot)
                                           : readAiPodStats(executable, entry.pilot);
        if (entry.ownership.local && config.career)
            stats = upgradedPodStats(stats, *config.career);
        baseStats.push_back(stats);
        visualOffsets.push_back(readPodVisualOffsets(executable, entry.pilot));
        cars.emplace_back(stats, visualOffsets.back(), route);
        if (entry.ownership.local)
            local = int(i);
    }
    remote.assign(cars.size(), network);
    if (network)
        remote[size_t(local)] = 0;
    remoteStates.resize(cars.size());
    standings.resize(cars.size());
    peers.resize(cars.size());
    contacts.resize(cars.size());
    previous.resize(cars.size());
    speechRacers.resize(cars.size());
}
bool RaceField::reset(const TrackQueries &world, float savedBestLap) {
    initialized = false;
    failure.clear();
    flames->reset();
    random = afterRoster;
    std::fill(remoteStates.begin(), remoteStates.end(), std::nullopt);
    // InitTrack (0x466bd0) seeds the history with slot indices, not ranks or zeroes.
    for (size_t slot = 0; slot < previousSpeechRanks.size(); ++slot)
        previousSpeechRanks[slot] = int16_t(slot);
    std::vector<RacerOwnership> owners;
    for (const auto &entry : entries)
        owners.push_back(entry.ownership);
    spawn = originalSpawnOrder(owners, random);
    auto start = routePoseAtOffset(route->route, initRoute(route->route), 0);
    for (int slot : spawn.order) {
        // Pacing can alter handling values during a race; restart from base stats.
        cars[slot] = PracticeVehicle(baseStats[slot], visualOffsets[slot], route);
        cars[slot].setPilot(entries[slot].pilot);
        auto grid = originalGridPose(start, int(cars.size()), slot);
        if (!cars[slot].reset(world, grid.position, grid.forward, true, !entries[slot].ownership.local,
                              spawn.aiOrdinal[slot], true, grid.up,
                              entries[slot].ownership.local ? savedBestLap : 3000,raceLaps)) {
            failure = "Could not place racer " + std::to_string(slot + 1) + " on the starting grid";
            return false;
        }
        previous[slot] = currentPose(cars[slot]);
        cars[slot].flames=flames;cars[slot].flameSlot=unsigned(slot);
    }
    std::fill(standings.begin(), standings.end(), StandingRacer{});
    refreshStandings();
    initialized = true;
    return true;
}
void RaceField::refreshStandings() {
    for (size_t i = 0; i < cars.size(); ++i) {
        auto &result = standings[i];
        result.score = cars[i].race().score;
        result.progress = cars[i].lapGateState();
        result.flags0 = cars[i].motionState().speed.flags0;
        if (entries[i].ownership.favorite)
            result.flags0 |= 0x100;
    }
    updateOriginalStandings(standings, raceLaps, local);
}
bool RaceField::step(const TrackQueries &world, DrivingInput input, double dt,
                     const std::vector<Vec3> &cameras) {
    if (!initialized || !failure.empty())
        return false;
    if (!std::isfinite(dt) || dt <= 0 || dt > .05)
        throw std::invalid_argument("Invalid race simulation step");
    flames->beginStep(dt);
    refreshStandings();
    for (size_t i = 0; i < cars.size(); ++i) {
        if (driven(int(i)) && cars[i].unsupportedSurface) {
            failure = "Racer " + std::to_string(i + 1) + " reached an unsupported track surface";
            return false;
        }
    }
    for (int slot : spawn.order) {
        auto &car = cars[slot];
        if (!driven(slot)) {
            previous[slot] = currentPose(car);
            car.followRemote(world, remoteStates[size_t(slot)], raceLaps, cameras, dt,
                             cars[size_t(local)].race().clock.running());
            continue;
        }
        car.checkAiStallRecovery(dt);
        if ((slot != local || car.race().finished()) && car.needsReset && !car.beginRecovery(world)) {
            failure = "Could not recover racer " + std::to_string(slot + 1);
            return false;
        }
        car.setSimulationViews(cameras);
        // Capture after recovery/near transition to avoid interpolating a teleport.
        previous[slot] = currentPose(car);
    }
    // Retail proximity lookup walks object storage, which is shuffled at spawn.
    // All F0 controls see the same positions, before any F1 movement occurs.
    for (size_t object = 0; object < spawn.order.size(); ++object) {
        int slot = spawn.order[object];
        peers[object] = {cars[slot].position, cars[slot].motionState().speed.flags0, false};
    }
    for (size_t object = 0; object < spawn.order.size(); ++object) {
        int slot = spawn.order[object];
        auto &car = cars[slot];
        if (!driven(slot))
            continue;
        if (slot == local && !car.race().finished())
            car.prepareStep(input, dt, &random);
        else {
            AiDrivingInput ai;
            const auto &result = standings[slot];
            ai.pacing.flags0 = result.flags0;
            ai.pacing.rank = result.rank;
            ai.pacing.gapToPacer = result.gapToPacer;
            ai.pacing.gapToLocal1 = result.gapToLocal1;
            ai.pacing.gapToLocal2 = result.gapToLocal2;
            ai.pacing.trackLength = route->progress.length;
            ai.pacing.level = settings.level;
            ai.pacing.spread = settings.spread;
            ai.trackScript = settings.script;
            ai.nearbyPods = &peers;
            ai.self = int(object);
            car.prepareAutopilotStep(ai, dt, &random);
        }
    }
    for (int slot : spawn.order)
        if (driven(slot))
            cars[slot].advanceMovement(world);
    for (size_t object = 0; object < spawn.order.size(); ++object) {
        if (!driven(spawn.order[object]))
            continue;
        cars[spawn.order[object]].finishStep(world, &random, [&] {
            // Earlier F2 calls may have changed either member of this pair.
            for (size_t i = 0; i < spawn.order.size(); ++i)
                contacts[i] = cars[spawn.order[i]].podContactState();
            auto events = resolveOriginalPodCollision(contacts, unsigned(object), dt);
            // Every machine works out the bump for its own pod only.
            for (size_t i = 0; i < spawn.order.size(); ++i)
                if (driven(spawn.order[i]))
                    cars[spawn.order[i]].setPodContactGeometry(contacts[i]);
            for (const auto &event : events)
                if (driven(spawn.order[event.slot]))
                    cars[spawn.order[event.slot]].applyPodImpact(event.maximumSpeed, event.force, random);
        });
    }
    // Results are current for the HUD; pacing used one pre-step standings snapshot.
    refreshStandings();
    if (!cars.empty() && cars[local < 0 ? 0 : size_t(local)].race().clock.running()) {
        for (size_t slot = 0; slot < cars.size(); ++slot) {
            const auto &motion = cars[slot].motionState();
            speechRacers[slot] = {int16_t(standings[slot].rank), int(entries[slot].pilot),
                                  motion.speed.flags0, motion.speed.flags1, motion.lodDistance};
        }
        updateOriginalOvertakeSpeech(
            speechRacers, previousSpeechRanks, false, random,
            [&](size_t slot, const std::array<int, 5> &candidates, OriginalRandom &rng) {
                cars[slot].requestRaceSpeech(candidates, rng);
            });
    }
    updateFlameEffects(dt);
    return true;
}
void RaceField::updateFlameEffects(double dt) {
    bool any=false;
    for(int slot:spawn.order){cars[slot].advanceFlamePose(dt);any|=flames->alive(unsigned(slot),cars[slot].recoveryEvents);}
    if(!any)return;
    std::vector<FlameQueryObject> objects;objects.reserve(spawn.order.size());
    for(int slot:spawn.order)objects.push_back({cars[slot].position,false});
    for(int slot:spawn.order) {
        auto &source=cars[slot];auto input=source.flameInput();
        if(!flames->sample(unsigned(slot),source.recoveryEvents,input))continue;
        const auto geometry=updateOriginalFlameAttack(input,{},random);
        if(!geometry.attached)continue;
        const auto selected=selectOriginalFlameTargets(objects,geometry.queryPosition);
        std::vector<FlameAttackTarget> targets;targets.reserve(selected.count);
        for(unsigned i=0;i<selected.count;++i) {
            const auto targetSlot=spawn.order[selected.indices[i]];const auto &target=cars[targetSlot];
            targets.push_back({targetSlot==slot,target.motion.speed.flags0,target.motion.speed.flags1,target.forward});
        }
        const auto result=updateOriginalFlameAttack(input,targets,random);
        auto attachment=result;attachment.cancel=false;
        if(!flames->apply(unsigned(slot),source.recoveryEvents,attachment))continue;
        for(unsigned i=0;i<selected.count;++i)if(result.ignitedParts[i]>=0)
            cars[spawn.order[selected.indices[i]]].heat.engineStatus.at(unsigned(result.ignitedParts[i]))|=8;
        if(result.cancel)flames->expire(unsigned(slot),source.recoveryEvents);
    }
}
void RaceField::presentFlames(float blend,int detailedSlot,const Mat4 *engine) {
    if(!initialized)return;
    for(int slot:spawn.order) {
        const auto sample=pose(unsigned(slot),blend);
        const auto right=normalize(cross(sample.forward,sample.up));
        Mat4 body;const Vec3 axes[]{right,sample.forward,sample.up,sample.position};
        for(unsigned i=0;i<4;++i){body.m[i*4]=axes[i].x;body.m[i*4+1]=axes[i].y;body.m[i*4+2]=axes[i].z;}
        cars[slot].presentFlame(body,slot==detailedSlot?engine:nullptr);
    }
}
RacerPose RaceField::pose(size_t slot, float blend) const {
    if (!initialized || !std::isfinite(blend))
        throw std::logic_error("Race pose unavailable");
    blend = std::clamp(blend, 0.f, 1.f);
    const auto &a = previous.at(slot);
    const auto &b = cars.at(slot);
    Vec3 forward = normalize(a.forward * (1 - blend) + b.forward * blend);
    Vec3 up = normalize(a.up * (1 - blend) + b.up * blend);
    Vec3 right = normalize(cross(forward, up));
    return {a.position * (1 - blend) + b.position * blend, forward, normalize(cross(right, forward))};
}
void RaceField::takeOver(size_t slot) {
    if (!remote.at(slot))
        return;
    remote[slot] = 0;
    remoteStates[slot].reset();
    cars[slot].driveByComputer();
}
bool RaceField::allFinished() const {
    return initialized &&
           std::all_of(cars.begin(), cars.end(), [](const auto &car) { return car.race().finished(); });
}
FinalRaceResults RaceField::finishedResults(bool tournament) const {
    if(!initialized||!failure.empty())throw std::logic_error("Race results unavailable");
    return makeOriginalRaceResults(standings,raceLaps,local,tournament);
}
} // namespace rq
