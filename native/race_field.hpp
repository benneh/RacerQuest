// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "career.hpp"
#include "race_setup.hpp"
#include "race_speech.hpp"
#include "standings.hpp"
#include "vehicle.hpp"
#include <optional>
namespace rq {
struct RaceSessionOptions {
    int laps=TimedRace::laps,racers=12,difficulty=0;
    std::vector<unsigned> networkPilots; // a LAN race when not empty
    int networkSlot=-1;
    RaceSessionOptions()=default;
    RaceSessionOptions(int lapCount,int racerCount,int aiDifficulty):laps(lapCount),racers(racerCount),difficulty(aiDifficulty) {}
    bool operator==(const RaceSessionOptions &other) const {
        return laps==other.laps&&racers==other.racers&&difficulty==other.difficulty&&
            networkPilots==other.networkPilots&&networkSlot==other.networkSlot;
    }
    bool operator!=(const RaceSessionOptions &other) const {return !(*this==other);}
};
struct RaceFieldConfig {
    unsigned pilot = 0;
    int count = 12, rosterMode = 0, difficulty = 0;
    uint32_t seed = 0x2750250;
    bool demoPacing = false;
    std::optional<CareerProfile> career;
    int laps = TimedRace::laps;
    // LAN races: everyone's pilot in player order, and which of them is this machine's.
    std::vector<unsigned> networkPilots;
    int networkSlot = -1;
};
struct RacerPose {
    Vec3 position, forward, up;
};
// A pod simulated on another machine, as its latest message described it.
struct RemotePod {
    Vec3 position, forward, up;
    float speed = 0, lapProgress = 0, lapProgressMax = 0, lapTime = 0, totalTime = 0;
    int completedLaps = 0;
    uint32_t flags0 = 0, flags1 = 0;
    double age = 0; // seconds since the message arrived
    bool finished = false;
};
// Owns a fixed roster and its physical race. No GPU or headset calls: the same
// session runs in the VR app and in the complete-lap integration tests.
class RaceField {
    friend struct FlameIntegrationTest;
    std::shared_ptr<const TrackRoute> route;
    std::vector<RosterEntry> entries;
    std::vector<PodStats> baseStats;
    std::vector<PodVisualOffsets> visualOffsets;
    std::vector<PracticeVehicle> cars;
    std::vector<StandingRacer> standings;
    std::vector<ProximityPod> peers;
    std::vector<PodCollisionState> contacts;
    std::vector<RacerPose> previous;
    std::vector<OvertakeSpeechRacer> speechRacers;
    std::array<int16_t, 20> previousSpeechRanks{};
    SpawnOrder spawn;
    TrackAiSettings settings;
    OriginalRandom afterRoster, random;
    std::shared_ptr<FlameRuntime> flames=std::make_shared<FlameRuntime>();
    int local = -1;
    unsigned courseFavorite = 0;
    int raceLaps = TimedRace::laps;
    bool initialized = false;
    std::string failure;
    std::vector<char> remote; // 1 while another machine simulates the pod
    std::vector<std::optional<RemotePod>> remoteStates;
    bool driven(int slot) const { return !remote[size_t(slot)]; }
    void refreshStandings();
    void updateFlameEffects(double dt);

  public:
    bool setFlamePool(SmokePool &pool){return flames->usePool(pool);}
    void resetFlames(){flames->reset();}
    void setFlameMotion(size_t slot,const PlayerPodMotion &motion){cars.at(slot).setFlameMotion(motion);}
    void presentFlames(float blend,int detailedSlot=-1,const Mat4 *engine=nullptr);
    RaceField(const std::string &executable, std::shared_ptr<const TrackRoute> route, CourseRaceInfo course,
              RaceFieldConfig config = {});
    bool reset(const TrackQueries &world, float savedBestLap = 3000);
    bool ready() const noexcept { return initialized; }
    OriginalRandom &raceRandom() {
        return random;
    }
    // Local recovery is explicitly initiated by the presentation after fade-out.
    // AI recovery has no camera transition and can start here immediately.
    // No views selects the original no-camera (-1), all-detailed diagnostic path.
    bool step(const TrackQueries &world, DrivingInput input, double dt,
              const std::vector<Vec3> &cameras = {});
    const std::string &error() const {
        return failure;
    }
    int localIndex() const {
        return local;
    }
    bool isRemote(size_t slot) const { return remote.at(slot) != 0; }
    void setRemote(size_t slot, const RemotePod &pod) { if (remote.at(slot)) remoteStates[slot] = pod; }
    // The host finishes the race for somebody who left, with the computer driving.
    void takeOver(size_t slot);
    // At the start signal the pods may move, but no time counts until everyone is there.
    void holdClock(bool held) { for (auto &car : cars) car.holdClock(held); }
    unsigned favoritePilot() const { return courseFavorite; }
    int lapCount() const { return raceLaps; }
    size_t size() const {
        return cars.size();
    }
    const std::vector<RosterEntry> &roster() const {
        return entries;
    }
    const std::vector<StandingRacer> &results() const {
        return standings;
    }
    const SpawnOrder &spawnOrder() const {
        return spawn;
    }
    const PracticeVehicle &vehicle(size_t slot) const {
        return cars.at(slot);
    }
    VehicleSoundEvents takeSoundEvents(size_t slot) {
        return cars.at(slot).takeSoundEvents();
    }
    ExplosionSmokeEvents takeExplosionSmokeEvents(size_t slot) {
        return cars.at(slot).takeExplosionSmokeEvents();
    }
    ScrapeLightContact takeScrapeLight(size_t slot) { return cars.at(slot).takeScrapeLight(); }
    ScrapeLightContact takePodScrape(size_t slot) { return cars.at(slot).takePodScrape(); }
    void setSpeechHandler(size_t slot, PracticeVehicle::SpeechHandler handler) {
        cars.at(slot).setSpeechHandler(std::move(handler));
    }
    void setFireballHandler(size_t slot, PracticeVehicle::FireballHandler handler) {
        cars.at(slot).setFireballHandler(std::move(handler));
    }
    void setTrackFireHandler(size_t slot, PracticeVehicle::TrackFireHandler handler) {
        cars.at(slot).setTrackFireHandler(std::move(handler));
    }
    PracticeVehicle *localVehicle() {
        return local < 0 ? nullptr : &cars[local];
    }
    RacerPose pose(size_t slot, float blend) const;
    bool allFinished() const;
    FinalRaceResults finishedResults(bool tournament) const;
};
} // namespace rq
