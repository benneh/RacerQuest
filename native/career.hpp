// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "physics.hpp"
#include "race_rules.hpp"
#include <vector>
namespace rq {
struct CareerProfile {
    std::array<uint8_t, 80> original{}; // Preserve unknown fields when importing a PC profile.
    std::string name;
    uint8_t slot = 0, pilot = 0, completed = 0, pitDroids = 1;
    std::array<uint8_t, 3> tracks{{1, 1, 1}};
    std::array<uint16_t, 4> bestPlaces{};
    uint32_t pilots = 0x22e01;
    int32_t money = 400;
    std::array<uint8_t, 7> levels{};
    std::array<uint8_t, 7> health{{255, 255, 255, 255, 255, 255, 255}};
};
struct CareerRules {
    std::array<uint8_t, 4> counts{};
    std::array<unsigned, 28> trackIds{};
    struct Course {
        unsigned model, spline, favorite;
    };
    std::array<Course, 25> courses;
};
CareerRules readCareerRules(const std::string &executable);
// Retail hangar initialization (0x45ab50): fair, skilled, winner takes all.
std::array<int16_t, 4> careerPrizes(unsigned purse);
unsigned requiredCareerPlace(unsigned circuit, unsigned track);
bool careerTrackPlayable(const CareerProfile &, unsigned circuit, unsigned track);
bool careerPrizeAvailable(const CareerProfile &, unsigned circuit, unsigned track);
PodStats upgradedPodStats(const PodStats &, const CareerProfile &);
struct CareerUpgrade {
    unsigned id, category, level, requirement, model;
    int price;
    std::string name;
};
std::array<CareerUpgrade, 42> readCareerUpgrades(const std::string &executable);
struct UpgradeQuote {
    int tradeIn, price, balance;
    bool affordable;
};
UpgradeQuote quoteCareerUpgrade(int oldPrice, uint8_t oldHealth, int newPrice, uint8_t newHealth, int money);
void serviceCareerParts(CareerProfile &, float totalDamage, OriginalRandom &);
struct CareerOffer {
    unsigned item;
    uint8_t health = 255;
};
struct JunkyardSlot {
    int8_t category = -1;
    uint8_t level = 0, health = 0;
};
std::array<JunkyardSlot, 16> generateOriginalJunkyard(OriginalRandom &);
class CareerShop {
    std::array<CareerUpgrade, 42> catalog;
    std::vector<CareerOffer> stock;
    std::array<int8_t,16> sceneSlots{};

  public:
    CareerShop(const CareerProfile &, const std::array<CareerUpgrade, 42> &);
    static CareerShop junkyard(const CareerProfile &, const std::array<CareerUpgrade, 42> &,
                               OriginalRandom &);
    const std::vector<CareerOffer> &offers() const {
        return stock;
    }
    const std::array<int8_t,16> &locations() const {return sceneSlots;}
    unsigned firstLocationOffer() const;
    unsigned adjacentLocationOffer(unsigned offer,int direction) const;
    const CareerUpgrade &item(unsigned offer) const {
        return catalog.at(stock.at(offer).item);
    }
    UpgradeQuote quote(const CareerProfile &, unsigned offer) const;
    void buy(CareerProfile &, unsigned offer);
};
void buyCareerPitDroid(CareerProfile &);
struct CareerAward {
    int money = 0, unlockedPilot = -1;
    unsigned nextCircuit = 0, nextTrack = 0;
    bool qualified = false, serviceParts = false, allFirst = false;
};
// Caller commits once per completed race. Original parts wear/service is separate.
CareerAward awardCareerRace(CareerProfile &, const CareerRules &, unsigned circuit, unsigned track,
                            unsigned place, const std::array<int16_t, 4> &prizes);
struct CourseRecord {
    float seconds = 3599.99f;
    std::string name;
    unsigned pilot = 0;
    bool set() const {
        return std::isfinite(seconds) && seconds >= 0 && seconds < 3599.99f;
    }
};
struct RecordUpdate {
    bool race = false, lap = false;
};
struct CareerSave {
    static constexpr size_t imageSize = 0xfd4;
    std::array<uint8_t, imageSize> image{};
    static CareerSave fresh(const CareerRules &);
    static CareerSave decode(const std::vector<uint8_t> &file);
    std::vector<uint8_t> encode() const;
    CareerProfile profile(unsigned slot) const;
    void setProfile(const CareerProfile &);
    void mergeProgress(const CareerProfile &, bool allFirst);
    CourseRecord record(unsigned track, bool mirror, bool threeLaps) const;
    RecordUpdate recordRace(unsigned track, bool mirror, const RaceScore &, unsigned lapCount,
                            const std::string &name, unsigned pilot);
};
void writeCareerSave(const std::string &path, const CareerSave &);
CareerSave readCareerSave(const std::string &path);
CareerSave readOrCreateCareerSave(const std::string &path, const CareerRules &);
struct CareerRaceSelection {
    unsigned slot = 0, circuit = 0, track = 0, purse = 0;
    bool mirrored = false;
    uint64_t profileId = 0; // Zero retains legacy fixed-slot callers.
    bool tournament = true; // Entry mode; free play must never create a CareerRun.
};
// Snapshot the selected profile and course at the start, independent of menu edits.
// Finish can be called repeatedly; awards and random part service apply only once.
class CareerRun {
    CareerSave save;
    CareerRules rules;
    CareerRaceSelection selection;
    CareerAward award;
    bool completed = false;

  public:
    CareerRun(const CareerSave &, const CareerRules &, CareerRaceSelection);
    CareerProfile profile() const {
        return save.profile(selection.slot);
    }
    CareerRaceSelection raceSelection() const {
        return selection;
    }
    const CareerAward &finish(unsigned place, float damage, OriginalRandom &);
    const CareerSave &result() const;
};
} // namespace rq
