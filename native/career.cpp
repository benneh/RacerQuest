// SPDX-License-Identifier: AGPL-3.0-or-later
// Retail profile layout, tournament results (0x439ce0), upgrades (0x449d00), save CRC.
#include "career.hpp"
#include "racer_data.hpp"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#pragma clang fp contract(off)
namespace rq {
namespace {
uint32_t get(const uint8_t *p, unsigned n) {
    uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i)
        v |= uint32_t(p[i]) << (i * 8);
    return v;
}
void put(uint8_t *p, uint32_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        p[i] = uint8_t(v >> (i * 8));
}
uint32_t checksum(const uint8_t *p, size_t n) {
    uint32_t crc = 0xffffffff;
    while (n--) {
        crc ^= uint32_t(*p++) << 24;
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc << 1) ^ ((crc & 0x80000000) ? 0x04c11db7 : 0);
    }
    return ~crc;
}
void courseIndex(unsigned c, unsigned t) {
    if (c >= 4 || t >= (c == 3 ? 4u : 7u))
        throw std::runtime_error("Invalid career course");
}
void validProfile(const CareerProfile &p) {
    if (p.slot >= 4 || p.pilot >= 23 || p.name.size() > 32 || p.money < 0)
        throw std::runtime_error("Invalid career profile");
    for (auto level : p.levels)
        if (level > 5)
            throw std::runtime_error("Invalid upgrade level");
}
} // namespace
unsigned requiredCareerPlace(unsigned c, unsigned t) {
    courseIndex(c, t);
    return c > 2 || t > 5 ? 3 : 4;
}
std::array<int16_t, 4> careerPrizes(unsigned purse) {
    constexpr std::array<std::array<int16_t, 4>, 3> prizes{
        {{800, 700, 600, 100}, {1200, 600, 300, 100}, {2200, 0, 0, 0}}};
    return prizes.at(purse);
}
bool careerTrackPlayable(const CareerProfile &p, unsigned c, unsigned t) {
    courseIndex(c, t);
    return ((c == 3 ? p.completed : p.tracks[c]) & (1u << t)) != 0;
}
bool careerPrizeAvailable(const CareerProfile &p, unsigned c, unsigned t) {
    const unsigned required = requiredCareerPlace(c, t), beat = (p.bestPlaces[c] >> (t * 2)) & 3;
    bool next = ((c == 3 ? p.completed : p.tracks[c]) & (1u << (t + 1))) != 0;
    return !((required > 3 || beat != 0) && (c > 2 || next));
}
PodStats upgradedPodStats(const PodStats &base, const CareerProfile &p) {
    validProfile(p);
    PodStats out = base;
    constexpr float add[7][5] = {{.05f, .1f, .15f, .2f, .25f},
                                 {116, 232, 348, 464, 578},
                                 {.14f, .28f, .42f, .56f, .7f},
                                 {40, 80, 120, 160, 200},
                                 {.07999998f, .17f, .26f, .35f, .44f},
                                 {1.6f, 3.2f, 4.8f, 6.4f, 8},
                                 {.1f, .2f, .3f, .4f, .45f}};
    constexpr float factor[2][5] = {{.86f, .72f, .58f, .44f, .3f}, {.92f, .83f, .74f, .65f, .56f}};
    constexpr float low[] = {.01f, 50, .1f, 450, 1, 1, 0}, high[] = {1, 1000, 5, 650, 1000, 20, 1};
    float *fields[] = {&out.antiSkid,    &out.turnResponse, &out.acceleration, &out.maxSpeed,
                       &out.airBrakeInv, &out.coolRate,     &out.repairRate};
    for (unsigned c = 0; c < 7; ++c)
        if (p.levels[c]) {
            const unsigned level = p.levels[c] - 1;
            const float health = float(double(p.health[c]) * double(0.003921568859368563f));
            const double result =
                (c == 2 || c == 4)
                    ? ((1. - health) * add[c][level] + factor[c == 2 ? 0 : 1][level]) * (*fields[c])
                    : double(health) * add[c][level] + (*fields[c]);
            *fields[c] = std::clamp(float(result), low[c], high[c]);
        }
    return out;
}
UpgradeQuote quoteCareerUpgrade(int oldPrice, uint8_t oldHealth, int newPrice, uint8_t newHealth, int money) {
    if (oldPrice < 0 || newPrice < 0 || oldPrice > 1000000 || newPrice > 1000000 || money < 0)
        throw std::runtime_error("Invalid upgrade quote");
    auto price = [](int base, uint8_t health) {
        return 1 - int(double(base * int(health)) * double(-0.003921568393707275f));
    };
    const int old = price(oldPrice, oldHealth), next = price(newPrice, newHealth);
    const int64_t balance = int64_t(money) + old - next;
    if (balance > std::numeric_limits<int>::max())
        throw std::runtime_error("Upgrade balance overflow");
    return {old, next, int(balance), balance >= 0};
}
void serviceCareerParts(CareerProfile &p, float damage, OriginalRandom &random) {
    validProfile(p);
    if (!std::isfinite(damage) || damage < 0)
        throw std::runtime_error("Invalid race damage");
    if (std::none_of(p.levels.begin(), p.levels.end(), [](auto v) { return v != 0; }))
        return;
    int wear = int(std::min(double(damage) * 255., 1530.));
    auto chunk = [&]() { return 25 - int(double(random.next()) * 4.656612873077393e-10 * -52.); };
    auto part = [&]() { return unsigned(double(random.next()) * 4.656612873077393e-10 * 7.); };
    for (int amount = chunk(); amount <= wear; amount = chunk()) {
        unsigned c = part();
        if (p.levels[c])
            p.health[c] = uint8_t(std::max(0, int(p.health[c]) - amount));
        wear -= amount;
    }
    unsigned missing = 0;
    for (unsigned c = 0; c < 7; ++c) {
        if (!p.levels[c])
            p.health[c] = 255;
        missing += 255 - p.health[c];
    }
    int budget = int(p.pitDroids) * 255;
    if (missing <= unsigned(budget)) {
        p.health.fill(255);
        return;
    }
    unsigned iterations = 0;
    for (int amount = chunk(); amount <= budget; amount = chunk()) {
        if (++iterations > 100000)
            throw std::runtime_error("Pit droid service iteration limit");
        unsigned c = part();
        if (p.health[c] == 255)
            continue;
        int spent = amount;
        if (255 - p.health[c] < amount) {
            // Retail deducts the wrapped remainder in this saturation branch.
            spent = uint8_t(amount + p.health[c] + 1);
            p.health[c] = 255;
        } else
            p.health[c] = uint8_t(p.health[c] + amount);
        budget -= spent;
    }
}
std::array<JunkyardSlot, 16> generateOriginalJunkyard(OriginalRandom &random) {
    std::array<JunkyardSlot, 16> stock;
    // 0x45cd50 initializes sixteen scene locations, then assigns seven categories.
    constexpr double unit = 4.656612873077393e-10;
    for (auto &slot : stock) {
        slot.level = uint8_t(1 - int(double(random.next()) * unit * -5.));
        slot.health = uint8_t(102 - int(double(random.next()) * unit * -129.));
    }
    for (unsigned category = 0; category < 7; ++category) {
        unsigned index;
        do {
            index = unsigned(double(random.next()) * unit * 16.);
        } while (stock[index].category != -1);
        stock[index].category = int8_t(category);
    }
    return stock;
}
CareerShop CareerShop::junkyard(const CareerProfile &p, const std::array<CareerUpgrade, 42> &items,
                                OriginalRandom &random) {
    CareerShop shop(p, items);
    shop.stock.clear();
    const auto generated = generateOriginalJunkyard(random);
    for(unsigned i=0;i<generated.size();++i)shop.sceneSlots[i]=generated[i].category;
    // Retail 0x43e840 uses the first seven data rows for part level/health.
    // The sixteen category markers select scene positions, not inventory data rows.
    for (unsigned category = 0; category < 7; ++category)
        shop.stock.push_back({category * 6 + generated[category].level, generated[category].health});
    return shop;
}
CareerShop::CareerShop(const CareerProfile &p, const std::array<CareerUpgrade, 42> &items) : catalog(items) {
    validProfile(p);
    unsigned unlocked = 0;
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned t = 0; t < (c == 3 ? 4u : 7u); ++t)
            unlocked += careerTrackPlayable(p, c, t);
    const int progress = int(unlocked) - 3; // Retail 0x43e840: exclude the three initial courses.
    for (unsigned i = 0; i < catalog.size(); ++i) {
        const auto &part = catalog[i];
        if (part.category >= 7 || part.level > 5)
            throw std::runtime_error("Invalid shop catalog");
        if (part.level != p.levels[part.category] && int(part.requirement) <= progress)
            stock.push_back({i, 255});
    }
}
UpgradeQuote CareerShop::quote(const CareerProfile &p, unsigned offer) const {
    validProfile(p);
    const auto &part = item(offer);
    const unsigned category = part.category;
    return quoteCareerUpgrade(catalog.at(category * 6 + p.levels[category]).price, p.health[category],
                              part.price, stock.at(offer).health, p.money);
}
unsigned CareerShop::firstLocationOffer() const {
    for(auto category:sceneSlots)if(category>=0)return unsigned(category);
    throw std::runtime_error("Empty junkyard locations");
}
unsigned CareerShop::adjacentLocationOffer(unsigned offer,int direction) const {
    const auto it=std::find(sceneSlots.begin(),sceneSlots.end(),int8_t(offer));
    if(it==sceneSlots.end())throw std::runtime_error("Missing junkyard offer location");
    int index=int(it-sceneSlots.begin());
    for(unsigned i=0;i<16;++i) {
        index=(index+(direction<0?15:1))%16;
        if(sceneSlots[index]>=0)return unsigned(sceneSlots[index]);
    }
    throw std::runtime_error("Empty junkyard locations");
}
void CareerShop::buy(CareerProfile &p, unsigned offer) {
    const auto value = quote(p, offer);
    if (!value.affordable)
        throw std::runtime_error("Not enough Truguts");
    const auto part = item(offer);
    auto &entry = stock.at(offer);
    const CareerOffer old{part.category * 6 + p.levels[part.category], p.health[part.category]};
    p.money = value.balance;
    p.levels[part.category] = uint8_t(part.level);
    p.health[part.category] = entry.health;
    entry = old; // The traded part remains in this shop visit with its actual wear.
}
void buyCareerPitDroid(CareerProfile &p) {
    validProfile(p);
    if (p.pitDroids >= 4)
        throw std::runtime_error("All four pit droids owned");
    if (p.money < 1000)
        throw std::runtime_error("Not enough Truguts");
    p.money -= 1000;
    ++p.pitDroids;
}
CareerAward awardCareerRace(CareerProfile &p, const CareerRules &rules, unsigned c, unsigned t,
                            unsigned place, const std::array<int16_t, 4> &prizes) {
    validProfile(p);
    courseIndex(c, t);
    if (!place || place > 12 || !careerTrackPlayable(p, c, t))
        throw std::runtime_error("Invalid career finish");
    CareerAward result;
    result.nextCircuit = c;
    result.nextTrack = t;
    const unsigned id = rules.trackIds[c * 7 + t];
    if (id >= 25)
        throw std::runtime_error("Invalid career course mapping");
    auto next = p;
    unsigned favorite = rules.courses[id].favorite;
    if (favorite == 2 && id != 1)
        favorite = 0;
    if (place == 1 && favorite > 0 && favorite < 23 && !(next.pilots & (1u << favorite))) {
        next.pilots |= 1u << favorite;
        result.unlockedPilot = int(favorite);
    }
    if (place <= requiredCareerPlace(c, t)) {
        result.qualified = true;
        if (careerPrizeAvailable(next, c, t)) {
            int gain = int(double(prizes.at(place - 1)) * (1. + c * .5));
            if (gain < 0 || int64_t(next.money) + gain > std::numeric_limits<int32_t>::max())
                throw std::runtime_error("Invalid tournament winnings");
            next.money += gain;
            result.money = gain;
            result.serviceParts = true;
            if (c < 3) {
                if (t == 6 && !(next.completed & (1u << c))) {
                    next.completed |= 1u << c;
                    result.nextCircuit = 3;
                    result.nextTrack = c;
                } else if (t < 6 && !(next.tracks[c] & (1u << (t + 1))))
                    result.nextTrack = t + 1;
                next.tracks[c] |= uint8_t(1u << (t + 1));
            }
        }
        const unsigned old = (next.bestPlaces[c] >> (t * 2)) & 3, improved = 4 - place;
        if (old < improved) {
            next.bestPlaces[c] = uint16_t((next.bestPlaces[c] & ~(3u << (t * 2))) | (improved << (t * 2)));
            if (next.bestPlaces[0] == 0x3fff && next.bestPlaces[1] == 0x3fff &&
                next.bestPlaces[2] == 0x3fff) {
                if (!(next.completed & 8)) {
                    next.completed |= 8;
                    result.nextCircuit = 3;
                    result.nextTrack = 3;
                } else if (next.bestPlaces[3] == 0xff)
                    result.allFirst = true;
            }
        }
    }
    p = std::move(next);
    return result;
}
CareerProfile CareerSave::profile(unsigned slot) const {
    if (slot >= 4)
        throw std::runtime_error("Invalid save slot");
    CareerProfile p;
    const auto *b = image.data() + 0x14 + slot * 80;
    std::copy_n(b, 80, p.original.begin());
    p.name.assign(reinterpret_cast<const char *>(b), size_t(std::find(b, b + 32, 0) - b));
    p.slot = uint8_t(slot);
    p.pilot = b[0x24];
    p.completed = b[0x28];
    p.pitDroids = b[0x40];
    std::copy_n(b + 0x25, 3, p.tracks.begin());
    for (unsigned i = 0; i < 4; ++i)
        p.bestPlaces[i] = uint16_t(get(b + 0x2a + i * 2, 2));
    p.pilots = get(b + 0x34, 4);
    p.money = int32_t(get(b + 0x38, 4));
    std::copy_n(b + 0x41, 7, p.levels.begin());
    std::copy_n(b + 0x48, 7, p.health.begin());
    validProfile(p);
    return p;
}
void CareerSave::setProfile(const CareerProfile &p) {
    validProfile(p);
    auto *b = image.data() + 0x14 + p.slot * 80;
    std::copy(p.original.begin(), p.original.end(), b);
    std::fill_n(b, 32, 0);
    std::copy(p.name.begin(), p.name.end(), b);
    b[0x21] = 1;
    b[0x22] = p.slot;
    b[0x24] = p.pilot;
    b[0x28] = p.completed;
    std::copy(p.tracks.begin(), p.tracks.end(), b + 0x25);
    for (unsigned i = 0; i < 4; ++i)
        put(b + 0x2a + i * 2, p.bestPlaces[i], 2);
    put(b + 0x34, p.pilots, 4);
    put(b + 0x38, uint32_t(p.money), 4);
    b[0x40] = p.pitDroids;
    std::copy(p.levels.begin(), p.levels.end(), b + 0x41);
    std::copy(p.health.begin(), p.health.end(), b + 0x48);
}
void CareerSave::mergeProgress(const CareerProfile &p, bool allFirst) {
    setProfile(p);
    put(image.data() + 0x10, get(image.data() + 0x10, 4) | p.pilots, 4);
    for (unsigned i = 0; i < 4; ++i)
        image[0xc + i] = std::max(image[0xc + i], i == 3 ? p.completed : p.tracks[i]);
    if (allFirst)
        put(image.data() + 8, get(image.data() + 8, 4) | 0x20, 4);
}
CareerSave CareerSave::fresh(const CareerRules &rules) {
    CareerSave save;
    save.image[4] = 1;
    save.image[5] = 225;
    put(save.image.data() + 6, 200, 2);
    put(save.image.data() + 8, 3, 4);
    save.image[12] = 7;
    save.image[13] = 3;
    save.image[14] = 1;
    put(save.image.data() + 16, 0x22e01, 4);
    for (unsigned slot = 0; slot < 4; ++slot) {
        CareerProfile p;
        p.slot = uint8_t(slot);
        save.setProfile(p);
    }
    float empty = 3599.99f;
    uint32_t bits;
    std::memcpy(&bits, &empty, 4);
    for (unsigned i = 0; i < 50; ++i) {
        put(save.image.data() + 0x154 + i * 4, bits, 4);
        put(save.image.data() + 0x21c + i * 4, bits, 4);
        std::fill_n(save.image.data() + 0x2e4 + i * 32, 32, 'A');
        std::fill_n(save.image.data() + 0x924 + i * 32, 32, 'A');
        save.image[0xf64 + i] = save.image[0xf96 + i] = uint8_t(rules.courses[i / 2].favorite);
    }
    return save;
}
CareerSave CareerSave::decode(const std::vector<uint8_t> &file) {
    if (file.size() != imageSize + 4 || get(file.data(), 4) != 0x10003)
        throw std::runtime_error("Unsupported career save");
    CareerSave save;
    std::copy_n(file.data() + 4, imageSize, save.image.begin());
    if (get(save.image.data(), 4) != checksum(save.image.data() + 4, imageSize - 4))
        throw std::runtime_error("Career save checksum mismatch");
    for (unsigned i = 0; i < 4; ++i)
        save.profile(i);
    return save;
}
std::vector<uint8_t> CareerSave::encode() const {
    for (unsigned i = 0; i < 4; ++i)
        profile(i);
    std::vector<uint8_t> file(imageSize + 4);
    put(file.data(), 0x10003, 4);
    std::copy(image.begin(), image.end(), file.begin() + 4);
    put(file.data() + 4, checksum(file.data() + 8, imageSize - 4), 4);
    return file;
}
CareerSave readCareerSave(const std::string &path) {
    return CareerSave::decode(Bytes::read(path).data);
}
CourseRecord CareerSave::record(unsigned track, bool mirror, bool threeLaps) const {
    if (track >= 25)
        throw std::runtime_error("Invalid record course");
    const unsigned index = track * 2 + unsigned(mirror);
    CourseRecord out;
    uint32_t bits = get(image.data() + (threeLaps ? 0x154 : 0x21c) + index * 4, 4);
    std::memcpy(&out.seconds, &bits, 4);
    const auto *name = image.data() + (threeLaps ? 0x2e4 : 0x924) + index * 32;
    out.name.assign(reinterpret_cast<const char *>(name), size_t(std::find(name, name + 32, 0) - name));
    out.pilot = image[(threeLaps ? 0xf64 : 0xf96) + index];
    return out;
}
RecordUpdate CareerSave::recordRace(unsigned track, bool mirror, const RaceScore &score, unsigned lapCount,
                                    const std::string &name, unsigned pilot) {
    if (track >= 25 || pilot >= 23 || name.size() > 32 || !lapCount || lapCount > score.lapTimes.size())
        throw std::runtime_error("Invalid record result");
    RecordUpdate update;
    if (score.completedLaps < int(lapCount))
        return update;
    // ResultsMenu 0x439ce0 sanitizes times before its strict comparison and lap scan.
    auto sanitize = [](float time) {
        return std::isfinite(time) && time >= 0 && time <= 3599.99f ? time : 3599.99f;
    };
    float best = sanitize(score.lapTimes[0]);
    for (unsigned i = 1; i < lapCount; ++i) {
        const float time = sanitize(score.lapTimes[i]);
        if (time <= 0)
            break;
        best = std::min(best, time);
    }
    auto store = [&](float time, bool race) {
        const auto previous = record(track, mirror, race);
        if (time >= 3599.99f || (previous.set() && time >= previous.seconds))
            return false;
        const unsigned index = track * 2 + unsigned(mirror);
        uint32_t bits;
        std::memcpy(&bits, &time, 4);
        put(image.data() + (race ? 0x154 : 0x21c) + index * 4, bits, 4);
        auto *out = image.data() + (race ? 0x2e4 : 0x924) + index * 32;
        std::fill_n(out, 32, 0);
        std::copy(name.begin(), name.end(), out);
        image[(race ? 0xf64 : 0xf96) + index] = uint8_t(pilot);
        return true;
    };
    update.race = lapCount == 3 && store(sanitize(score.totalTime), true);
    update.lap = store(best, false);
    return update;
}
CareerSave readOrCreateCareerSave(const std::string &path, const CareerRules &rules) {
    struct stat info{};
    if (stat(path.c_str(), &info) == 0)
        return readCareerSave(path);
    if (errno != ENOENT)
        throw std::runtime_error("Cannot read career save");
    return CareerSave::fresh(rules);
}
CareerRun::CareerRun(const CareerSave &source, const CareerRules &r, CareerRaceSelection s)
    : save(source), rules(r), selection(s) {
    if(!s.tournament)throw std::runtime_error("Free play cannot award tournament progression");
    auto p = profile();
    if (!careerTrackPlayable(p, s.circuit, s.track) || s.purse >= 3 || !(p.pilots & (1u << p.pilot)))
        throw std::runtime_error("Career course or pilot is locked");
    if(s.mirrored&&p.bestPlaces!=std::array<uint16_t,4>{0x3fff,0x3fff,0x3fff,0xff})
        throw std::runtime_error("Tournament mirror layout is locked");
}
const CareerAward &CareerRun::finish(unsigned place, float damage, OriginalRandom &random) {
    if (completed)
        return award;
    auto p = profile();
    auto nextRandom = random;
    auto nextAward =
        awardCareerRace(p, rules, selection.circuit, selection.track, place, careerPrizes(selection.purse));
    if (nextAward.serviceParts)
        serviceCareerParts(p, damage, nextRandom);
    auto nextSave = save;
    nextSave.mergeProgress(p, nextAward.allFirst);
    save = nextSave;
    award = nextAward;
    random = nextRandom;
    completed = true;
    return award;
}
const CareerSave &CareerRun::result() const {
    if (!completed)
        throw std::runtime_error("Career race has not finished");
    return save;
}
void writeCareerSave(const std::string &path, const CareerSave &save) {
    const auto data = save.encode();
    const auto temporary = path + ".tmp";
    FILE *file = std::fopen(temporary.c_str(), "wb");
    if (!file)
        throw std::runtime_error("Cannot open career save temporary file");
    bool ok = std::fwrite(data.data(), 1, data.size(), file) == data.size() && std::fflush(file) == 0;
#ifdef _WIN32
    if (ok)
        ok = _commit(_fileno(file)) == 0;
#else
    if (ok)
        ok = fsync(fileno(file)) == 0;
#endif
    ok = std::fclose(file) == 0 && ok;
    if (!ok || std::rename(temporary.c_str(), path.c_str()) != 0)
        throw std::runtime_error("Cannot commit career save; previous save preserved");
}
} // namespace rq
