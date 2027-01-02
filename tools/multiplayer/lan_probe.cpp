// Quest side of the LAN protocol checks, run through adb. racejoin and racehost SECONDS NAME [TRACK]
// go through the lobby and a race, driving a pod that shadows the other player.
//   lan_probe list SECONDS | join SECONDS NAME | host SECONDS NAME    (add "trace" last for packets)
#include "lan_race.hpp"
#include "usb_datagrams.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
using namespace rq::lan;
static uint64_t now() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}
static int race(DirectPlay &play, bool host, const char *name, int track, uint64_t end) {
    LanRace race(play);
    const auto start = now();
    auto stamp = [&] { printf("%6llu ", (unsigned long long)(now() - start)); };
    if (host) { race.host(name, std::string(name) + "s Game", "", now() * 48271u); race.setCourse(track, 1); }
    auto phase = LanRace::Phase::Closed;
    LobbySettings seen;
    seen.track = -1;
    int players = -1, gate = 0;
    uint64_t scan = 0, full = 0, go = 0, log = 0;
    while (now() < end) {
        race.poll(now());
        if (!host && race.phase() == LanRace::Phase::Closed) {
            if (now() > scan) { scan = now() + 500; play.enumerate(); }
            if (!play.sessions().empty()) { stamp(); printf("found %s\n", LanRace::title(play.sessions()[0]).c_str()); race.join(play.sessions()[0], name, ""); }
        }
        if (race.phase() != phase) {
            phase = race.phase();
            stamp(); printf("phase %d %s\n", int(phase), race.error().c_str());
            if (phase == LanRace::Phase::Failed) return 3;
            if (phase == LanRace::Phase::Lobby && !host) race.pick(3);
            gate = 0;
        }
        const auto &s = race.settings();
        if (s.track != seen.track || s.laps != seen.laps || s.pilots != seen.pilots) {
            seen = s;
            stamp(); printf("settings track %d laps %d computer %d pilots %d %d %d\n", s.track, s.laps, s.computerRacers, s.pilots[0], s.pilots[1], s.pilots[2]);
        }
        if (race.playerCount() != players) {
            players = race.playerCount();
            full = now();
            stamp(); printf("players:");
            for (auto &p : race.players()) if (p.active) printf(" %s", p.name.c_str());
            puts("");
        }
        if (host && players > 1 && now() - full > 4000 && race.canStart()) { stamp(); puts("starting"); race.start(); }
        if (phase == LanRace::Phase::Starting || phase == LanRace::Phase::Racing) {
            if (gate == 0) { race.arm(LanRace::Countdown); race.ready(LanRace::Countdown); gate = 1; }
            if (gate == 1 && race.open(LanRace::Countdown)) { stamp(); puts("countdown"); gate = 2; go = now() + 3200; }
            if (gate == 2 && now() > go) { race.arm(LanRace::Go); race.ready(LanRace::Go); race.racing(); gate = 3; }
            if (gate == 3 && race.open(LanRace::Go)) { stamp(); puts("go"); gate = 4; }
            PodState mine;
            for (int i = 0; i < maxRacers; ++i) if (i != race.localSlot() && race.pod(i).at) {
                const auto &o = race.pod(i);
                mine = o;
                for (size_t k = 0; k < 3; ++k) mine.transform[12 + k] += 12 * o.transform[k];
                if (now() > log) { stamp(); printf("pod %d at %.1f %.1f %.1f speed %.1f lap %d %.3f time %.2f flags %x %x\n", i, o.transform[12], o.transform[13], o.transform[14], o.speed, o.lap, o.lapProgress, o.totalTime, o.flags0, o.flags1); }
            }
            if (now() > log) log = now() + 1000;
            if (mine.at) race.publish(mine);
        }
        for (RaceNews n; race.next(n);) { stamp(); printf("news %d slot %d %s %d %.2f\n", int(n.type), n.slot, n.text.c_str(), n.number, n.value); }
        fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    race.leave();
    for (int i = 0; i < 20; ++i) { play.poll(now()); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    return 0;
}
int main(int c, char **v) {
    if (c < 3) return 2;
    const std::string mode = v[1];
    const auto end = now() + uint64_t(atoi(v[2])) * 1000;
    const Guid game{0x84, 0xb5, 0x5f, 0xc9, 0x31, 0xfa, 0xd2, 0x11, 0x90, 0x9d, 0, 0xaa, 0, 0xa3, 0x22, 0xad};
    UdpDatagrams wifi;
    UsbDatagrams usb;
    const bool cable = getenv("USB");
    Datagrams &wire = cable ? static_cast<Datagrams &>(usb) : wifi;
    std::string error;
    if (!(cable ? usb.open(error) : wifi.open(error))) {
        printf("open: %s\n", error.c_str());
        return 1;
    }
    DirectPlay play(wire, game, now() * 2654435761u);
    const auto start = now();
    if (!strcmp(v[c - 1], "trace"))
        play.trace = [&](const std::string &s) { printf("%6llu %s\n", (unsigned long long)(now() - start), s.c_str()); };
    play.poll(now());
    if (mode == "racejoin" || mode == "racehost")
        return race(play, mode == "racehost", c > 3 ? v[3] : "QUEST", c > 4 ? atoi(v[4]) : 16, end);
    const auto name = widen(c > 3 ? v[3] : "QUEST");
    if (mode == "host") {
        SessionInfo s;
        for (size_t i = 0; i < 16; ++i) s.instance[i] = uint8_t(now() * 7919 >> i % 8 * 3) ^ uint8_t(i * 37);
        s.flags = 0xe0c4;
        s.maxPlayers = 20;
        s.idMask = uint32_t(now() * 2654435761u);
        s.name = name + u"'s Game:";
        s.user[0] = 77;
        s.user[2] = 1;
        s.user[3] = 180;
        play.host(s, name);
    }
    auto state = DirectPlay::State::Idle;
    uint64_t scan = 0, beat = 0;
    unsigned got = 0, sent = 0;
    while (now() < end) {
        play.poll(now());
        if (mode != "host" && play.state() == DirectPlay::State::Idle && now() > scan) {
            scan = now() + 1000;
            play.enumerate();
            for (const auto &s : play.sessions())
                printf("session '%s' %u/%u flags %x\n", narrow(s.name).c_str(), s.players, s.maxPlayers, s.flags);
        }
        if (mode == "join" && play.state() == DirectPlay::State::Idle && !play.sessions().empty())
            play.join(play.sessions()[0], name);
        if (play.state() != state) {
            state = play.state();
            printf("%6llu state %d %s\n", (unsigned long long)(now() - start), int(state), play.error().c_str());
            for (const auto &p : play.players())
                printf("   player %08x flags %x '%s'\n", p.first, p.second.flags, narrow(p.second.name).c_str());
            if (state == DirectPlay::State::Failed) return 3;
        }
        Event e;
        while (play.next(e)) {
            ++got;
            if (got < 12 || e.type != Event::Data) {
                printf("%6llu event %d from %08x:", (unsigned long long)(now() - start), int(e.type), e.from);
                for (auto b : e.data) printf("%02x", b);
                puts("");
            }
        }
        if (now() > beat && play.localId()) {
            beat = now() + 500;
            Bytes b(8);
            b[0] = 0x26;
            b[4] = uint8_t(++sent);
            play.send(0, b, sent % 2 == 0);
        }
        fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    printf("sent %u got %u\n", sent, got);
    play.leave();
    for (int i = 0; i < 20; ++i) {
        play.poll(now());
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
