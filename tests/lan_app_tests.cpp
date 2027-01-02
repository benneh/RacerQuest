// SPDX-License-Identifier: AGPL-3.0-or-later
// Two whole copies of the app play each other through the production menu and
// race transitions, without OpenXR. lan_app_tests executable assets
#include "../native/quest_main.cpp"
#include <iostream>

namespace {
struct Hub {
    struct Box { std::mutex mutex; std::deque<std::pair<lan::Endpoint, lan::Bytes>> data; };
    std::array<Box, 2> boxes;
    void put(unsigned to, unsigned from, const lan::Bytes &data) {
        std::lock_guard<std::mutex> lock(boxes[to].mutex);
        boxes[to].data.push_back({{from + 1, 1}, data});
    }
} hub;
struct Port final : lan::Datagrams {
    unsigned me;
    explicit Port(unsigned me) : me(me) {}
    bool send(const lan::Endpoint &to, const lan::Bytes &data) override { if (to.ip - 1 < 2) hub.put(to.ip - 1, me, data); return true; }
    bool broadcast(const lan::Bytes &data) override { hub.put(0, me, data); hub.put(1, me, data); return true; }
    bool receive(lan::Endpoint &from, lan::Bytes &data) override {
        std::lock_guard<std::mutex> lock(hub.boxes[me].mutex);
        auto &box = hub.boxes[me].data;
        if (box.empty()) return false;
        from = box.front().first; data = box.front().second; box.pop_front();
        return true;
    }
};
}
struct LanAppTest {
    static void require(bool ok, const std::string &message) { if (!ok) throw std::runtime_error(message); }
    static int row(App &app, App::LanRow wanted) {
        const auto rows = app.lanChoices();
        for (unsigned i = 0; i < rows.size(); ++i) if (rows[i].row == wanted) return int(i);
        throw std::runtime_error("A menu row is missing:\n" + app.lanPanelText());
    }
    static void press(App &app, App::LanRow wanted, int direction = 1, bool activate = true) {
        app.selected = row(app, wanted);
        app.pcPanelPublishedDataKey = app.pcDataKey(); // the panel has been drawn
        app.change(direction, activate);
    }
    static void step(App &a, App &b, int times = 1) {
        for (int i = 0; i < times; ++i) { a.updateLan(.01f); b.updateLan(.01f); std::this_thread::sleep_for(std::chrono::milliseconds(8)); }
    }
    template<class Done> static void wait(App &a, App &b, const char *what, Done done) {
        for (int i = 0; i < 700; ++i) { step(a, b); if (done()) return; }
        throw std::runtime_error(std::string("Timed out: ") + what + "\n" + a.lanPanelText() + "\n" + b.lanPanelText());
    }
    static void run(const char *executable, const char *assets) {
        ANativeActivity activity{}; activity.internalDataPath = "/data/local/tmp"; android_app host{}; host.activity = &activity;
        App a(&host), b(&host);
        App *apps[]{&a, &b};
        auto track = loadTrack(assets, 115, 74);
        CollisionWorld geometry(std::move(track.collision), 2);
        auto route = std::make_shared<const TrackRoute>(track.route, geometry);
        const auto course = readCourseRaceInfo(executable, 115, 74);
        for (unsigned i = 0; i < 2; ++i) {
            auto &app = *apps[i];
            app.loaded = app.menu = true; app.careerRules = readCareerRules(executable);
            app.careerSave = CareerSave::fresh(app.careerRules);
            app.lanName = i ? "BEA" : "ANN";
            app.lan = lan::LanSession::over(std::make_unique<Port>(i), 1000 + i);
            for (unsigned p = 0; p < 23; ++p) app.pilotNames[p] = readPodName(executable, p);
            app.settings.pilot = 7; app.trackIndex = 5;
            app.openLan();
            require(app.pcImportOpen() && app.lanPage == App::LanPage::Start, "Multiplayer menu did not open");
        }
        // Host with a password; the visitor sees the game, gets it wrong once, then right.
        press(a, App::LanRow::Host);
        require(a.lanGame == "ANN's Game", "Unexpected game name");
        a.lanTyped(2, "pod");
        press(a, App::LanRow::Create);
        require(a.lanPage == App::LanPage::Lobby, "Hosting did not open the lobby");
        press(b, App::LanRow::Join);
        wait(a, b, "finding the game", [&] { return !b.lanGames.empty(); });
        require(lan::LanRace::title(b.lanGames[0]) == "ANN's Game" && (b.lanGames[0].flags & 0x400), "Wrong game listed");
        b.lanJoin = 0; b.lanTyped(2, "wrong");
        wait(a, b, "a refused password", [&] { return b.lanPage == App::LanPage::Start && !b.lanMessage.empty(); });
        std::cout << "refused with: " << b.lanMessage << '\n';
        press(b, App::LanRow::Join);
        wait(a, b, "finding the game again", [&] { return !b.lanGames.empty(); });
        b.lanJoin = 0; b.lanTyped(2, "pod");
        wait(a, b, "joining", [&] { return b.lanPage == App::LanPage::Lobby && b.lanView.own == 1 && a.lanView.canStart && a.lanView.players[1].active; });
        // Choices and chat reach the other side.
        press(a, App::LanRow::Track, -1, false);
        wait(a, b, "the last track", [&] { return b.lanTrackName() == "Sebulba's Legacy"; });
        press(a, App::LanRow::Track);
        press(a, App::LanRow::Laps, -1, false); step(a, b, 5); press(a, App::LanRow::Laps, -1, false);
        const int pilot = b.lanView.settings.pilots[1];
        press(b, App::LanRow::Racer);
        wait(a, b, "pilot, laps and track", [&] {
            return a.lanView.settings.pilots[1] != pilot && b.lanView.settings.pilots[1] == a.lanView.settings.pilots[1] &&
                b.lanView.settings.laps == 1 && b.lanTrackName() == "The Boonta Training Course";
        });
        b.lanTyped(3, "hello there");
        wait(a, b, "chat", [&] { return !a.lanChat.empty() && a.lanChat.back() == "BEA says 'hello there'"; });
        std::cout << a.lanPanelText() << "---\n" << b.lanPanelText();
        for (int round = 0; round < 2; ++round) {
            wait(a, b, "everyone ready", [&] { return a.lanView.canStart; });
            press(a, App::LanRow::Race);
            wait(a, b, "the race loading", [&] { return a.lanRacing && b.lanRacing; });
            for (auto *app : apps) {
                require(app->lanPage == App::LanPage::Loading && app->trackIndex == 0 && app->lanOptions.networkPilots.size() == 2, "Wrong race asked for");
                app->raceField = App::makeRaceField(executable, route, course, app->lanOptions.networkPilots[size_t(app->lanOptions.networkSlot)], std::nullopt, app->lanOptions);
                require(app->raceField->reset(TrackQueries(geometry)), "The grid could not be set");
                app->vehicle = app->raceField->localVehicle();
            }
            auto ready = [](App &app) { app.reloadTrack = false; app.loadAttempted = app.loaded = true; app.activeRaceOptions = app.lanOptions; };
            ready(a); step(a, b, 60);
            require(a.lanStage == App::LanStage::Wait, "The countdown began before everyone had loaded");
            ready(b);
            wait(a, b, "the countdown", [&] { return a.lanStage == App::LanStage::Count && b.lanStage == App::LanStage::Count; });
            require(!a.menu && !b.menu, "The menu stayed in front of the race");
            // The visitor sits in the pause menu when the light turns green.
            double owed = 0; auto before = std::chrono::steady_clock::now();
            double worst = 0; int compared = 0;
            for (double elapsed = 0; elapsed < 12;) {
                const auto now = std::chrono::steady_clock::now();
                const double dt = std::chrono::duration<double>(now - before).count(); before = now; elapsed += dt; owed += dt;
                a.updateLan(float(dt)); b.updateLan(float(dt));
                for (; owed >= 1. / 120; owed -= 1. / 120) for (auto *app : apps) {
                    DrivingInput controls; controls.throttle = app == &a && elapsed > 5 ? 1.f : 0.f; controls.analogThrottle = true;
                    app->stepLanRace(1. / 120);
                    const bool was = app->vehicle->race().countdown();
                    require(app->raceField->step(TrackQueries(geometry), controls, 1. / 120), "The race could not step");
                    if (app == &b) app->lanCoasted(was);
                    else if (was && !app->vehicle->race().countdown()) app->lanStarted();
                }
                a.publishLanRace(); b.publishLanRace();
                if (a.lanStage == App::LanStage::Run && elapsed > 6) {
                    worst = std::max(worst, double(length(a.vehicle->position - b.raceField->vehicle(0).position))); ++compared;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            require(a.lanStage == App::LanStage::Run && b.lanStage == App::LanStage::Run, "The race clock never started");
            require(compared > 300 && a.vehicle->speed > 50, "The host's pod did not race");
            std::cout << "round " << round + 1 << ": host's pod at " << a.vehicle->speed << ", drawn at most " << worst << " units away for the visitor\n";
            require(worst < 60, "The host's pod is drawn far from where it is");
            if (!round) {
                // The visitor retires; the host's computer drives their pod on, then the host retires.
                b.retireLan();
                require(b.lanPage == App::LanPage::Lobby && !b.lanRacing && b.settings.pilot == 7 && b.trackIndex == 5, "Retiring did not restore the menus");
                wait(a, b, "the takeover", [&] { return !a.raceField->isRemote(1); });
                a.retireLan();
                wait(a, b, "the lobby after a race", [&] { return a.lanPage == App::LanPage::Lobby && b.lanPage == App::LanPage::Lobby; });
                a.raceField.reset(); b.raceField.reset(); a.vehicle = b.vehicle = nullptr;
            }
        }
        a.retireLan(); a.backMenu(); // the host closes the game
        wait(a, b, "the other side noticing", [&] { return b.lanPage == App::LanPage::Start || b.lanView.host; });
        std::cout << "after the host left: " << b.lanPanelText();
        for (auto *app : apps) { app->raceField.reset(); app->vehicle = nullptr; }
        std::cout << "PASS two copies of the app host, join, chat, race, retire and race again\n";
    }
};
int main(int argc, char **argv) {
    std::cout << std::unitbuf;
    try { LanAppTest::require(argc == 3, "lan_app_tests executable assets"); LanAppTest::run(argv[1], argv[2]); }
    catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
