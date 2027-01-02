// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of quest_main.cpp: host and join pages, the lobby, and races against other machines.
// The pages share the PC Racers panel: its drawing, pointing and input rules.
namespace {
std::string lanStripped(const std::string &value, size_t most) {
    std::string out;
    for (const unsigned char c : value) if (c >= 32 && c < 127 && out.size() < most) out += char(c);
    const auto begin = out.find_first_not_of(' '), end = out.find_last_not_of(' ');
    return begin == std::string::npos ? std::string{} : out.substr(begin, end - begin + 1);
}
size_t lanTextLimit(int field) { return field == 1 ? 31 : field == 3 ? 90 : 15; } // name, game, password, chat
}
void App::openLan() {
    if (pendingCareerSave || careerWrite.valid()) return;
    cancelCareerLaunch(); cancelFreeLaunch();
    titlePage = false; menu = true; menuPage = 4; selected = 0;
    profilePage = careerPage = shopPage = recordsPage = namePage = raceResults = pcImportPage = false;
    lanMessage.clear(); lanChat.clear();
    if (lanName.empty()) {
        std::ifstream in(std::string(app->activity->internalDataPath) + "/lan-name.txt");
        std::getline(in, lanName);
        lanName = lanStripped(lanName, 15);
        if (lanName.empty() && careerSave) lanName = lanStripped(careerSave->profile(careerSelection.slot).name, 15);
        if (lanName.empty()) lanName = "PLAYER";
    }
    if (!lan) {
        std::string error;
        lan = lan::LanSession::open(uint64_t(std::random_device{}()) << 32 | std::random_device{}(), error);
        if (lan) lanListen(true);
        else { lanMessage = "No network. Check the headset's Wi-Fi."; LOG("LAN_OPEN_FAILED %s", error.c_str()); }
    }
    showLan(LanPage::Start);
}
void App::lanListen(bool on) {
    if (!env) return;
    env->CallVoidMethod(app->activity->clazz, env->GetMethodID(activityClass, "listenOnLan", "(Z)V"), jboolean(on));
    if (env->ExceptionCheck()) env->ExceptionClear();
}
void App::showLan(LanPage page) {
    lanPage = page; selected = 0; menu = true; menuPage = 4;
    if (lan) lan->scan(page == LanPage::Games);
    pcPanelPublishedDataKey.clear(); lastPanel.clear(); renderedPanelContext = -1;
}
void App::closeLan() {
    if (lan) lanListen(false);
    lan.reset(); lanPage = LanPage::None; lanView = {}; lanGames.clear();
    openTitle(false); selected = 2; lastPanel.clear();
}
std::vector<App::LanChoice> App::lanChoices() const {
    std::vector<LanChoice> rows;
    auto add = [&](LanRow row, std::string text, unsigned index = 0) { rows.push_back({row, std::move(text), index}); };
    switch (lanPage) {
    case LanPage::Start:
        add(LanRow::Host, "Host Multiplayer Race"); add(LanRow::Join, "Join Multiplayer Race");
        add(LanRow::Name, "Name: " + lanName); add(LanRow::Back, "Back"); break;
    case LanPage::Host:
        add(LanRow::GameName, "Game: " + lanGame);
        add(LanRow::Password, lanPassword.empty() ? "Password: None" : "Password: Set");
        add(LanRow::Create, "Create A Game"); add(LanRow::Back, "Back"); break;
    case LanPage::Games:
        for (unsigned i = 0; i < lanGames.size() && i < 8; ++i) add(LanRow::Game, lan::LanRace::title(lanGames[i]), i);
        add(LanRow::Back, "Back"); break;
    case LanPage::Lobby:
        if (lanView.own >= 0) {
            const auto pilot = lanView.settings.pilots[size_t(lanView.own)];
            add(LanRow::Racer, "Racer: " + (pilot >= 0 && pilot < 23 ? pilotNames[size_t(pilot)] : std::string("Unknown")));
            if (lanView.host) {
                add(LanRow::Track, std::string("Track: ") + lanTrackName());
                add(LanRow::Laps, "Laps: " + std::to_string(lanView.settings.laps));
            }
            add(LanRow::Say, "Say something");
            if (lanView.host) add(LanRow::Race, lanView.canStart ? "Race" : "Waiting for racers...");
        }
        add(LanRow::Back, "Leave game"); break;
    default: add(LanRow::Back, "Retire");
    }
    return rows;
}
std::string App::lanTrackName() const {
    const auto track = lanView.settings.track;
    return track >= 0 && track < 25 ? trackCatalog[lan::catalogFromCourse[size_t(track)]].name : "Unknown track";
}
std::string App::lanDataKey() const {
    std::string key = "lan:" + gameRevision + ":" + std::to_string(int(lanPage));
    for (const auto &row : lanChoices()) key += ":" + std::to_string(int(row.row)) + "." + std::to_string(row.index);
    return key;
}
std::string App::lanPanelText() const {
    std::ostringstream text;
    if (lanPage == LanPage::Host) text << "Create A Game\n";
    else if (lanPage == LanPage::Games) text << "Choose a game to join\n";
    else if (lanPage == LanPage::Lobby) text << (lanGameTitle.empty() ? "Multiplayer" : lanGameTitle) << "\n";
    else if (lanPage == LanPage::Loading) text << lanTrackName() << "\n";
    else text << "Multiplayer\n";
    if (!lanMessage.empty()) text << ". " << lanMessage << "\n";
    else if (lanPage == LanPage::Start) text << ". Play on your local network with other headsets and the PC game\n";
    else if (lanPage == LanPage::Games && lanGames.empty()) text << ". Looking for games...\n";
    else if (lanPage == LanPage::Loading) text << (lanStage == LanStage::Load ? ". Loading...\n" : ". Waiting for racers...\n");
    if (lanPage == LanPage::Lobby) {
        if (lanView.own < 0) text << ". Joining...\n";
        else if (!lanView.host) text << ". " << lanTrackName() << ", " << lanView.settings.laps << (lanView.settings.laps == 1 ? " lap\n" : " laps\n");
        unsigned lines = 0;
        for (size_t i = 0; i < lanView.players.size() && lines < 18; ++i) {
            const auto &p = lanView.players[i];
            if (!p.active) continue;
            const auto pilot = lanView.settings.pilots[i];
            text << ". " << p.name << " - " << (pilot >= 0 && pilot < 23 ? pilotNames[size_t(pilot)] : std::string("Unknown")) << "\n";
            ++lines;
        }
        for (const auto &line : lanChat) text << "~ " << line << "\n";
    }
    const auto rows = lanChoices();
    for (unsigned i = 0; i < rows.size(); ++i) text << (int(i) == selected ? "> " : "  ") << rows[i].text << "\n";
    return text.str();
}
void App::lanType(int field, const std::string &text) {
    if (!typedNames()) { lanMessage = "The headset keyboard is not available."; return; }
    lanTyping = field;
    nameKeyboard.offered = nameKeyboard.open = true;
    nameKeyboard.lostFocus = nameKeyboard.submit = false; nameKeyboard.waiting = 0;
    nameKeyboard.show(++nameKeyboard.request, text, unsigned(lanTextLimit(field)));
}
void App::lanTyped(int field, const std::string &value) {
    const auto text = lanStripped(value, lanTextLimit(field));
    if (field == 0 && !text.empty()) {
        lanName = text;
        std::ofstream(std::string(app->activity->internalDataPath) + "/lan-name.txt", std::ios::trunc) << text << '\n';
    } else if (field == 1 && !text.empty()) lanGame = text;
    else if (field == 2) {
        lanPassword = text;
        if (lanPage == LanPage::Games) joinLan();
    } else if (field == 3 && lan && !text.empty()) lan->access().race.chat(text);
}
void App::updateLanTyping(float dt) {
    auto &k = nameKeyboard;
    const int field = lanTyping;
    auto close = [&] { lanTyping = -1; k.offered = k.open = false; lastPanel.clear(); };
    if (lanPage == LanPage::None || lanRacing) { if (k.hide) k.hide(); close(); return; }
    const auto value = k.read();
    const auto first = value.find(':'), second = first == std::string::npos ? first : value.find(':', first + 1);
    char phase = 0;
    std::string typed;
    if (second != std::string::npos && second == first + 2 && value.substr(0, first) == std::to_string(k.request)) {
        phase = value[first + 1]; typed = value.substr(second + 1);
    }
    k.waiting += dt;
    if (!phase || phase == 'o') {
        if (!focused) { k.lostFocus = true; k.waiting = 0; return; }
        if (k.waiting < (k.lostFocus ? .4f : 5.f)) return;
        if (k.hide) k.hide();
        close(); return;
    }
    close();
    if (phase == 'd') lanTyped(field, typed);
    else if (phase == 'x') { k.failed = true; lanMessage = "The headset keyboard is not available."; }
}
void App::joinLan() {
    if (!lan || lanJoin >= lanGames.size()) return;
    const auto session = lanGames[lanJoin];
    lan->scan(false);
    bool joining;
    { auto at = lan->access(); joining = at.race.join(session, lanName, lanPassword); }
    if (!joining) { lanMessage = "An unknown network error has occurred."; lan->scan(true); return; }
    lanGameTitle = lan::LanRace::title(session); lanChat.clear(); lanMessage.clear(); lanView = {};
    lanView.phase = lan::LanRace::Phase::Joining;
    showLan(LanPage::Lobby);
}
void App::changeLan(int direction, bool activate) {
    if (!pcInputReady() || lanTyping >= 0) return;
    const auto rows = lanChoices();
    if (selected < 0 || size_t(selected) >= rows.size()) return;
    const auto row = rows[size_t(selected)];
    const bool adjust = row.row == LanRow::Racer || row.row == LanRow::Track || row.row == LanRow::Laps;
    if (!activate && !adjust) return;
    direction = direction < 0 ? -1 : 1;
    frontMenuSounds.emit(originalMenuSound(row.row == LanRow::Back ? 77 : 84));
    if (row.row != LanRow::Back) lanMessage.clear();
    lastPanel.clear();
    switch (row.row) {
    case LanRow::Host:
        if (!lan) { openLan(); return; }
        lanGame = lanStripped(lanName + "'s Game", 31); lanPassword.clear(); showLan(LanPage::Host); return;
    case LanRow::Join:
        if (!lan) { openLan(); return; }
        lanGames.clear(); lanPassword.clear(); showLan(LanPage::Games); return;
    case LanRow::Name: lanType(0, lanName); return;
    case LanRow::GameName: lanType(1, lanGame); return;
    case LanRow::Password: lanType(2, lanPassword); return;
    case LanRow::Create: {
        bool made;
        { auto at = lan->access(); made = at.race.host(lanName, lanGame, lanPassword, lan::milliseconds() * 48271u + std::random_device{}()); }
        if (!made) { lanMessage = "An unknown network error has occurred."; return; }
        lanGameTitle = lanGame; lanChat.clear(); lanView = {}; lanView.phase = lan::LanRace::Phase::Lobby;
        showLan(LanPage::Lobby); return;
    }
    case LanRow::Game:
        lanJoin = row.index; lanPassword.clear();
        if (row.index < lanGames.size() && lanGames[row.index].flags & 0x400) lanType(2, "");
        else joinLan();
        return;
    case LanRow::Racer: {
        // Racers somebody else already has are passed over.
        int pilot = lanView.settings.pilots[size_t(lanView.own)];
        for (int tries = 0; tries < 23; ++tries) {
            pilot = (pilot + direction + 23) % 23;
            bool taken = false;
            for (size_t i = 0; i < lanView.players.size(); ++i)
                taken |= int(i) != lanView.own && lanView.players[i].active && lanView.settings.pilots[i] == pilot;
            if (!taken) break;
        }
        lan->access().race.pick(pilot); return;
    }
    case LanRow::Track: {
        auto at = lan->access(); const auto now = at.race.settings();
        const int next = (lan::catalogFromCourse[size_t(std::clamp(now.track, 0, 24))] + direction + 25) % 25;
        at.race.setCourse(lan::courseFromCatalog(next), now.laps); return;
    }
    case LanRow::Laps: {
        auto at = lan->access(); const auto now = at.race.settings();
        int laps = now.laps + direction;
        if (activate && laps > 5) laps = 1;
        at.race.setCourse(now.track, std::clamp(laps, 1, 5)); return;
    }
    case LanRow::Say: lanType(3, ""); return;
    case LanRow::Race: lan->access().race.start(); return;
    case LanRow::Back: backLan(); return;
    }
}
void App::backLan() {
    if (lanTyping >= 0) return;
    lanMessage.clear();
    if (lanPage == LanPage::Start) { closeLan(); return; }
    if (lanRacing) { retireLan(); return; }
    if (lanPage == LanPage::Lobby && lan) { lan->access().race.leave(); lanView = {}; lanChat.clear(); }
    showLan(LanPage::Start);
}
// Everything the menus and the race need, copied once a frame so drawing never waits for the network.
void App::updateLan(float dt) {
    if (lanTyping >= 0) updateLanTyping(dt);
    if (!lan) return;
    std::vector<lan::RaceNews> news;
    {
        auto at = lan->access();
        lanView.phase = at.race.phase(); lanView.host = at.race.isHost(); lanView.own = at.race.localSlot();
        lanView.players = at.race.players(); lanView.settings = at.race.settings(); lanView.canStart = at.race.canStart();
        lanView.error = at.race.error();
        for (size_t i = 0; i < lanView.pods.size(); ++i) lanView.pods[i] = at.race.pod(int(i));
        for (lan::RaceNews n; at.race.next(n);) news.push_back(n);
        if (lanPage == LanPage::Games) lanGames = at.net.sessions();
        if (lanView.phase == lan::LanRace::Phase::Failed) at.race.leave();
    }
    for (const auto &n : news) {
        std::string line;
        if (n.type == lan::RaceNews::Chat) line = n.text;
        else if (n.type == lan::RaceNews::Joined) line = n.text + " has joined the game.";
        else if (n.type == lan::RaceNews::NewHost) line = n.text + " is now the host.";
        else if (n.type == lan::RaceNews::Left)
            line = n.text + (n.slot >= 0 && lanView.players[size_t(n.slot)].active ? " has left the race." : " has left the game.");
        LOG("LAN_NEWS type=%d slot=%d number=%d value=%.3f", int(n.type), n.slot, n.number, n.value);
        if (line.empty()) continue;
        lanChat.push_back(line);
        if (lanChat.size() > 3) lanChat.pop_front();
    }
    if (lanPage != LanPage::None) {
        const auto rows = lanChoices();
        selected = std::clamp(selected, 0, int(rows.size()) - 1);
    }
    using Phase = lan::LanRace::Phase;
    if (lanView.phase == Phase::Failed || (lanView.phase == Phase::Closed && (lanPage == LanPage::Lobby || lanRacing))) {
        // The original's own words where it has them.
        const auto reason = lanView.error.empty() ? std::string("The game has closed.") :
            lanView.error == "Wrong password" ? std::string("Your password is invalid.") : lanView.error;
        if (lanRacing) leaveLanRace();
        showLan(LanPage::Start); lanMessage = reason; return;
    }
    if (lanView.phase == Phase::Starting && !lanRacing) beginLanRace();
    if (lanRacing) advanceLanRace();
}
void App::beginLanRace() {
    size_t count = 0, active = 0;
    for (size_t i = 0; i < lanView.players.size(); ++i) if (lanView.players[i].active) { count = i + 1; ++active; }
    lanOptions = RaceSessionOptions{std::clamp(lanView.settings.laps, 1, 5), int(count), 0};
    lanOptions.networkSlot = lanView.own;
    for (size_t i = 0; i < count; ++i) lanOptions.networkPilots.push_back(unsigned(std::clamp(lanView.settings.pilots[i], 0, 22)));
    lanBefore = {settings.pilot, trackIndex, mirrored};
    settings.pilot = int(lanOptions.networkPilots[size_t(lanView.own)]);
    trackIndex = lan::catalogFromCourse[size_t(std::clamp(lanView.settings.track, 0, 24))];
    mirrored = false; careerActive = false; careerRun.reset();
    driving = timedDriving = fieldRacing = true;
    reloadTrack = true; loadAttempted = false; simulationTime = 0;
    lanRacing = true; lanStage = LanStage::Load;
    LOG("LAN_RACE_BEGIN players=%zu slot=%d track=%d laps=%d pilot=%d", active, lanView.own, lanView.settings.track, lanOptions.laps, settings.pilot);
    showLan(LanPage::Loading);
}
void App::advanceLanRace() {
    if (lanStage == LanStage::Load) {
        if (reloadTrack && !loadAttempted) return;
        if (trackJob.valid() || stagingTrack) return;
        if (!loaded || reloadTrack || !raceField || !fieldRacing || !(activeRaceOptions == lanOptions) || !vehicle) {
            LOG("LAN_LOAD_FAILED %s", raceError.c_str());
            retireLan(); lanMessage = "The race could not load."; return;
        }
        gridIntroduction.skip();
        auto at = lan->access();
        at.race.arm(lan::LanRace::Countdown); at.race.ready(lan::LanRace::Countdown);
        lanStage = LanStage::Wait; lastPanel.clear(); return;
    }
    if (lanStage == LanStage::Wait && lan->access().race.open(lan::LanRace::Countdown)) {
        LOG("LAN_COUNTDOWN");
        lanStage = LanStage::Count; lanPage = LanPage::None;
        menu = pauseSettings = false; menuPage = 0; simulationTime = 0;
        lanClock = double(lan::milliseconds());
        tiltSteering.reset(); menuBeams = {}; lastPanel.clear(); feedback(); return;
    }
    if (!raceField) return;
    if (lanStage == LanStage::Hold) {
        auto at = lan->access();
        if (at.race.open(lan::LanRace::Go)) { at.race.racing(); raceField->holdClock(false); lanStage = LanStage::Run; LOG("LAN_CLOCK_STARTED"); }
    }
    // The host's computer drives on for anybody who has gone.
    if (lanView.host && lanStage != LanStage::Wait)
        for (size_t slot = 0; slot < raceField->size(); ++slot)
            if (raceField->isRemote(slot) && (!lanView.players[slot].active || lanView.players[slot].left)) {
                raceField->takeOver(slot); LOG("LAN_TAKEOVER slot=%zu", slot);
            }
}
// Before each simulation step: where the others are at this moment. The clock follows
// simulated time and leans gently on real time, so frame timing does not shake the pods.
void App::stepLanRace(double dt) {
    if (!lanRacing || !raceField) return;
    const double now = double(lan::milliseconds());
    lanClock += dt * 1000;
    lanClock = std::abs(now - lanClock) > 50 ? now : lanClock + (now - lanClock) * .01;
    for (size_t slot = 0; slot < raceField->size(); ++slot) {
        const auto &p = lanView.pods[slot];
        if (!raceField->isRemote(slot) || !p.at) continue;
        const auto &m = p.transform;
        RemotePod pod;
        pod.forward = normalize(Vec3{m[4], m[5], m[6]}); pod.up = normalize(Vec3{m[8], m[9], m[10]});
        pod.position = {m[12], m[13], m[14]};
        if (!(length(pod.forward) > .5f) || !(length(pod.up) > .5f)) continue;
        pod.speed = p.speed; pod.lapProgress = p.lapProgress; pod.lapProgressMax = p.lapProgressMax;
        pod.completedLaps = p.lapIndex; pod.lapTime = p.lapTime; pod.totalTime = p.totalTime;
        pod.flags0 = p.flags0 & 0x87810; pod.flags1 = p.flags1 & 0x1e840000;
        pod.finished = lanView.players[slot].finished;
        pod.age = std::clamp((lanClock - double(p.at)) * .001, 0., 5.);
        raceField->setRemote(slot, pod);
    }
}
void App::publishLanRace() {
    if (!lanRacing || !raceField || !lan || lanStage == LanStage::Load) return;
    std::vector<std::pair<int, lan::PodState>> driven;
    for (size_t slot = 0; slot < raceField->size(); ++slot) {
        if (raceField->isRemote(slot)) continue;
        const auto &car = raceField->vehicle(slot);
        const auto &score = car.race().score;
        lan::PodState p;
        const Vec3 rows[]{normalize(cross(car.forward, car.up)), car.forward, car.up, car.position};
        for (size_t i = 0; i < 4; ++i) { p.transform[i * 4] = rows[i].x; p.transform[i * 4 + 1] = rows[i].y; p.transform[i * 4 + 2] = rows[i].z; }
        p.transform[15] = 1;
        p.speed = car.speed; p.lapProgress = car.lapGateState().current; p.lapProgressMax = car.lapGateState().maximum;
        p.lap = p.lapIndex = score.completedLaps; p.place = raceField->results()[slot].rank;
        p.lapTime = score.lapTimes[size_t(std::clamp(score.completedLaps, 0, 4))]; p.totalTime = score.totalTime;
        p.computer = int(slot) != raceField->localIndex();
        p.flags0 = car.motionState().speed.flags0; p.flags1 = car.motionState().speed.flags1;
        driven.emplace_back(int(slot), p);
    }
    lan->access().race.publish(driven);
}
void App::lanStarted() {
    if (!lanRacing || lanStage != LanStage::Count) return;
    raceField->holdClock(true); lanStage = LanStage::Hold;
    auto at = lan->access();
    at.race.arm(lan::LanRace::Go); at.race.ready(lan::LanRace::Go);
}
void App::lanLapDone() {
    if (!lanRacing) return;
    const auto &score = vehicle->race().score;
    auto at = lan->access();
    at.race.lapDone(score.completedLaps, score.lapTimes[size_t(std::clamp(score.completedLaps - 1, 0, 4))]);
    if (vehicle->race().finished()) at.race.finish();
}
// Returns false once the race has ended: the menu closes and the usual finish follows.
bool App::lanCoasted(bool wasCountdown) {
    if (wasCountdown && !vehicle->race().countdown()) lanStarted();
    if (vehicle->lapCrossed && !vehicle->race().finished()) lanLapDone();
    if (!vehicle->race().finished()) return true;
    lanLapDone();
    menu = pauseSettings = false; simulationTime = 0; lastPanel.clear();
    return false;
}
void App::leaveLanRace() {
    lanRacing = false; lanStage = LanStage::Load;
    settings.pilot = lanBefore.pilot; trackIndex = lanBefore.track; mirrored = lanBefore.mirrored;
    driving = timedDriving = fieldRacing = false;
    raceResults = resultsStandings = pauseSettings = false; simulationTime = 0;
    careerPage = shopPage = recordsPage = namePage = false;
    reloadTrack = true; loadAttempted = false; placePanel = true;
}
void App::retireLan() {
    if (lan) lan->access().race.quit();
    returnToLanLobby();
}
void App::returnToLanLobby() {
    leaveLanRace();
    if (lan) lan->access().race.backToLobby();
    showLan(LanPage::Lobby);
}
