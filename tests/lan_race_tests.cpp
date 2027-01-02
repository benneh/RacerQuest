// SPDX-License-Identifier: AGPL-3.0-or-later
// Several machines on a simulated network, with lost, repeated and reordered datagrams.
#include "../native/lan_race.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
using namespace rq::lan;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d failed: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)
struct Network {
    struct Packet { uint64_t due; Endpoint from; Bytes data; };
    std::map<uint32_t, std::vector<Packet>> boxes;
    std::mt19937 random;
    double loss = 0;
    uint64_t now = 1000;
    void put(uint32_t from, uint32_t to, const Bytes &data) {
        const int copies = loss > 0 && random() % 20 == 0 ? 2 : 1;
        for (int i = 0; i < copies; ++i)
            if (random() / double(random.max()) >= loss)
                boxes[to].push_back({now + 1 + (loss > 0 ? random() % 20 : 0), {from, 1}, data});
    }
};
struct Port final : Datagrams {
    Network &net;
    uint32_t ip;
    Port(Network &net, uint32_t ip) : net(net), ip(ip) { net.boxes[ip]; }
    bool send(const Endpoint &to, const Bytes &data) override { net.put(ip, to.ip, data); return true; }
    bool broadcast(const Bytes &data) override { for (auto &b : net.boxes) net.put(ip, b.first, data); return true; }
    bool receive(Endpoint &from, Bytes &data) override {
        auto &box = net.boxes[ip];
        for (auto i = box.begin(); i != box.end(); ++i) if (i->due <= net.now) {
            from = i->from;
            data = i->data;
            box.erase(i);
            return true;
        }
        return false;
    }
};
struct Machine {
    Port port;
    DirectPlay play;
    LanRace race;
    Machine(Network &n, uint32_t ip) : port(n, ip), play(port, LanRace::game, ip * 977u), race(play) {}
};
static std::deque<std::string> history;
static unsigned run_ = 0;
struct World {
    Network net;
    std::vector<std::unique_ptr<Machine>> all;
    Machine &add() { all.push_back(std::make_unique<Machine>(net, uint32_t(all.size() + 1)));
        all.back()->play.trace = [this, n = all.size()](const std::string &s) {
            history.push_back(std::to_string(net.now) + " " + std::to_string(n) + " " + s.substr(0, 90));
            if (history.size() > 60000) history.pop_front();
        };
        return *all.back(); }
    void run(uint64_t ms) {
        for (uint64_t i = 0; i < ms; i += 4) { net.now += 4; for (auto &m : all) m->race.poll(net.now); }
    }
    template <class F> void until(F f, uint64_t most = 15000, int line = __builtin_LINE()) {
        for (uint64_t i = 0; i < most; i += 4) { if (f()) return; run(4); }
        std::printf("gave up waiting at line %d, loss %g, run %u\n", line, net.loss, run_);
        for (auto &m : all) std::printf("  phase %d host %d players %d error %s\n", int(m->race.phase()), m->race.isHost(), m->race.playerCount(), m->race.error().c_str());
        if (getenv("TRACE")) for (auto &s : history) std::puts(s.c_str());
        std::exit(1);
    }
};
static void meet(World &w, Machine &host, Machine &guest, const char *name, const char *password = "") {
    guest.play.clearSessions();
    w.until([&] { if (w.net.now % 200 == 0) guest.play.enumerate(widen(password)); return !guest.play.sessions().empty(); });
    CHECK(LanRace::title(guest.play.sessions()[0]) == "Ben's Game");
    CHECK(guest.race.join(guest.play.sessions()[0], name, password));
    w.until([&] { return guest.race.phase() != LanRace::Phase::Joining; });
    (void)host;
}
static void wholeRace(double loss, unsigned seed = 7) {
    World w;
    w.net.random.seed(run_ = seed);
    history.clear();
    w.net.loss = loss;
    auto &a = w.add(), &b = w.add(), &c = w.add();
    CHECK(a.race.host("QUEST", "Ben's Game", "", 42));
    meet(w, a, b, "PC");
    CHECK(b.race.phase() == LanRace::Phase::Lobby);
    meet(w, a, c, "THIRD");
    CHECK(c.race.phase() == LanRace::Phase::Lobby);
    CHECK(a.race.localSlot() == 0 && b.race.localSlot() == 1 && c.race.localSlot() == 2);
    w.until([&] { return a.race.playerCount() == 3 && b.race.playerCount() == 3; });
    CHECK(b.race.players()[2].name == "THIRD" && a.race.players()[1].name == "PC");
    b.race.pick(11);
    a.race.setCourse(16, 2);
    w.until([&] { return c.race.settings().track == 16 && c.race.settings().laps == 2 && c.race.settings().pilots[1] == 11; });
    b.race.chat("hello");
    w.until([&] { RaceNews n; while (a.race.next(n)) if (n.type == RaceNews::Chat) return n.text == "PC says 'hello'"; return false; });
    w.until([&] { return a.race.canStart(); });
    CHECK(!b.race.start() && a.race.start());
    w.until([&] { return b.race.phase() == LanRace::Phase::Starting && c.race.phase() == LanRace::Phase::Starting; });
    // Machines finish loading at different times; nobody passes a gate early.
    Machine *order[] = {&b, &a, &c};
    for (const auto gate : {LanRace::Countdown, LanRace::Go}) {
        for (auto *m : order) {
            for (auto *n : order) if (n != m) CHECK(n->race.phase() == LanRace::Phase::Starting);
            m->race.arm(gate);
            m->race.ready(gate);
            if (m != &c) { w.run(300); CHECK(!m->race.open(gate)); }
        }
        w.until([&] { return a.race.open(gate) && b.race.open(gate) && c.race.open(gate); });
    }
    for (auto *m : order) m->race.racing();
    PodState p;
    for (size_t i = 0; i < 16; ++i) p.transform[i] = float(i) * 1.5f;
    p.speed = 321;
    p.lap = 1;
    const auto before = a.race.pod(1).at;
    for (int i = 0; i < 250; ++i) { b.race.publish(p); w.run(4); }
    CHECK(a.race.pod(1).at > before && a.race.pod(1).transform == p.transform && a.race.pod(1).speed == 321 && !a.race.pod(1).computer);
    if (c.race.pod(1).lap != 1) {
        std::printf("run %u loss %g: third machine sees nothing from the second\n", run_, loss);
        for (auto *m : {&a, &b, &c}) {
            for (auto &q : m->play.players()) std::printf("  %08x flags %x at %02x%02x\n", q.first, q.second.flags, q.second.at.raw[4], q.second.at.raw[9]);
            for (auto &q : m->race.players()) if (q.active) std::printf("    %s %08x\n", q.name.c_str(), q.id);
        }
        if (getenv("TRACE")) for (auto &s : history) std::puts(s.c_str());
    }
    CHECK(c.race.pod(1).lap == 1 && !a.race.pod(2).at);
    b.race.lapDone(1, 61.5f);
    b.race.finish();
    w.until([&] { return a.race.players()[1].finished && c.race.players()[1].finished; });
    bool lap = false;
    for (RaceNews n; a.race.next(n);) lap |= n.type == RaceNews::LapDone && n.number == 1 && n.value == 61.5f;
    CHECK(lap);
    a.race.finish();
    c.race.quit();
    w.until([&] { return a.race.players()[2].left; });
    for (auto *m : order) m->race.backToLobby();
    w.until([&] { return a.race.canStart() && b.race.phase() == LanRace::Phase::Lobby; });
    CHECK(a.race.start()); // a second race works too
    w.until([&] { return b.race.phase() == LanRace::Phase::Starting && c.race.phase() == LanRace::Phase::Starting; });
    for (auto *m : order) m->race.backToLobby();
    w.run(1000);
    b.race.leave(); // the last shutdown messages are not waited for
    w.until([&] { return a.race.playerCount() == 2; }, 45000);
    a.race.leave(); // the host goes, so the other machine takes over
    w.until([&] { return c.race.isHost(); }, 45000);
    auto &d = w.add();
    meet(w, c, d, "LATE");
    w.until([&] { return d.race.phase() == LanRace::Phase::Lobby && c.race.playerCount() == 2; });
}
static void refusals() {
    World w;
    auto &a = w.add(), &b = w.add(), &c = w.add();
    CHECK(a.race.host("QUEST", "Ben's Game", "secret", 9));
    meet(w, a, b, "PC", "secret");
    CHECK(b.race.phase() == LanRace::Phase::Lobby);
    const auto session = b.play.session();
    CHECK(c.race.join(session, "WRONG", "guess"));
    w.until([&] { return c.race.phase() == LanRace::Phase::Failed; });
    CHECK(c.race.error() == "Wrong password");
    w.until([&] { return a.race.canStart(); });
    CHECK(a.race.start());
    CHECK(c.race.join(session, "LATE", "secret"));
    w.until([&] { return c.race.phase() == LanRace::Phase::Failed; });
}
static void rubbish() { // nothing that arrives may crash or put a pod where its owner did not
    World w;
    auto &a = w.add(), &b = w.add();
    CHECK(a.race.host("QUEST", "Ben's Game", "", 5));
    meet(w, a, b, "PC");
    std::mt19937 r{3};
    for (int i = 0; i < 20000; ++i) {
        Bytes m(r() % 140);
        for (auto &v : m) v = uint8_t(r());
        if (m.size() > 3) { m[0] = uint8_t(r() % 64); m[1] = m[2] = m[3] = 0; }
        b.play.send(a.play.localId(), m);
        if (i % 4 == 0) { // and straight onto the wire
            auto raw = m;
            if (raw.size() > 27 && r() % 2) { raw[25] = 0; raw[26] = uint8_t(raw.size() - 27); }
            w.net.put(2, 1, raw);
        }
        if (i % 50 == 0) w.run(4);
    }
    CHECK(!a.race.pod(0).at);
    Bytes b1 = LanRace::encodePods({{1, {}}, {3, {}}});
    std::vector<std::pair<int, PodState>> out;
    CHECK(b1.size() == 4 + 2 * 112 && LanRace::decodePods(b1.data(), b1.size(), out) && out.size() == 2);
    CHECK(!LanRace::decodePods(b1.data(), b1.size() - 1, out));
}
int main() {
    wholeRace(0);
    for (unsigned seed = 0; seed < 150; ++seed) wholeRace(seed % 3 ? 0.02 : 0.1, seed);
    refusals();
    rubbish();
    std::puts("LAN race tests passed");
}
