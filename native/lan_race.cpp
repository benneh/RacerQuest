// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lan_race.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace rq::lan {
namespace {
enum Message : uint16_t {
    ChatText = 0x02, RaceEvent = 0x17, PlayerList = 0x20, PlayerName = 0x21, JoinRequest = 0x22, JoinAnswer = 0x24,
    PingAsk = 0x26, PingAnswer = 0x27, Received = 0x28, Dropped = 0x2a, GateArmed = 0x2c, GateReady = 0x2d, GateOpen = 0x2e,
    PodStates = 0x32, PilotPick = 0x33, Roster = 0x36, RaceReset = 0x39, LobbyState = 0x3a, LobbyAsk = 0x3b,
    ReadyAsk = 0x3c, ReadyAnswer = 0x3d
};
constexpr uint32_t code(const char (&t)[5]) {
    return uint32_t(uint8_t(t[0])) << 24 | uint32_t(uint8_t(t[1])) << 16 | uint32_t(uint8_t(t[2])) << 8 | uint8_t(t[3]);
}
constexpr uint32_t localPod = code("Locl"), computerPod = code("AAII");
constexpr uint32_t joinDisabled = 0x20;
constexpr uint64_t podInterval = 32, lobbyInterval = 500;
struct Out {
    Bytes b;
    Out &u16(uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); return *this; }
    Out &u32(uint32_t v) { return u16(v & 0xffff).u16(v >> 16); }
    Out &i32(int32_t v) { return u32(uint32_t(v)); }
    Out &f32(float v) { uint32_t u; std::memcpy(&u, &v, 4); return u32(u); }
    Out &ascii(const std::string &s, size_t size) { // fixed size, always ends in zero
        for (size_t i = 0; i < size; ++i) b.push_back(i < s.size() && i + 1 < size ? uint8_t(s[i]) : 0);
        return *this;
    }
    Out &wide(const std::u16string &s, size_t size) {
        for (size_t i = 0; i < size; ++i) u16(i < s.size() && i + 1 < size ? s[i] : 0);
        return *this;
    }
};
struct In {
    const Bytes &b;
    size_t at = 0;
    bool ok = true;
    uint32_t take(size_t n) {
        if (b.size() - at < n) { ok = false; at = b.size(); return 0; }
        uint32_t v = 0;
        for (size_t i = 0; i < n; ++i) v |= uint32_t(b[at + i]) << 8 * i;
        at += n;
        return v;
    }
    uint32_t u16() { return take(2); }
    uint32_t u32() { return take(4); }
    int32_t i32() { return int32_t(take(4)); }
    float f32() { const auto u = take(4); float v; std::memcpy(&v, &u, 4); return std::isfinite(v) ? v : 0; }
    std::string ascii(size_t n) {
        std::string s;
        bool end = false;
        for (size_t i = 0; i < n; ++i) { const auto c = take(1); end |= !c; if (!end) s += char(c); }
        return s;
    }
    std::u16string wide(size_t n) {
        std::u16string s;
        bool end = false;
        for (size_t i = 0; i < n; ++i) { const auto c = take(2); end |= !c; if (!end) s += char16_t(c); }
        return s;
    }
};
// The original keeps 8-bit names; anything else would show as rubbish there.
std::string plain(const std::string &s, size_t most) {
    std::string out;
    for (const unsigned char c : s) if (out.size() < most && c >= 32 && c < 127) out += char(c);
    return out.empty() ? "PLAYER" : out;
}
bool validSlot(int64_t slot) { return slot >= 0 && slot < maxRacers; }
} // namespace
std::string LanRace::title(const SessionInfo &session) {
    const auto colon = session.name.rfind(u':');
    return narrow(session.name.substr(0, colon));
}
void LanRace::reset() {
    people = {};
    pods = {};
    gates = {};
    lobby = {};
    for (int i = 0; i < maxRacers; ++i) lobby.pilots[size_t(i)] = i;
    news.clear();
    failure.clear();
    hosting = false;
    own = -1;
    server = 0;
    lastReady = 0;
    lobbyAt = podAt = 0;
}
void LanRace::post(RaceNews::Type type, int slot, std::string text) {
    RaceNews n;
    n.type = type;
    n.slot = slot;
    n.text = std::move(text);
    if (news.size() < 200) news.push_back(std::move(n));
}
bool LanRace::next(RaceNews &out) {
    if (news.empty()) return false;
    out = std::move(news.front());
    news.pop_front();
    return true;
}
int LanRace::playerCount() const {
    return int(std::count_if(people.begin(), people.end(), [](const LobbyPlayer &p) { return p.active; }));
}
int LanRace::slotOf(uint32_t id) const {
    for (int i = 0; i < maxRacers; ++i) if (people[size_t(i)].active && people[size_t(i)].id == id) return i;
    return -1;
}
uint32_t LanRace::hostPlayer() const {
    const auto system = net.hostSystemId();
    for (const auto &p : net.players()) if (!p.second.system() && p.second.systemId == system) return p.first;
    return 0;
}
void LanRace::send(uint32_t to, uint16_t type, const Bytes &body, bool reliable) {
    if (!to || to == net.localId()) return;
    Out o;
    o.u16(type).u16(0);
    o.b.insert(o.b.end(), body.begin(), body.end());
    net.send(to, o.b, reliable);
}
void LanRace::everyone(uint16_t type, const Bytes &body, bool reliable) {
    for (const auto &p : people) if (p.active) send(p.id, type, body, reliable);
}
bool LanRace::host(const std::string &player, const std::string &gameName, const std::string &password, uint64_t random) {
    if (stage != Phase::Closed && stage != Phase::Failed) return false;
    reset();
    ownName = plain(player, 15);
    SessionInfo s;
    for (size_t i = 0; i < 16; ++i) { // any unique number will do
        random = random * 6364136223846793005ull + 1442695040888963407ull;
        s.instance[i] = uint8_t(random >> 56);
    }
    s.idMask = uint32_t(random >> 16) | 1;
    s.flags = 0xe0c4;
    s.maxPlayers = maxRacers;
    s.name = widen(plain(gameName, 31) + ":");
    s.user[0] = uint32_t(random >> 40);
    s.user[2] = 1;
    s.user[3] = 180;
    if (!net.host(s, widen(ownName), widen(password))) return false;
    hosting = true;
    own = 0;
    server = net.localId();
    people[0].active = people[0].ready = true;
    people[0].id = server;
    people[0].name = ownName;
    lastReady = 1;
    stage = Phase::Lobby;
    return true;
}
bool LanRace::join(const SessionInfo &session, const std::string &player, const std::string &password) {
    if (stage != Phase::Closed && stage != Phase::Failed) return false;
    reset();
    ownName = plain(player, 15);
    if (!net.join(session, widen(ownName), widen(password))) return false;
    stage = Phase::Joining;
    joinAt = 0;
    return true;
}
void LanRace::leave() {
    if (stage == Phase::Starting || stage == Phase::Racing) quit();
    net.leave();
    reset();
    stage = Phase::Closed;
}
void LanRace::setOpen(bool open) {
    if (!hosting) return;
    auto s = net.session();
    s.flags = open ? s.flags & ~joinDisabled : s.flags | joinDisabled;
    net.updateSession(s);
}
void LanRace::sendLobby() {
    Out o;
    for (const auto v : lobby.pilots) o.i32(v);
    o.i32(lobby.track).i32(lobby.computerRacers).i32(lobby.laps).i32(lobby.reserved);
    everyone(LobbyState, o.b, false); // repeated twice a second
}
void LanRace::sendReady(int32_t value) {
    lastReady = value;
    if (!validSlot(own)) return;
    people[size_t(own)].ready = value;
    if (!hosting) send(server, ReadyAnswer, Out().i32(own).i32(value).b);
}
void LanRace::sendPlayers(uint32_t to) {
    int count = 0;
    for (int i = 0; i < maxRacers; ++i) if (people[size_t(i)].active) count = i + 1;
    Out o;
    o.u32(server).u16(uint32_t(count));
    for (int i = 0; i < count; ++i) {
        const auto &p = people[size_t(i)];
        o.u32(p.active ? 5 : 0);
        if (p.active) o.ascii(p.name, 16).ascii({}, 16).u32(p.id).u32(0);
    }
    if (to) send(to, PlayerList, o.b);
    else everyone(PlayerList, o.b);
}
void LanRace::pick(int pilot) {
    if (!validSlot(own) || pilot < 0) return;
    lobby.pilots[size_t(own)] = pilot;
    if (hosting) sendLobby();
    else send(server, PilotPick, Out().i32(own).i32(pilot).b);
}
void LanRace::setCourse(int track, int laps) {
    if (!hosting || stage != Phase::Lobby) return;
    lobby.track = track;
    lobby.laps = std::clamp(laps, 1, 5);
    sendLobby();
}
void LanRace::chat(const std::string &text) {
    if (stage == Phase::Closed || stage == Phase::Joining || stage == Phase::Failed || text.empty()) return;
    const auto line = ownName + " says '" + plain(text, 90) + "'";
    everyone(ChatText, Out().u32(0).u32(0).u32(uint32_t(line.size() + 1)).ascii(line, line.size() + 1).b);
    post(RaceNews::Chat, own, line);
}
bool LanRace::canStart() const {
    if (!hosting || stage != Phase::Lobby) return false;
    return std::all_of(people.begin(), people.end(), [](const LobbyPlayer &p) { return !p.active || p.ready; });
}
bool LanRace::start() {
    if (!canStart()) return false;
    setOpen(false);
    sendLobby();
    for (auto &p : people) p.finished = p.left = false;
    pods = {};
    everyone(RaceReset, {});
    lastReady = 0;
    stage = Phase::Starting;
    return true;
}
void LanRace::arm(Gate gate) {
    gates[gate] = {};
    gates[gate].state = 1;
    gates[gate].since = clock;
    if (hosting) everyone(GateArmed, Out().i32(gate).b);
}
void LanRace::ready(Gate gate) {
    auto &g = gates[gate];
    if (g.state != 1 || g.told || !validSlot(own)) return;
    g.told = true;
    g.mask |= 1u << own;
    if (!hosting) send(server, GateReady, Out().i32(gate).i32(own).i32(1).b);
    checkGate(gate);
}
void LanRace::checkGate(int gate) {
    auto &g = gates[size_t(gate)];
    if (!hosting || g.state != 1) return;
    for (int i = 0; i < maxRacers; ++i) if (people[size_t(i)].active && !(g.mask & 1u << i)) return;
    g.state = 2;
    everyone(GateOpen, Out().i32(gate).i32(1).u32(g.mask).b);
}
Bytes LanRace::encodePods(const std::vector<std::pair<int, PodState>> &pods) {
    Out o;
    o.u32(uint32_t(pods.size()));
    for (const auto &entry : pods) {
        const auto &p = entry.second;
        o.i32(entry.first);
        for (size_t column = 0; column < 4; ++column)
            for (size_t row = 0; row < 4; ++row) o.f32(p.transform[row * 4 + column]);
        o.f32(p.speed).f32(p.lapProgress).f32(p.lapProgressMax).i32(p.lap).i32(p.place).i32(p.lapIndex)
            .f32(p.lapTime).f32(p.totalTime).u32(p.computer ? computerPod : localPod)
            .u32(p.flags0 & 0x87810).u32(p.flags1 & 0x1e840000);
    }
    return o.b;
}
bool LanRace::decodePods(const uint8_t *data, size_t size, std::vector<std::pair<int, PodState>> &out) {
    const Bytes copy(data, data + size);
    In in{copy};
    const auto count = in.u32();
    if (!in.ok || count > maxRacers || size < 4 + size_t(count) * 112) return false;
    for (uint32_t i = 0; i < count; ++i) {
        PodState p;
        const auto slot = in.i32();
        for (size_t column = 0; column < 4; ++column)
            for (size_t row = 0; row < 4; ++row) p.transform[row * 4 + column] = in.f32();
        p.speed = in.f32();
        p.lapProgress = in.f32();
        p.lapProgressMax = in.f32();
        p.lap = in.i32();
        p.place = in.i32();
        p.lapIndex = in.i32();
        p.lapTime = in.f32();
        p.totalTime = in.f32();
        p.computer = in.u32() == computerPod;
        p.flags0 = in.u32();
        p.flags1 = in.u32();
        if (validSlot(slot)) out.emplace_back(slot, p);
    }
    return in.ok;
}
void LanRace::publish(const std::vector<std::pair<int, PodState>> &driven) {
    if ((stage != Phase::Starting && stage != Phase::Racing) || !validSlot(own) || clock < podAt) return;
    podAt = clock + podInterval;
    for (const auto &entry : driven) {
        if (!validSlot(entry.first)) return;
        auto &p = pods[size_t(entry.first)];
        p = entry.second;
        p.at = clock;
    }
    everyone(PodStates, encodePods(driven), false);
}
void LanRace::event(uint32_t what, const Bytes &arguments) {
    if (!validSlot(own)) return;
    Out o;
    o.i32(own).u32(what);
    o.b.insert(o.b.end(), arguments.begin(), arguments.end());
    everyone(RaceEvent, o.b);
}
void LanRace::lapDone(int lap, float seconds) { event(code("plap"), Out().i32(lap).f32(seconds).b); }
void LanRace::finish() {
    if (!validSlot(own) || people[size_t(own)].finished) return;
    people[size_t(own)].finished = true;
    event(code("fini"), {});
}
void LanRace::quit() {
    if (!validSlot(own) || people[size_t(own)].left) return;
    people[size_t(own)].left = true;
    event(code("quit"), {});
}
void LanRace::parked(int slot) { event(code("hell"), Out().i32(slot).b); }
void LanRace::taunt(int bank, float a, float b) { event(code("taun"), Out().i32(bank).f32(a).f32(b).b); }
void LanRace::trigger(int a, int b) { event(code("trig"), Out().i32(a).i32(b).b); }
void LanRace::flame(int slot) { event(code("flam"), Out().i32(slot).b); }
void LanRace::backToLobby() {
    if (stage != Phase::Starting && stage != Phase::Racing) return;
    stage = Phase::Lobby;
    gates = {};
    for (auto &p : people) p.finished = p.left = p.ready = false;
    setOpen(true);
    sendReady(1);
    if (hosting) sendLobby();
    else send(server, LobbyAsk, Out().i32(own).b);
}
// A newcomer asks the host for a place. The reply and the new list go to everyone.
void LanRace::joined(uint32_t from, const Bytes &data) {
    if (!hosting || !net.players().count(from)) return;
    const auto known = slotOf(from);
    In in{data, 4};
    const auto name = plain(narrow(in.wide(16)), 15);
    if (!in.ok) return;
    if (known >= 0) {
        send(from, PlayerName, Out().i32(known).u32(from).wide(widen(people[size_t(known)].name), 16).b);
        sendPlayers(from);
        return;
    }
    int slot = 0;
    while (slot < maxRacers && people[size_t(slot)].active) ++slot;
    if (slot == maxRacers || stage != Phase::Lobby) {
        send(from, JoinAnswer, Out().i32(slot == maxRacers ? 5 : 1).f32(0).b);
        return;
    }
    auto &p = people[size_t(slot)];
    p = {};
    p.active = true;
    p.id = from;
    p.name = name;
    send(from, JoinAnswer, Out().i32(0).f32(0.25f).b);
    sendPlayers(0);
    post(RaceNews::Joined, slot, name);
}
void LanRace::message(uint32_t from, const Bytes &data) {
    if (data.size() < 4) return;
    In in{data};
    const auto type = in.u16(), sequence = in.u16();
    const auto sender = slotOf(from);
    if (sequence) send(from, Received, Out().u16(sequence).b, false);
    if (sender < 0 && type != PlayerList && type != JoinRequest && type != PlayerName && from != server) return;
    switch (type) {
    case ChatText: {
        in.u32();
        in.u32();
        const auto size = std::min<uint32_t>(in.u32(), 128);
        const auto text = in.ascii(std::min<size_t>(size, data.size() - in.at));
        if (in.ok && !text.empty()) post(RaceNews::Chat, sender, plain(text, 127));
        return;
    }
    case JoinRequest: joined(from, data); return;
    case JoinAnswer: {
        const auto result = in.i32();
        if (stage == Phase::Joining && in.ok && result) {
            net.leave();
            failure = result == 5 ? "That game is full" : "That game has already started";
            stage = Phase::Failed;
        }
        return;
    }
    case PlayerList: {
        if (hosting || (server && from != server)) return;
        const auto hostId = in.u32(), count = in.u16();
        if (count > maxRacers) return;
        std::array<LobbyPlayer, maxRacers> list{};
        int me = -1;
        for (uint32_t i = 0; i < count; ++i) {
            const auto flags = in.u32();
            if (!(flags & 4)) continue;
            auto &p = list[i];
            p.name = plain(in.ascii(16), 15);
            in.ascii(16);
            p.id = in.u32();
            in.u32();
            p.active = flags & 1;
            const auto old = slotOf(p.id);
            if (old >= 0) {
                p.ready = people[size_t(old)].ready;
                p.finished = people[size_t(old)].finished;
                p.left = people[size_t(old)].left;
            }
            if (p.active && p.id == net.localId()) me = int(i);
        }
        if (!in.ok || me < 0) return;
        people = list;
        own = me;
        server = hostId;
        if (stage == Phase::Joining) {
            stage = Phase::Lobby;
            send(server, LobbyAsk, Out().i32(own).b);
            sendReady(1);
        }
        return;
    }
    case PlayerName: {
        const auto slot = in.i32();
        const auto id = in.u32();
        if (in.ok && validSlot(slot) && people[size_t(slot)].id == id) people[size_t(slot)].name = plain(narrow(in.wide(16)), 15);
        return;
    }
    case PingAsk: {
        auto b = data;
        b.erase(b.begin(), b.begin() + 4);
        if (b.size() <= 16) send(from, PingAnswer, b, false);
        return;
    }
    case Dropped:
        if (from == server && in.u32() == net.localId()) {
            net.leave();
            failure = "The host has removed you from the game";
            stage = Phase::Failed;
        }
        return;
    case GateArmed: {
        const auto gate = in.i32();
        if (hosting || from != server || gate < 1 || gate > 2) return;
        if (gate == Go && gates[Countdown].state == 1) gates[Countdown].state = 2; // they have moved on
        if (gates[size_t(gate)].state == 1 && gates[size_t(gate)].told)
            send(server, GateReady, Out().i32(gate).i32(own).i32(1).b);
        return;
    }
    case GateReady: {
        const auto gate = in.i32(), slot = in.i32(), on = in.i32();
        if (!hosting || !in.ok || gate < 1 || gate > 2 || slot != sender || gates[size_t(gate)].state != 1) return;
        if (on) gates[size_t(gate)].mask |= 1u << slot;
        else gates[size_t(gate)].mask &= ~(1u << slot);
        checkGate(gate);
        return;
    }
    case GateOpen: {
        const auto gate = in.i32();
        if (!hosting && from == server && gate >= 1 && gate <= 2 && gates[size_t(gate)].state == 1) gates[size_t(gate)].state = 2;
        return;
    }
    case PodStates: {
        std::vector<std::pair<int, PodState>> list;
        if (!decodePods(data.data() + 4, data.size() - 4, list)) return;
        for (auto &entry : list) {
            // A machine speaks for its own pod; only the host also speaks for abandoned ones.
            if (entry.first == own || (entry.first != sender && from != server)) continue;
            entry.second.at = std::max<uint64_t>(clock, 1);
            pods[size_t(entry.first)] = entry.second;
        }
        return;
    }
    case PilotPick: {
        const auto slot = in.i32(), pilot = in.i32();
        if (!hosting || !in.ok || slot != sender || pilot < 0 || pilot > 64) return;
        lobby.pilots[size_t(slot)] = pilot;
        return;
    }
    case LobbyState: {
        if (hosting || from != server || data.size() < 100) return;
        LobbySettings s;
        for (auto &v : s.pilots) v = in.i32();
        s.track = in.i32();
        s.computerRacers = in.i32();
        s.laps = std::clamp(in.i32(), 1, 5);
        s.reserved = in.i32();
        if (stage == Phase::Lobby || stage == Phase::Joining) lobby = s;
        return;
    }
    case LobbyAsk:
        if (hosting) sendLobby();
        return;
    case ReadyAsk:
        if (!hosting && from == server) sendReady(lastReady);
        return;
    case ReadyAnswer: {
        const auto slot = in.i32(), value = in.i32();
        if (hosting && in.ok && slot == sender) people[size_t(slot)].ready = value;
        return;
    }
    case RaceReset:
        if (hosting || from != server || stage != Phase::Lobby) return;
        for (auto &p : people) p.finished = p.left = false;
        pods = {};
        gates = {};
        sendReady(0);
        stage = Phase::Starting;
        return;
    case RaceEvent: {
        const auto slot = in.i32();
        const auto what = in.u32();
        if (!in.ok || slot != sender || sender < 0) return;
        auto &p = people[size_t(slot)];
        RaceNews n;
        n.slot = slot;
        if (what == code("fini")) { p.finished = true; n.type = RaceNews::Finished; }
        else if (what == code("quit")) { p.left = true; n.type = RaceNews::Left; }
        else if (what == code("plap")) { n.type = RaceNews::LapDone; n.number = in.i32(); n.value = in.f32(); }
        else if (what == code("hell")) { n.type = RaceNews::Parked; n.number = in.i32(); }
        else if (what == code("taun")) { n.type = RaceNews::Taunt; n.number = in.i32(); n.value = in.f32(); n.value2 = in.f32(); }
        else if (what == code("trig")) { n.type = RaceNews::Trigger; n.number = in.i32(); n.value = float(in.i32()); }
        else if (what == code("flam")) { n.type = RaceNews::Flame; n.number = in.i32(); }
        else return;
        if (in.ok && news.size() < 200) news.push_back(n);
        return;
    }
    default: return;
    }
}
void LanRace::poll(uint64_t now) {
    clock = now;
    net.poll(now);
    if (stage == Phase::Closed) return;
    Event e;
    while (net.next(e)) {
        switch (e.type) {
        case Event::Data: message(e.from, e.data); break;
        case Event::PlayerAdded: break; // it introduces itself with a join request
        case Event::PlayerLeft: {
            const auto slot = slotOf(e.from);
            if (slot < 0) break;
            auto &p = people[size_t(slot)];
            post(RaceNews::Left, slot, p.name);
            p.active = false;
            p.left = true;
            for (const int gate : {1, 2}) checkGate(gate);
            break;
        }
        case Event::BecameHost:
            hosting = true;
            server = net.localId();
            post(RaceNews::NewHost, own, ownName);
            for (const int gate : {1, 2}) checkGate(gate);
            if (stage == Phase::Lobby) sendLobby();
            break;
        case Event::SessionLost: break; // the state below says so
        }
        if (stage == Phase::Failed) return;
    }
    if (net.state() == DirectPlay::State::Failed) {
        failure = net.error();
        stage = Phase::Failed;
        return;
    }
    if (stage == Phase::Joining && net.state() == DirectPlay::State::Joined && now >= joinAt) {
        joinAt = now + 1000;
        server = hostPlayer();
        send(server, JoinRequest, Out().wide(widen(ownName), 16).wide({}, 32).u32(0).b);
    }
    // The host also changes hands when the old one leaves.
    if (!hosting && stage != Phase::Joining) if (const auto h = hostPlayer()) server = h;
    // The original says each thing once. If its start signal is lost, do not hold our clock for ever.
    if (!hosting && gates[Go].state == 1 && gates[Go].told && now - gates[Go].since > 3000) gates[Go].state = 2;
    if (hosting && stage == Phase::Lobby && now >= lobbyAt) {
        lobbyAt = now + lobbyInterval;
        sendLobby();
        everyone(ReadyAsk, {}, false);
    }
}
} // namespace rq::lan
