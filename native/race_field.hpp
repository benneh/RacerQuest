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
    bool operator==(const RaceSessionOptions &other) const {return laps==other.laps&&racers==other.racers&&difficulty==other.difficulty;}
    bool operator!=(const RaceSessionOptions &other) const {return !(*this==other);}
};
struct RaceFieldConfig {
    unsigned pilot = 0;
    int count = 12, rosterMode = 0, difficulty = 0;
    uint32_t seed = 0x2750250;
    bool demoPacing = false;
    std::optional<CareerProfile> career;
    int laps = TimedRace::laps;
};
struct RacerPose {
    Vec3 position, forward, up;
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
