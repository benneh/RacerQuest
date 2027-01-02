// SPDX-License-Identifier: AGPL-3.0-or-later
// A LAN race on a real course. A computer-driven race stands in for the other
// machine; its pod reaches this one late, unevenly and with messages missing.
#include "race_field.hpp"
#include "dashboard.hpp"
#include "player_pod_motion.hpp"
#include <deque>
#include <iostream>
#include <random>
using namespace rq;
static void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
static RemotePod describe(const PracticeVehicle &car) {
    RemotePod p;
    p.position = car.position; p.forward = car.forward; p.up = car.up; p.speed = car.speed;
    const auto &score = car.race().score;
    p.lapProgress = car.lapGateState().current; p.lapProgressMax = car.lapGateState().maximum;
    p.completedLaps = score.completedLaps; p.totalTime = score.totalTime;
    p.lapTime = score.completedLaps < 5 ? score.lapTimes[size_t(score.completedLaps)] : 0;
    p.flags0 = car.motionState().speed.flags0 & 0x87810; p.flags1 = car.motionState().speed.flags1 & 0x1e840000;
    p.finished = car.race().finished();
    return p;
}
// Where the cabin hangs, measured up from the pod's own body, and how far that moves
// from one step to the next. The same pod is watched on its own machine and from here.
struct Cabin {
    PlayerPodMotion motion;
    double before = 0, height = 0, shake = 0; unsigned count = 0;
    Cabin(const char *executable, unsigned pilot) {
        const auto offsets = readPodVisualOffsets(executable, pilot);
        motion.restOffsets = readPodAssemblyOffsets(executable, pilot);
        motion.layout.cockpitOffset = offsets.cockpit;
        motion.layout.rightEngineOffset = offsets.rightEngine;
        motion.layout.motion.present = {true, true, true, false, false};
    }
    void step(const PracticeVehicle &car, bool count_) {
        auto sample = car.animationInput();
        motion.update(sample, 1. / 120);
        const auto &part = motion.originalParts[2];
        const Vec3 at = Vec3{part.m[12], part.m[13], part.m[14]} - car.position;
        const double now = dot(at, car.up);
        if (count_) { height += now; shake += std::abs(now - before); ++count; }
        before = now;
    }
};
int main(int argc, char **argv) {
    try {
        require(argc == 3, "lan_field_tests executable assets");
        auto track = loadTrack(argv[2], 115, 74);
        CollisionWorld geometry(std::move(track.collision));
        TrackQueries world(geometry);
        auto route = std::make_shared<TrackRoute>(track.route, geometry);
        const auto course = readCourseRaceInfo(argv[1], 115, 74);
        RaceFieldConfig other; other.count = 2; other.rosterMode = 1; other.laps = 1;
        RaceField away(argv[1], route, course, other);
        RaceFieldConfig mine; mine.laps = 1; mine.networkSlot = 1;
        mine.networkPilots = {away.roster()[0].pilot, 1, away.roster()[1].pilot};
        RaceField home(argv[1], route, course, mine);
        require(away.reset(world) && home.reset(world), "Grid failed");
        require(home.localIndex() == 1 && home.isRemote(0) && !home.isRemote(1) && home.isRemote(2), "Wrong owner");
        const auto parked = home.vehicle(2).position;
        for (int i = 0; i < 60; ++i) require(home.step(world, {}, 1. / 120), home.error().c_str());
        require(length(home.vehicle(2).position - parked) < .01f, "A silent pod left the grid");
        struct Sent { double at; RemotePod pod; };
        std::deque<Sent> wire;
        std::mt19937 random(7);
        Cabin there(argv[1], away.roster()[0].pilot), here(argv[1], away.roster()[0].pilot);
        double turnApart = 0, turnSize = 0, bankApart = 0;
        RemotePod last; double lastAt = -1, now = 0, worst = 0, sum = 0; unsigned ticks = 0, samples = 0;
        while (!away.allFinished() && ticks < 72000) {
            require(away.step(world, {}, 1. / 120), away.error().c_str());
            now += 1. / 120; ++ticks;
            if (ticks % 4 == 0 && random() % 100 >= 5) wire.push_back({now + .005 + (random() % 20) / 1000., describe(away.vehicle(0))});
            while (!wire.empty() && wire.front().at <= now) { last = wire.front().pod; lastAt = wire.front().at; wire.pop_front(); }
            if (lastAt >= 0) { last.age = now - lastAt; home.setRemote(0, last); }
            require(home.step(world, {}, 1. / 120), home.error().c_str());
            const auto &seen = home.vehicle(0);
            if (lastAt >= 0 && !away.vehicle(0).recovering() && !seen.recovering()) {
                const double error = length(seen.position - away.vehicle(0).position);
                worst = std::max(worst, error); sum += error; ++samples;
            }
            require(seen.motionState().speed.flags0 & 0x40, "Remote mark lost");
            const bool steady = lastAt >= 0 && !away.vehicle(0).recovering() && away.vehicle(0).speed > 250;
            there.step(away.vehicle(0), steady); here.step(seen, steady);
            if (steady) {
                const auto &own = away.vehicle(0);
                turnApart += std::abs(own.visualTurnRate() - seen.visualTurnRate()); turnSize += std::abs(own.visualTurnRate());
                bankApart += std::abs(own.animationInput().motion.bank - seen.animationInput().motion.bank);
            }
        }
        require(away.vehicle(0).race().finished(), "The other machine never finished");
        for (int i = 0; i < 60; ++i) {
            auto p = describe(away.vehicle(0)); home.setRemote(0, p); require(home.step(world, {}, 1. / 120), home.error().c_str());
        }
        const auto &score = home.vehicle(0).race().score;
        require(home.vehicle(0).race().finished() && score.totalTime == away.vehicle(0).race().score.totalTime, "Finish or time differs");
        require(home.results()[0].rank == 1 && home.results()[1].rank != 1, "Standings ignore the other machine");
        std::cout << "remote pod: average error " << sum / samples << ", worst " << worst << " units at up to "
                  << home.vehicle(0).maximumSpeed() << " units a second\n";
        require(sum / samples < 25, "Remote pod strays");
        std::printf("cabin height own %.2f seen %.2f, movement a step own %.3f seen %.3f\n", there.height / there.count,
                    here.height / here.count, there.shake / there.count, here.shake / here.count);
        std::printf("turn rate apart %.2f of %.2f degrees a second, bank apart %.2f degrees\n", turnApart / there.count,
                    turnSize / there.count, bankApart / there.count);
        require(turnApart < turnSize * .35 && bankApart / there.count < 3, "Steering parts do not follow the other player");
        // The same for a player's throttle and brake, on the start straight.
        {
            RaceFieldConfig driven; driven.laps = 1; driven.networkSlot = 0; driven.networkPilots = {away.roster()[0].pilot, 1};
            RaceField drive(argv[1], route, course, driven), watch(argv[1], route, course, mine);
            require(drive.reset(world) && watch.reset(world), "Grid failed");
            double power[3]{}, real[3]{}; unsigned brakes[3]{}, boosts = 0;
            for (int i = 0; i < 800; ++i) {
                const int part = i < 600 ? 0 : i < 700 ? 1 : 2; // power, coast, brake, all before the first bend
                DrivingInput input; input.throttle = part == 0 ? 1.f : 0.f; input.brake = part == 2;
                require(drive.step(world, input, 1. / 120), drive.error().c_str());
                static RemotePod sent; static int sentAt = 0;
                if (i % 4 == 0) { sent = describe(drive.vehicle(0)); sentAt = i; }
                sent.age = (i - sentAt) / 120.; watch.setRemote(0, sent);
                require(watch.step(world, {}, 1. / 120), watch.error().c_str());
                const auto &speed = watch.vehicle(0).motionState().speed;
                const int into = part == 0 ? i - 450 : part == 1 ? i - 630 : i - 730; // after it settles
                if (into < 0) continue;
                power[part] += speed.throttle; ++real[part]; brakes[part] += (speed.flags0 & 0x200) != 0; boosts += (speed.flags0 & 0x800000) != 0;
                if (i % 20 == 0) std::printf("  part %d speed %.0f throttle %.2f brake %d walls %u\n", part, watch.vehicle(0).speed, speed.throttle, (speed.flags0 & 0x200) != 0, drive.vehicle(0).wallEvents);
            }
            std::printf("seen throttle: power %.2f coast %.2f brake %.2f, braking seen %.2f %.2f %.2f\n", power[0] / real[0], power[1] / real[1],
                        power[2] / real[2], brakes[0] / real[0], brakes[1] / real[1], brakes[2] / real[2]);
            require(power[0] / real[0] > .8 && power[1] / real[1] < .3 && power[2] / real[2] < .3, "Engines do not follow the throttle");
            require(brakes[0] == 0 && brakes[1] / real[1] < .2 && brakes[2] / real[2] > .7 && !boosts, "Brake parts do not follow the other player");
        }
        require(std::abs(there.height / there.count - here.height / here.count) < .25, "The cabin hangs at another height");
        require(here.shake < there.shake * 4, "The cabin shakes");
        // A slow pod looks the same from near and far. The original hides its shadow,
        // and with it the ground height, beyond 100 units; only this port still shows the cabin.
        double slow[2]{};
        for (int distant = 0; distant < 2; ++distant) {
            RaceField watch(argv[1], route, course, mine);
            require(watch.reset(world), "Grid failed");
            Cabin cabin(argv[1], away.roster()[0].pilot);
            const auto start = watch.vehicle(0).position;
            auto p = describe(watch.vehicle(0)); p.speed = 20;
            const std::vector<Vec3> eyes{start + Vec3{0, distant ? 400.f : 30.f, 10}};
            for (int i = 0; i < 600; ++i) {
                watch.setRemote(0, p); require(watch.step(world, {}, 1. / 120, eyes), watch.error().c_str());
                cabin.step(watch.vehicle(0), i > 300);
            }
            slow[distant] = cabin.height / cabin.count;
        }
        std::printf("slow cabin height near %.2f far %.2f\n", slow[0], slow[1]);
        require(std::abs(slow[0] - slow[1]) < .25, "A distant cabin sinks");
        // The player in slot 2 leaves before moving; the host's computer races on for them.
        home.takeOver(2);
        // The computer waits for a parked player, as in any race, so compare with an ordinary race against one.
        RaceFieldConfig usual; usual.laps = 1; usual.count = 2; usual.pilot = 1;
        RaceField ordinary(argv[1], route, course, usual);
        require(ordinary.reset(world), "Ordinary grid failed");
        unsigned usualTicks = 0; const size_t rival = ordinary.localIndex() ? 0 : 1;
        while (!ordinary.vehicle(rival).race().finished() && usualTicks++ < 72000) require(ordinary.step(world, {}, 1. / 120), ordinary.error().c_str());
        std::cout << "ordinary rival against a parked player: " << usualTicks / 120. << " s\n";
        unsigned more = 0;
        while (!home.vehicle(2).race().finished() && more++ < 72000) {
            require(home.step(world, {}, 1. / 120), home.error().c_str());
            if (getenv("TRACE") && more % 600 == 0) {
                const auto &c = home.vehicle(2); const auto &s = c.motionState().speed;
                std::printf("%5.0f speed %6.1f progress %.3f max %.3f laps %d f0 %x f1 %x recoveries %u stalls %u walls %u pods %u throttle %.2f pace %d\n", more / 120., c.speed, c.lapGateState().current, c.lapGateState().maximum, c.race().score.completedLaps, s.flags0, s.flags1, c.recoveryEvents, c.stationaryRecoveryRequests, c.wallEvents, c.podContactEvents, c.autopilotState().throttle, home.results()[2].rank);
            }
        }
        require(home.vehicle(2).race().finished() && !home.isRemote(2), "A taken over pod never finished");
        // Held clock: pods move, time does not.
        require(home.reset(world) && home.isRemote(0), "Restart lost the other machine");
        home.holdClock(true);
        DrivingInput go; go.throttle = 1;
        const auto grid = home.vehicle(1).position;
        for (int i = 0; i < 600; ++i) require(home.step(world, go, 1. / 120), home.error().c_str());
        require(home.vehicle(1).race().score.totalTime == 0 && length(home.vehicle(1).position - grid) > 5, "Held clock counted or held the pod");
        home.holdClock(false);
        for (int i = 0; i < 120; ++i) require(home.step(world, go, 1. / 120), home.error().c_str());
        require(std::abs(home.vehicle(1).race().score.totalTime - 1) < .02f, "Clock did not resume");
        std::cout << "LAN field tests passed, takeover finished in " << more / 120. << " s\n";
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}