// SPDX-License-Identifier: AGPL-3.0-or-later
#include "career.hpp"
#include "race_field.hpp"
#include "racer_data.hpp"
#include "tracks.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
using namespace rq;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        require(argc == 5, "career_tests executable fixture original-default-save scratch-save");
        const auto rules = readCareerRules(argv[1]);
        for (const auto &course : rules.courses) {
            require(std::any_of(std::begin(trackCatalog), std::end(trackCatalog),
                                [&](const auto &entry) {
                                    return course.model == entry.model && course.spline == entry.spline;
                                }),
                    "Career course has no loadable track");
        }
        const auto catalog = readCareerUpgrades(argv[1]);
        for (unsigned i = 0; i < catalog.size(); ++i)
            require(catalog[i].category == i / 6 && catalog[i].level == i % 6 && !catalog[i].name.empty(),
                    "Invalid original upgrade catalog");
        const auto fresh = CareerSave::fresh(rules);
        const auto original = Bytes::read(argv[3]).data;
        require(fresh.encode() == original, "New profile/save differs from original");
        require(CareerSave::decode(original).encode() == original, "Original save round trip changed bytes");
        auto records = fresh;
        RaceScore result;
        result.completedLaps = 3;
        result.flags = 2;
        result.totalTime = 90;
        result.lapTimes = {31, 29, 30, 0, 0};
        auto recordsChanged = records.recordRace(0, false, result, 3, "First pilot", 0);
        require(recordsChanged.race && recordsChanged.lap && records.record(0, false, true).seconds == 90 &&
                    records.record(0, false, false).seconds == 29 && !records.record(0, true, true).set(),
                "Record time or normal/mirror isolation incorrect");
        const auto beforeTie = records.encode();
        recordsChanged = records.recordRace(0, false, result, 3, "Another pilot", 1);
        require(!recordsChanged.race && !recordsChanged.lap && records.encode() == beforeTie,
                "Tied records replaced their holder");
        result.totalTime = 89;
        result.lapTimes = {31, 30, 28, 0, 0};
        recordsChanged = records.recordRace(0, false, result, 3, std::string(32, 'B'), 1);
        require(recordsChanged.race && recordsChanged.lap &&
                    records.record(0, false, false).name.size() == 32 &&
                    records.record(0, false, false).pilot == 1,
                "Record holder update failed");
        result.completedLaps = 2;
        result.totalTime = 1;
        require(!records.recordRace(0, false, result, 3, "Incomplete", 2).race,
                "Incomplete race set a total-time record");
        result.completedLaps = 3;
        result.totalTime = INFINITY;
        result.lapTimes = {-1, INFINITY, NAN, 0, 0};
        recordsChanged = records.recordRace(1, false, result, 3, "Invalid", 2);
        require(!recordsChanged.race && !recordsChanged.lap, "Invalid time set a record");
        result.totalTime = 40;
        result.lapTimes = {20, 20, 0, 0, 0};
        result.completedLaps = 2;
        recordsChanged = records.recordRace(0, true, result, 2, "Mirror", 3);
        require(!recordsChanged.race && recordsChanged.lap && records.record(0, true, false).seconds == 20,
                "Non-three-lap race set total record or lost single lap");
        const auto restoredRecords = CareerSave::decode(records.encode());
        require(restoredRecords.record(0, false, true).seconds == 89 &&
                    restoredRecords.record(0, true, false).name == "Mirror",
                "Records did not survive save round trip");
        require(restoredRecords.profile(0).money == 400, "Records modified career balance");
        std::cout
            << "PASS persistent records, holders, ties, incomplete/invalid times and mirror isolation\n";
        std::ifstream in(argv[2]);
        char kind;
        unsigned upgrades = 0, gates = 0, services = 0, quotes = 0, stocks = 0, junkyards = 0;
        float maxError = 0;
        while (in >> kind) {
            if (kind == 'U') {
                float values[15];
                for (auto &v : values)
                    in >> v;
                PodStats base;
                std::memcpy(&base, values, sizeof(base));
                CareerProfile p;
                unsigned n;
                for (auto &v : p.levels) {
                    in >> n;
                    v = uint8_t(n);
                }
                for (auto &v : p.health) {
                    in >> n;
                    v = uint8_t(n);
                }
                const auto stats = upgradedPodStats(base, p);
                std::memcpy(values, &stats, sizeof(stats));
                for (float actual : values) {
                    float expected;
                    in >> expected;
                    float error = std::abs(actual - expected);
                    maxError = std::max(maxError, error);
                    require(std::isfinite(actual) && error < .0001f, "Upgrade calculation mismatch");
                }
                ++upgrades;
            } else if (kind == 'T') {
                unsigned c, t, mask, beat, required, prize;
                in >> c >> t >> mask >> beat >> required >> prize;
                CareerProfile p;
                (c == 3 ? p.completed : p.tracks[c]) = uint8_t(mask);
                p.bestPlaces[c] = uint16_t(beat << (t * 2));
                require(requiredCareerPlace(c, t) == required && careerPrizeAvailable(p, c, t) == bool(prize),
                        "Career eligibility mismatch");
                ++gates;
            } else if (kind == 'J') {
                OriginalRandom rng;
                in >> rng.state;
                const auto seed = rng.state;
                const auto generated = generateOriginalJunkyard(rng);
                for (const auto &slot : generated) {
                    int category;
                    unsigned level, health;
                    in >> category >> level >> health;
                    require(slot.category == category && slot.level == level && slot.health == health,
                            "Junkyard generation differs from original");
                }
                unsigned expectedSeed;
                in >> expectedSeed;
                require(rng.state == expectedSeed, "Junkyard RNG consumption differs from original");
                rng.state = seed;
                const auto shop = CareerShop::junkyard(fresh.profile(0), catalog, rng);
                require(shop.offers().size() == 7, "Junkyard must offer all seven part categories");
                for (const auto &offer : shop.offers()) {
                    unsigned item, health;
                    in >> item >> health;
                    require(offer.item == item && offer.health == health,
                            "Junkyard shop rows differ from original");
                }
                ++junkyards;
            } else if (kind == 'S') {
                CareerProfile p;
                unsigned n;
                for (auto &v : p.tracks) {
                    in >> n;
                    v = uint8_t(n);
                }
                in >> n;
                p.completed = uint8_t(n);
                for (auto &v : p.levels) {
                    in >> n;
                    v = uint8_t(n);
                }
                CareerShop shop(p, catalog);
                in >> n;
                require(shop.offers().size() == n, "Shop stock count differs from original");
                for (const auto &entry : shop.offers()) {
                    in >> n;
                    require(entry.item == n, "Shop unlock/order differs from original");
                }
                ++stocks;
            } else if (kind == 'W') {
                CareerProfile p;
                unsigned n, expectedSeed;
                for (auto &v : p.levels) {
                    in >> n;
                    v = uint8_t(n);
                }
                for (auto &v : p.health) {
                    in >> n;
                    v = uint8_t(n);
                }
                float damage;
                OriginalRandom random;
                in >> n >> damage >> random.state;
                p.pitDroids = uint8_t(n);
                serviceCareerParts(p, damage, random);
                for (auto v : p.health) {
                    in >> n;
                    require(v == n, "Part wear/service differs from original");
                }
                in >> expectedSeed;
                require(random.state == expectedSeed, "Part service RNG differs from original");
                ++services;
            } else if (kind == 'P') {
                int oldPrice, oldHealth, newPrice, newHealth, money, oldQuote, newQuote, unavailable;
                in >> oldPrice >> oldHealth >> newPrice >> newHealth >> money >> oldQuote >> newQuote >>
                    unavailable;
                auto q =
                    quoteCareerUpgrade(oldPrice, uint8_t(oldHealth), newPrice, uint8_t(newHealth), money);
                require(q.tradeIn == oldQuote && q.price == newQuote && q.affordable == !unavailable &&
                            q.balance == money + oldQuote - newQuote,
                        "Shop quote differs from original");
                ++quotes;
            } else
                throw std::runtime_error("Unknown career fixture record");
            require(bool(in), "Truncated career fixture");
        }
        require(upgrades == 552 && gates == 800 && services == 64 && quotes == 84 && stocks == 8 &&
                    junkyards == 16,
                "Missing career comparison cases");
        // Fourth place advances ordinary tracks; final/invitational courses require third.
        CareerProfile p;
        const std::array<int16_t, 4> prizes{{2000, 1000, 500, 250}};
        auto award = awardCareerRace(p, rules, 0, 0, 4, prizes);
        require(award.qualified && award.money == 250 && p.tracks[0] == 3 && p.bestPlaces[0] == 0,
                "Fourth-place advancement failed");
        award = awardCareerRace(p, rules, 0, 0, 1, prizes);
        require(award.money == 0 && p.bestPlaces[0] == 3, "Replay incorrectly paid again");
        for (unsigned c = 0; c < 3; ++c)
            for (unsigned t = 0; t < 7; ++t) {
                require(careerTrackPlayable(p, c, t), "Sequential tournament locked unexpectedly");
                if (t == 6) {
                    auto failed = awardCareerRace(p, rules, c, t, 4, prizes);
                    require(!failed.qualified, "Fourth place passed finale");
                }
                award = awardCareerRace(p, rules, c, t, 1, prizes);
            }
        require(p.completed == 15 && award.nextCircuit == 3 && award.nextTrack == 3,
                "Invitational unlocks incorrect");
        for (unsigned t = 0; t < 4; ++t)
            award = awardCareerRace(p, rules, 3, t, 1, prizes);
        require(award.allFirst && p.bestPlaces[3] == 255, "All-first completion missing");
        auto save = fresh;
        p.name = "Quest pilot";
        save.mergeProgress(p, award.allFirst);
        save.image[0xfc8] = 91; // Unknown save fields survive read/write.
        writeCareerSave(argv[4], save);
        auto loaded = readCareerSave(argv[4]);
        require(loaded.encode() == save.encode(), "Save commit round trip failed");
        p.money += 10;
        loaded.setProfile(p);
        writeCareerSave(argv[4], loaded);
        require(readCareerSave(argv[4]).profile(0).money == p.money, "Save replacement failed");
        auto corrupt = loaded.encode();
        corrupt[300] ^= 1;
        bool rejected = false;
        try {
            CareerSave::decode(corrupt);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected, "Corrupt save accepted");
        corrupt.pop_back();
        rejected = false;
        try {
            CareerSave::decode(corrupt);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected, "Truncated save accepted");
        // A finish snapshot is isolated from menu/profile edits and retries cannot double-pay.
        auto runSave = fresh;
        auto runProfile = runSave.profile(2);
        runProfile.levels.fill(5);
        runProfile.pitDroids = 0;
        runSave.setProfile(runProfile);
        CareerRun run(runSave, rules, {2, 0, 0, 2});
        OriginalRandom rng;
        const auto firstAward = run.finish(1, 6, rng);
        const auto firstImage = run.result().encode();
        const auto firstSeed = rng.state;
        require(firstAward.money == 2200 && run.result().profile(2).money == 2600 &&
                    run.result().profile(0).money == 400,
                "Career result hit the wrong profile or purse");
        run.finish(1, 6, rng);
        require(run.result().encode() == firstImage && rng.state == firstSeed,
                "Repeated finish applied twice");
        writeCareerSave(argv[4], run.result());
        auto resumed = readOrCreateCareerSave(argv[4], rules);
        require(resumed.encode() == firstImage, "Resume lost tournament results");
        rejected = false;
        try {
            writeCareerSave(std::string(argv[4]) + "/missing/save.dat", fresh);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected && readCareerSave(argv[4]).encode() == firstImage,
                "Failed save damaged prior career");
        {
            auto damaged = firstImage;
            damaged[100] ^= 1;
            std::ofstream bad(argv[4], std::ios::binary | std::ios::trunc);
            bad.write(reinterpret_cast<const char *>(damaged.data()), damaged.size());
        }
        rejected = false;
        try {
            readOrCreateCareerSave(argv[4], rules);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected, "Existing corrupt save was silently replaced by a fresh profile");
        writeCareerSave(argv[4], resumed);
        CareerRun replay(resumed, rules, {2, 0, 0, 2});
        require(replay.finish(1, 6, rng).money == 0 && rng.state == firstSeed,
                "Replay paid or serviced again");
        CareerRun lost(fresh, rules, {0, 0, 0, 0});
        require(!lost.finish(12, 6, rng).qualified && lost.result().profile(0).tracks[0] == 1,
                "Losing advanced tournament");
        rejected = false;
        try {
            CareerRun locked(fresh, rules, {0, 0, 1, 0});
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected, "Locked tournament course started");
        auto shopper = fresh.profile(0);
        CareerShop shop(shopper, catalog);
        require(shop.offers().size() == 7, "Initial shop should offer seven first upgrades");
        const auto bought = shop.item(0);
        shopper.health[bought.category] = 117;
        const auto wornQuote = shop.quote(shopper, 0);
        shop.buy(shopper, 0);
        require(shopper.money == wornQuote.balance && shopper.levels[bought.category] == bought.level &&
                    shopper.health[bought.category] == 255 && shop.offers()[0].health == 117,
                "Shop trade lost old-part wear or new-part stats");
        shop.buy(shopper, 0);
        require(shopper.money == 400 && shopper.levels[bought.category] == 0 &&
                    shopper.health[bought.category] == 117,
                "Buy-back did not restore original worn part");
        shopper.money = 0;
        const auto unchanged = shopper;
        rejected = false;
        try {
            shop.buy(shopper, 0);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected && shopper.money == unchanged.money && shopper.levels == unchanged.levels,
                "Unaffordable purchase changed profile");
        shopper.money = 3000;
        for (unsigned n = 0; n < 3; ++n)
            buyCareerPitDroid(shopper);
        require(shopper.money == 0 && shopper.pitDroids == 4, "Pit droid purchase cost/count incorrect");
        rejected = false;
        shopper.money = 1000;
        try {
            buyCareerPitDroid(shopper);
        } catch (const std::exception &) {
            rejected = true;
        }
        require(rejected && shopper.money == 1000, "Fifth pit droid purchased");
        std::cout << "PASS shop trade/buy-back, affordability and pit droids\n";
        // The actual race field consumes the profile, including when resetting its cars.
        const std::string exe = argv[1];
        auto track = loadTrack(exe.substr(0, exe.find_last_of("/\\")), 115, 74);
        CollisionWorld geometry(std::move(track.collision));
        auto route = std::make_shared<TrackRoute>(track.route, geometry);
        RaceFieldConfig config;
        config.pilot = runProfile.pilot;
        config.career = runProfile;
        RaceField field(exe, route, readCourseRaceInfo(exe, 115, 74), config);
        const auto upgraded = upgradedPodStats(readPodStats(exe, config.pilot), runProfile);
        for (unsigned restart = 0; restart < 2; ++restart) {
            require(field.reset(TrackQueries(geometry)), "Career race grid failed");
            require(field.localVehicle() && field.localVehicle()->maximumSpeed() == upgraded.maxSpeed,
                    "Race reset lost career upgrades");
        }
        std::cout << "PASS " << upgrades << " original upgrades, " << gates << " eligibility cases, "
                  << services << " part services, " << quotes << " shop quotes, " << stocks
                  << " original shop inventories, " << junkyards
                  << " original junkyards, 42 catalog entries, exact default save/CRC, full "
                     "progression and save "
                     "replacement; max "
                     "stat error="
                  << maxError << '\n';
        std::cout << "PASS tournament finish/retry/resume/replay, locked course, all course mappings and "
                     "upgraded race resets\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
