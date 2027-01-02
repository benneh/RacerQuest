// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lan_directplay.hpp"
#include <algorithm>
#include <cstring>
#if defined(__ANDROID__) || defined(__linux__)
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
#include <unistd.h>
#define RQ_LAN_SOCKETS 1
#endif
namespace rq::lan {
namespace {
enum Command : uint16_t {
    EnumSessionsReply = 1, EnumSessions = 2, RequestPlayerId = 5, RequestPlayerReply = 7, CreatePlayer = 8,
    DeletePlayer = 11, AddForwardRequest = 0x13, Packet = 0x15, Ping = 0x16, PingReply = 0x17, YouAreDead = 0x18,
    SessionChanged = 0x1a, AddForwardReply = 0x24, SuperEnumReply = 0x29, AddForward = 0x2e, AddForwardAck = 0x2f,
    Packet2Data = 0x30, Packet2Ack = 0x31, IAmNameServer = 0x35, CreatePlayerVerify = 0x38
};
enum Frame : uint8_t { Reliable = 1, Ack = 2, AskAck = 4, End = 8, Start = 0x10, Data = 0x20, Extended = 0x80 };
constexpr uint16_t dialect = 14;
constexpr uint32_t noNewPlayers = 0x8877014a, badPassword = 0x88770154;
constexpr uint32_t newPlayersDisabled = 1, migrateHost = 4, joinDisabled = 0x20, passwordNeeded = 0x400;
constexpr uint16_t enumerationSocket = 0xa57f; // as on the wire
constexpr size_t maximumFrame = 1024;
struct Writer {
    Bytes b;
    Writer &u8(uint32_t v) { b.push_back(uint8_t(v)); return *this; }
    Writer &u16(uint32_t v) { return u8(v).u8(v >> 8); }
    Writer &u32(uint32_t v) { return u16(v).u16(v >> 16); }
    Writer &bytes(const Bytes &v) { b.insert(b.end(), v.begin(), v.end()); return *this; }
    template <size_t N> Writer &bytes(const std::array<uint8_t, N> &v) { b.insert(b.end(), v.begin(), v.end()); return *this; }
    Writer &text(const std::u16string &s) { for (auto c : s) u16(c); return u16(0); }
    Writer &index(uint32_t v) { while (v > 127) { u8((v & 127) | 128); v >>= 7; } return u8(v); }
};
// Every read is checked: this parses data from the network.
struct Reader {
    const Bytes &b;
    size_t at = 0;
    bool ok = true;
    bool need(size_t n) { if (!ok || at > b.size() || b.size() - at < n) ok = false; return ok; }
    uint8_t u8() { return need(1) ? b[at++] : uint8_t(0); }
    uint16_t u16() { const uint16_t v = u8(); return uint16_t(v | u8() << 8); }
    uint32_t u32() { const uint32_t v = u16(); return v | uint32_t(u16()) << 16; }
    template <size_t N> std::array<uint8_t, N> array() {
        std::array<uint8_t, N> v{};
        if (need(N)) { std::copy_n(b.data() + at, N, v.begin()); at += N; }
        return v;
    }
    Bytes bytes(size_t n) { Bytes v; if (need(n)) { v.assign(b.data() + at, b.data() + at + n); at += n; } return v; }
    std::u16string text() {
        std::u16string s;
        while (ok) { const auto c = u16(); if (!ok || !c) break; s += char16_t(c); }
        return s;
    }
    uint32_t sized(unsigned kind) { return kind == 1 ? u8() : kind == 2 ? u16() : kind == 3 ? u32() : 0; }
};
void describe(Writer &w, const SessionInfo &s) {
    w.u32(0x50).u32(s.flags).bytes(s.instance).bytes(s.application).u32(s.maxPlayers).u32(s.players)
        .u32(0).u32(0).u32(s.idMask).u32(0);
    for (auto v : s.user) w.u32(v);
}
SessionInfo described(Reader &r) {
    SessionInfo s;
    if (r.u32() != 0x50) r.ok = false;
    s.flags = r.u32();
    s.instance = r.array<16>();
    s.application = r.array<16>();
    s.maxPlayers = r.u32();
    s.players = r.u32();
    r.u32(); r.u32();
    s.idMask = r.u32();
    r.u32();
    for (auto &v : s.user) v = r.u32();
    return s;
}
Bytes packed(const PlayerInfo &p) {
    const auto text = p.name.empty() ? 0u : unsigned(p.name.size() * 2 + 2);
    Writer w;
    w.u32(uint32_t(48 + text + p.address.size())).u32(p.flags).u32(p.id).u32(text).u32(0)
        .u32(uint32_t(p.address.size())).u32(0).u32(0).u32(p.systemId).u32(48).u32(p.version).u32(0);
    if (text) w.text(p.name);
    return w.bytes(p.address).b;
}
PlayerInfo unpacked(Reader &r) {
    PlayerInfo p;
    const auto start = r.at;
    r.u32();
    p.flags = r.u32();
    p.id = r.u32();
    const auto shortName = r.u32(), longName = r.u32(), address = r.u32(), data = r.u32();
    r.u32();
    p.systemId = r.u32();
    const auto fixed = r.u32();
    p.version = r.u32();
    if (fixed < 44 || fixed > 64) r.ok = false;
    if (r.ok) r.at = start + fixed;
    if (shortName && r.need(shortName)) { const auto end = r.at + shortName; p.name = r.text(); r.at = end; }
    r.bytes(longName);
    p.address = r.bytes(address);
    r.bytes(data);
    return p;
}
std::string hex(const Bytes &b) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (auto v : b) { s += d[v >> 4]; s += d[v & 15]; }
    return s;
}
IpxAddress fromSockaddr(const Bytes &b) { // family, net, node, socket
    IpxAddress a;
    if (b.size() >= 14) std::copy_n(b.data() + 2, 12, a.raw.begin());
    return a;
}
Bytes commandBytes(uint16_t type, const Bytes &body) {
    return Writer().u8('p').u8('l').u8('a').u8('y').u16(type).u16(dialect).bytes(body).b;
}
bool isCommand(const Bytes &b) { return b.size() >= 8 && !std::memcmp(b.data(), "play", 4); }
} // namespace

DirectPlay::DirectPlay(Datagrams &wire, Guid application, uint64_t nodeSeed) : wire(wire), app(application) {
    self.raw = {0, 0, 0, 1, 2};
    for (size_t i = 0; i < 5; ++i) self.raw[5 + i] = uint8_t(nodeSeed >> i * 8);
    self.raw[10] = 0x04;
    self.raw[11] = 0x02;
}
void DirectPlay::raw(const IpxAddress &to, const Bytes &data) {
    Writer w;
    w.u8(0).bytes(to.raw).bytes(self.raw).u8(uint32_t(data.size() >> 8)).u8(uint32_t(data.size())).bytes(data);
    const auto known = endpoints.find(to);
    if (known != endpoints.end()) wire.send(known->second, w.b);
    else wire.broadcast(w.b);
}
void DirectPlay::control(const IpxAddress &to, uint16_t type, const Bytes &body) {
    const auto b = commandBytes(type, body);
    if (trace) log("> cmd " + std::to_string(type) + " " + hex(b));
    raw(to, b);
}
void DirectPlay::controlTo(uint32_t target, uint16_t type, const Bytes &body) {
    if (!table.count(target)) return;
    const auto b = commandBytes(type, body);
    if (trace) log("> sys " + std::to_string(type) + " " + hex(b));
    frames(systemId, target, b, true);
}
void DirectPlay::enumerate(const std::u16string &password) {
    IpxAddress everyone;
    everyone.raw = {0, 0, 0, 1, 255, 255, 255, 255, 255, 255, uint8_t(enumerationSocket >> 8), uint8_t(enumerationSocket & 255)};
    Writer w;
    // Like the original, ask for games with a password as well (0x41: available, password required).
    w.bytes(app).u32(password.empty() ? 0 : 32).u32(0x41);
    found.erase(std::remove_if(found.begin(), found.end(), [&](const SessionInfo &s) { return clock > s.heard + 4000; }), found.end());
    if (!password.empty()) w.text(password);
    control(everyone, EnumSessions, w.b);
}
bool DirectPlay::join(const SessionInfo &session, std::u16string name, std::u16string password) {
    if (status != State::Idle && status != State::Failed) return false;
    clear();
    current = session;
    ownName = std::move(name);
    secret = std::move(password);
    status = State::Joining;
    step = 1;
    retry = Writer().u32(1 | 8).b; // a system player, local to the sender
    retryAt = 0;
    deadline = clock + 10000;
    return true;
}
void DirectPlay::clear() {
    table.clear(); links.clear(); large.clear(); joiners.clear(); heard.clear(); events.clear();
    failure.clear();
    systemId = playerId = 0;
    step = 0;
    unique = 0;
}
std::u16string widen(const std::string &s) {
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i++]);
        unsigned v = c, more = 0;
        if (c >= 0xf0) { v = '?'; while (i < s.size() && (uint8_t(s[i]) & 0xc0) == 0x80) ++i; }
        else if (c >= 0xe0) { v = c & 15; more = 2; }
        else if (c >= 0xc0) { v = c & 31; more = 1; }
        for (; more && i < s.size(); --more) v = v << 6 | (uint8_t(s[i++]) & 63);
        out += char16_t(v);
    }
    return out;
}
std::string narrow(const std::u16string &s) {
    std::string out;
    for (const unsigned c : s) {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xc0 | c >> 6); out += char(0x80 | (c & 63)); }
        else { out += char(0xe0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    return out;
}
void DirectPlay::fail(std::string reason) {
    failure = std::move(reason);
    status = State::Failed;
    step = 0;
    log("failed: " + failure);
}
uint32_t DirectPlay::hostSystemId() const {
    for (const auto &p : table) if (p.second.system() && p.second.nameServer()) return p.first;
    return 0;
}
uint32_t DirectPlay::newId() {
    for (uint32_t slot = 0; slot < 0x10000; ++slot) {
        bool taken = false;
        for (const auto &p : table) taken |= ((p.first ^ current.idMask) & 0xffff) == slot;
        for (const auto &j : joiners) taken |= ((j.player.id ^ current.idMask) & 0xffff) == slot;
        if (!taken) return (slot | uint32_t(++unique) << 16) ^ current.idMask;
    }
    return 0;
}
bool DirectPlay::host(SessionInfo session, std::u16string name, std::u16string password) {
    if (status != State::Idle && status != State::Failed) return false;
    clear();
    current = std::move(session);
    current.application = app;
    current.host = self;
    secret = std::move(password);
    if (!secret.empty()) current.flags |= passwordNeeded;
    ownName = std::move(name);
    PlayerInfo p;
    p.id = systemId = newId();
    p.flags = 1 | 2 | 4 | 8;
    p.systemId = systemId;
    p.version = dialect;
    p.at = self;
    p.address = Writer().u16(6).bytes(self.raw).b;
    table[p.id] = p;
    p.id = playerId = newId();
    p.flags = 4 | 8;
    p.name = ownName;
    table[p.id] = p;
    current.players = 1;
    status = State::Hosting;
    pingAt = clock + 5000;
    return true;
}
void DirectPlay::updateSession(const SessionInfo &session) {
    if (status != State::Hosting) return;
    const auto keep = current;
    current = session;
    current.instance = keep.instance;
    current.application = keep.application;
    current.idMask = keep.idMask;
    current.players = keep.players;
    current.host = keep.host;
    Writer w; // IDTo, name offset, password offset, description, name
    w.u32(0).u32(8 + 12 + 0x50).u32(0);
    describe(w, current);
    w.text(current.name);
    for (const auto &p : table) if (p.second.system() && p.first != systemId) controlTo(p.first, SessionChanged, w.b);
}
void DirectPlay::leave() {
    if (status == State::Joined || status == State::Hosting)
        for (const auto &p : table)
            if (p.second.system() && p.first != systemId)
                for (const auto id : {playerId, systemId})
                    controlTo(p.first, DeletePlayer, Writer().u32(0).u32(id).u32(0).u32(0).u32(0).b);
    clear();
    status = State::Idle;
}
bool DirectPlay::next(Event &event) {
    if (events.empty()) return false;
    event = std::move(events.front());
    events.pop_front();
    return true;
}
bool DirectPlay::send(uint32_t to, const Bytes &data, bool reliable) {
    if ((status != State::Joined && status != State::Hosting) || !playerId) return false;
    // Each machine's system player takes delivery; the real sender and target lead the data.
    const auto target = table.find(to);
    if (to && (target == table.end() || to == playerId)) return false;
    const auto b = Writer().u32(playerId).u32(to).bytes(data).b;
    if (to) frames(playerId, target->second.systemId, b, reliable);
    else for (const auto &p : table) if (p.second.system() && p.first != systemId) frames(playerId, p.first, b, reliable);
    return true;
}
void DirectPlay::addPlayer(const PlayerInfo &player, bool announce) {
    const bool fresh = !table.count(player.id);
    table[player.id] = player;
    heard[player.system() ? player.id : player.systemId] = clock;
    if (fresh && !player.system()) ++current.players;
    if (announce && fresh && !player.system()) {
        Event e;
        e.type = Event::PlayerAdded;
        e.from = player.id;
        events.push_back(e);
    }
}
void DirectPlay::unlink(uint32_t id) {
    links.erase(id);
}
void DirectPlay::removePlayer(uint32_t id) {
    const auto p = table.find(id);
    if (p == table.end()) return;
    if (!p->second.system()) {
        table.erase(p);
        if (current.players) --current.players;
        unlink(id);
        Event e;
        e.type = Event::PlayerLeft;
        e.from = id;
        events.push_back(e);
        return;
    }
    const bool wasHost = p->second.nameServer();
    std::vector<uint32_t> owned;
    for (const auto &q : table) if (!q.second.system() && q.second.systemId == id) owned.push_back(q.first);
    for (const auto q : owned) removePlayer(q);
    table.erase(id);
    heard.erase(id);
    unlink(id);
    if (wasHost) hostLost();
}
// DirectPlay hands the session to the machine with the lowest system player index.
void DirectPlay::hostLost() {
    if (!(current.flags & migrateHost)) {
        Event e;
        e.type = Event::SessionLost;
        events.push_back(e);
        fail("The host has left");
        return;
    }
    uint32_t lowest = 0xffffffff, chosen = 0;
    for (const auto &p : table) {
        const auto index = (p.first ^ current.idMask) & 0xffff;
        if (p.second.system() && index < lowest) { lowest = index; chosen = p.first; }
    }
    if (!chosen) return;
    table[chosen].flags |= 2;
    current.host = table[chosen].at;
    if (chosen != systemId) return;
    status = State::Hosting;
    for (const auto &p : table) unique = std::max(unique, uint16_t((p.first ^ current.idMask) >> 16));
    const auto &me = table[systemId];
    for (const auto &p : table)
        if (p.second.system() && p.first != systemId)
            controlTo(p.first, IAmNameServer, Writer().u32(p.first).u32(systemId).u32(me.flags).u32(uint32_t(me.address.size())).bytes(me.address).b);
    Event e;
    e.type = Event::BecameHost;
    events.push_back(e);
}
// Messages are numbered per machine, whichever of its players sends them.
uint32_t DirectPlay::machine(uint32_t id) const {
    const auto p = table.find(id);
    return p == table.end() || p->second.system() ? id : p->second.systemId;
}
void DirectPlay::frames(uint32_t from, uint32_t to, const Bytes &data, bool reliable) {
    auto &link = links[machine(to)];
    Pending p;
    p.from = from;
    p.to = to;
    p.message = reliable ? link.nextReliable++ : link.nextUnreliable++;
    for (size_t at = 0; at < data.size() || p.parts.empty(); at += maximumFrame)
        p.parts.emplace_back(data.data() + at, data.data() + std::min(data.size(), at + maximumFrame));
    p.at = clock;
    for (size_t i = 0; i < p.parts.size(); ++i) transmit(from, to, p, i, reliable);
    if (reliable) link.out.push_back(std::move(p));
}
void DirectPlay::transmit(uint32_t from, uint32_t to, Pending &p, size_t part, bool reliable) {
    const auto target = table.find(to);
    if (target == table.end()) return;
    const bool last = part + 1 == p.parts.size();
    uint8_t flags = Data;
    if (!part) flags |= Start;
    if (last) flags |= End;
    if (reliable) flags |= Reliable;
    if (last) flags |= AskAck;
    Writer w;
    w.index((from ^ current.idMask) & 0xffff).index((to ^ current.idMask) & 0xffff)
        .u8(flags).u8(p.message).u8(uint32_t(part + 1)).u8(p.serial++).bytes(p.parts[part]);
    if (trace) log("> frame " + hex(w.b));
    raw(target->second.at, w.b);
}
void DirectPlay::acknowledge(const IpxAddress &to, uint32_t from, uint32_t target, uint8_t message, uint8_t sequence, uint8_t serial, uint32_t received, bool reliable) {
    Writer w;
    w.index((from ^ current.idMask) & 0xffff).index((target ^ current.idMask) & 0xffff)
        .u8(Ack | (reliable ? Reliable : 0)).u8(message).u8(sequence).u8(serial).u32(received).u32(uint32_t(clock));
    raw(to, w.b);
}
bool DirectPlay::receiveFrame(const IpxAddress &from, const Bytes &data) {
    Reader r{data};
    uint32_t ids[2]{};
    for (auto &id : ids)
        for (int shift = 0; shift < 21; shift += 7) {
            const auto v = r.u8();
            id |= uint32_t(v & 127) << shift;
            if (!(v & 128)) break;
        }
    uint32_t sender = 0, target = 0;
    for (const auto &p : table) {
        const auto index = (p.first ^ current.idMask) & 0xffff;
        if (index == ids[0]) sender = p.first;
        if (index == ids[1]) target = p.first;
    }
    // Anything from a player who has not been introduced yet goes unanswered, so it comes again.
    if (!r.ok || !sender || !target || (target != systemId && target != playerId)) return false;
    const auto payloadAt = r.at;
    const auto flags = r.u8();
    const auto key = machine(sender);
    auto &in = links[key];
    if (flags & Ack) {
        if (flags & Extended) { // some parts are missing: send that message again now
            r.u8();
            const auto message = r.u8();
            for (auto &p : in.out) if (p.message == message) p.at = 0;
            return true;
        }
        const auto message = r.u8(), sequence = r.u8();
        if (!r.ok || !(flags & Reliable)) return true;
        for (auto p = in.out.begin(); p != in.out.end(); ++p) // it answers for this message only
            if (p->message == message) {
                if (sequence >= p->parts.size()) in.out.erase(p);
                break;
            }
        return true;
    }
    if (!(flags & Data) || (flags & Extended)) return true;
    const auto message = r.u8(), sequence = r.u8(), serial = r.u8();
    if (!r.ok) return true;
    in.received += uint32_t(data.size() - payloadAt);
    const bool reliable = flags & Reliable;
    if (reliable && uint8_t(message - in.expected) >= 24) { // already delivered, so our answer was lost
        acknowledge(from, target, sender, message, sequence, serial, in.received, reliable);
        return true;
    }
    auto &group = reliable ? in.in : in.looseIn;
    auto &p = group[message];
    if (!reliable && p.started && clock - p.started > 2000) p = {};
    if (!p.started) p.started = clock + 1;
    p.parts[sequence] = Bytes(data.data() + r.at, data.data() + data.size());
    if (flags & Start) p.first = sequence;
    if (flags & End) p.last = sequence;
    const bool whole = p.first >= 0 && p.last >= 0 && int(p.parts.size()) == int(uint8_t(p.last - p.first)) + 1;
    if (reliable ? whole : flags & AskAck) acknowledge(from, target, sender, message, sequence, serial, in.received, reliable);
    if (!whole) {
        if (group.size() > 40) group.erase(group.begin());
        return true;
    }
    Bytes joined;
    for (size_t i = 0, n = p.parts.size(); i < n; ++i) {
        const auto &b = p.parts[uint8_t(size_t(p.first) + i)];
        joined.insert(joined.end(), b.begin(), b.end());
    }
    group.erase(message);
    if (!reliable) {
        this->message(from, sender, joined);
        return true;
    }
    in.ready[message] = {sender, std::move(joined)};
    for (;;) { // deliver reliable messages in order; a command may remove the link
        const auto link = links.find(key);
        if (link == links.end()) return true;
        const auto got = link->second.ready.find(link->second.expected);
        if (got == link->second.ready.end()) return true;
        const auto held = std::move(got->second);
        link->second.ready.erase(got);
        ++link->second.expected;
        this->message(from, held.first, held.second);
    }
}
void DirectPlay::message(const IpxAddress &from, uint32_t idFrom, const Bytes &data) {
    if (isCommand(data)) {
        command(from, uint16_t(data[4] | data[5] << 8), data);
        return;
    }
    Reader r{data};
    Event e;
    e.from = r.u32();
    e.to = r.u32();
    if (!r.ok || !playerId || e.from != idFrom || (e.to && e.to != playerId)) return;
    e.data.assign(data.begin() + 8, data.end());
    if (events.size() < 2000) events.push_back(std::move(e));
}
void DirectPlay::receive(const IpxAddress &from, const Bytes &data) {
    if (isCommand(data)) {
        command(from, uint16_t(data[4] | data[5] << 8), data);
        return;
    }
    if (trace) log("< frame " + hex(data));
    if (status != State::Joining && status != State::Joined && status != State::Hosting) return;
    if (!receiveFrame(from, data)) log("  not for us");
}
void DirectPlay::finishJoiner(size_t index) {
    const auto joiner = joiners[index].player;
    joiners.erase(joiners.begin() + long(index));
    addPlayer(joiner, false);
    welcome(joiner.at);
}
void DirectPlay::welcome(const IpxAddress &to) {
    Writer players;
    uint32_t count = 0;
    for (const auto &entry : table) {
        const auto &p = entry.second;
        players.u32(16).u32(p.flags & ~8u).u32(p.id).u32((p.name.empty() ? 0 : 1) | (p.address.empty() ? 0 : 4))
            .u32(p.system() ? p.version : p.systemId);
        if (!p.name.empty()) players.text(p.name);
        if (!p.address.empty()) players.u8(uint32_t(p.address.size())).bytes(p.address);
        ++count;
    }
    const uint32_t description = 8 + 28, name = description + 0x50, body = name + uint32_t(current.name.size() * 2 + 2);
    Writer w;
    w.u32(count).u32(0).u32(body).u32(0).u32(description).u32(name).u32(0);
    describe(w, current);
    w.text(current.name).bytes(players.b);
    control(to, SuperEnumReply, w.b);
}
void DirectPlay::command(const IpxAddress &from, uint16_t type, const Bytes &data) {
    if (trace) log("< cmd " + std::to_string(type) + " " + hex(data));
    Reader r{data, 8};
    const bool inside = status == State::Joined || status == State::Hosting;
    switch (type) {
    case EnumSessions: {
        if (status != State::Hosting) return;
        const auto wanted = r.array<16>();
        const auto offset = r.u32(), flags = r.u32();
        if (!r.ok || (wanted != app && wanted != Guid{})) return;
        if ((flags & 1) && (current.players >= current.maxPlayers || current.flags & (joinDisabled | newPlayersDisabled))) return;
        std::u16string given;
        if (offset >= 8 && offset < data.size()) { r.at = offset; given = r.text(); }
        if (!(flags & 0x40) && !secret.empty() && given != secret) return;
        Writer w;
        describe(w, current);
        w.u32(8 + 0x50 + 4).text(current.name);
        control(from, EnumSessionsReply, w.b);
        return;
    }
    case EnumSessionsReply: {
        auto s = described(r);
        const auto name = r.u32();
        if (name && name < data.size()) { r.at = name; s.name = r.text(); }
        if (!r.ok || s.application != app) return;
        s.host = from;
        s.heard = clock;
        for (auto &f : found) if (f.instance == s.instance) { f = s; return; }
        if (found.size() < 32) found.push_back(s);
        return;
    }
    case RequestPlayerId: {
        if (status != State::Hosting) return;
        const auto flags = r.u32();
        if (!r.ok) return;
        const bool sys = flags & 1;
        uint32_t result = 0, id = 0;
        joiners.erase(std::remove_if(joiners.begin(), joiners.end(), [&](const Joiner &j) { return clock - j.started > 15000; }), joiners.end());
        if (current.players >= current.maxPlayers || current.flags & (sys ? joinDisabled : newPlayersDisabled) || joiners.size() > 40)
            result = noNewPlayers;
        else id = newId();
        if (id) { // hold the number until the player turns up
            Joiner j;
            j.player.id = id;
            j.player.at = from;
            j.player.flags = flags;
            j.started = clock;
            joiners.push_back(j);
        }
        Writer w;
        w.u32(id);
        for (int i = 0; i < 8; ++i) w.u32(0);
        control(from, RequestPlayerReply, w.u32(result).b);
        return;
    }
    case RequestPlayerReply: {
        if (status != State::Joining || (step != 1 && step != 3)) return;
        const auto id = r.u32();
        r.bytes(32);
        const auto result = r.u32();
        if (!r.ok) return;
        if (result) {
            fail(result == noNewPlayers ? "That game is full or has already started" : "The host refused to let you join");
            return;
        }
        if (!id || table.count(id)) return; // the same answer twice
        PlayerInfo p;
        p.id = id;
        p.version = dialect;
        p.at = self;
        p.address = Writer().u16(6).bytes(self.raw).b;
        Writer w;
        if (step == 1) {
            systemId = p.systemId = id;
            p.flags = 1 | 8;
            table[id] = p;
            const auto info = packed(p);
            w.u32(0).u32(id).u32(0).u32(28).u32(uint32_t(28 + info.size())).bytes(info).text(secret).u32(current.idMask);
            retry = w.b;
            step = 2;
            retryAt = clock + 1000;
            control(current.host, AddForwardRequest, retry);
            return;
        }
        playerId = id;
        p.systemId = systemId;
        p.flags = 8;
        p.name = ownName;
        table[id] = p;
        const auto info = packed(p);
        w.u32(0).u32(id).u32(0).u32(28).u32(0).bytes(info).u16(0).u32(0);
        for (const auto &q : table) if (q.second.system() && q.first != systemId) controlTo(q.first, CreatePlayer, w.b);
        ++current.players;
        status = State::Joined;
        step = 0;
        pingAt = clock + 5000;
        return;
    }
    case AddForwardRequest: {
        if (status != State::Hosting) return;
        r.u32();
        const auto id = r.u32();
        r.u32(); r.u32();
        const auto password = r.u32();
        auto p = unpacked(r);
        if (!r.ok || p.id != id) return;
        if (const auto known = table.find(id); known != table.end()) { // our answer was lost
            if (known->second.system() && known->second.at == from) welcome(from);
            return;
        }
        std::u16string given;
        if (password >= 8 && password < data.size()) { r.at = password; given = r.text(); }
        if (given != secret) {
            control(from, AddForwardReply, Writer().u32(badPassword).b);
            return;
        }
        for (size_t i = 0; i < joiners.size(); ++i) {
            if (joiners[i].player.id != id) continue;
            if (!joiners[i].waiting.empty()) return; // a repeat while the others are being told
            p.at = from;
            joiners[i].player = p;
            joiners[i].started = clock;
            joiners[i].notice = Writer().u32(0).u32(id).u32(0).u32(28).u32(0).bytes(packed(p)).b;
            joiners[i].told = clock;
            for (const auto &q : table)
                if (q.second.system() && q.first != systemId) joiners[i].waiting.push_back(q.first);
            for (const auto q : joiners[i].waiting) controlTo(q, AddForward, joiners[i].notice);
            if (joiners[i].waiting.empty()) finishJoiner(i);
            return;
        }
        return;
    }
    case AddForwardReply:
        if (status == State::Joining) fail(r.u32() == badPassword ? "Wrong password" : "The host refused to let you join");
        return;
    case SuperEnumReply: {
        if (status != State::Joining || step != 2) return;
        const auto players = r.u32();
        r.u32();
        const auto packedAt = r.u32();
        r.u32();
        const auto description = r.u32(), name = r.u32();
        r.at = description;
        const auto s = described(r);
        if (!r.ok) return;
        current.flags = s.flags;
        current.maxPlayers = s.maxPlayers;
        current.idMask = s.idMask;
        std::copy(s.user, s.user + 4, current.user);
        if (name) { r.at = name; current.name = r.text(); }
        current.players = 0;
        r.at = packedAt;
        for (uint32_t i = 0; i < players && r.ok; ++i) {
            PlayerInfo p;
            const auto start = r.at;
            const auto fixed = r.u32();
            p.flags = r.u32();
            p.id = r.u32();
            const auto mask = r.u32();
            if (fixed < 16 || fixed > 64) return;
            r.at = start + fixed;
            const auto owner = r.u32();
            p.systemId = p.system() ? p.id : owner;
            p.version = p.system() ? owner : 0;
            if (mask & 1) p.name = r.text();
            if (mask & 2) r.text();
            r.bytes(r.sized(mask >> 4 & 3));
            p.address = r.bytes(r.sized(mask >> 2 & 3));
            if (!r.ok) return;
            if (p.id == systemId) continue;
            p.at = fromSockaddr(p.address);
            if (p.system() && p.nameServer()) { p.at = from; current.host = from; }
            addPlayer(p, false);
        }
        for (auto &p : table) {
            const auto owner = table.find(p.second.systemId);
            if (!p.second.system() && owner != table.end()) p.second.at = owner->second.at;
        }
        step = 3;
        retry = Writer().u32(8).b;
        retryAt = 0;
        return;
    }
    case AddForward:
    case CreatePlayer:
    case CreatePlayerVerify: {
        if (!inside && !(status == State::Joining && step == 3)) return;
        r.u32();
        const auto id = r.u32();
        r.u32();
        const auto offset = r.u32();
        r.u32();
        if (offset >= 20 && offset < data.size()) r.at = offset;
        auto p = unpacked(r);
        if (!r.ok || p.id != id || id == systemId || id == playerId) return;
        joiners.erase(std::remove_if(joiners.begin(), joiners.end(), [&](const Joiner &j) { return j.player.id == id; }), joiners.end());
        const auto owner = table.find(p.systemId);
        p.at = type == AddForward ? fromSockaddr(p.address) : owner != table.end() ? owner->second.at : from;
        addPlayer(p, true);
        if (type == AddForward) controlTo(hostSystemId(), AddForwardAck, Writer().u32(id).b);
        return;
    }
    case AddForwardAck: {
        const auto id = r.u32();
        uint32_t sender = 0;
        for (const auto &p : table) if (p.second.system() && p.second.at == from) sender = p.first;
        for (size_t i = 0; i < joiners.size(); ++i) {
            if (joiners[i].player.id != id) continue;
            auto &w = joiners[i].waiting;
            w.erase(std::remove(w.begin(), w.end(), sender), w.end());
            if (w.empty()) finishJoiner(i);
            return;
        }
        return;
    }
    case DeletePlayer: {
        r.u32();
        const auto id = r.u32();
        const auto p = table.find(id);
        if (!inside || !r.ok || id == systemId || id == playerId || p == table.end()) return;
        if (!(p->second.at == from) && !(current.host == from)) return; // only the owner or the host may
        removePlayer(id);
        return;
    }
    case SessionChanged: {
        if (!(current.host == from)) return;
        r.u32();
        const auto name = r.u32();
        r.u32();
        const auto s = described(r);
        if (!r.ok) return;
        current.flags = s.flags;
        current.maxPlayers = s.maxPlayers;
        std::copy(s.user, s.user + 4, current.user);
        if (name && name < data.size()) { r.at = name; current.name = r.text(); }
        return;
    }
    case Ping: {
        const auto who = r.u32(), tick = r.u32();
        if (!inside || !r.ok) return;
        if (table.count(who)) control(from, PingReply, Writer().u32(systemId).u32(tick).b);
        else if (status == State::Hosting) control(from, YouAreDead, {});
        return;
    }
    case YouAreDead:
        if (inside && current.host == from) {
            Event e;
            e.type = Event::SessionLost;
            events.push_back(e);
            fail("The host has dropped you");
        }
        return;
    case IAmNameServer: {
        r.u32();
        const auto id = r.u32();
        if (!inside || !r.ok || !table.count(id)) return;
        for (auto &p : table) p.second.flags &= ~2u;
        table[id].flags |= 2;
        current.host = table[id].at;
        return;
    }
    case Packet:
    case Packet2Data: { // a large message in pieces
        const auto guid = r.array<16>();
        const auto index = r.u32(), size = r.u32(), offset = r.u32(), total = r.u32(), whole = r.u32();
        r.u32();
        auto bytes = r.bytes(size);
        if (!r.ok || whole > 65536 || total > 256 || index >= total || uint64_t(offset) + size > whole) return;
        if (type == Packet2Data) control(from, Packet2Ack, Writer().bytes(guid).u32(index).b);
        if (large.size() > 32) large.clear();
        auto &m = large[guid];
        m.parts[offset] = std::move(bytes);
        if (m.parts.size() < total) return;
        Bytes joined(whole);
        for (const auto &part : m.parts)
            if (part.first + part.second.size() <= joined.size())
                std::copy(part.second.begin(), part.second.end(), joined.data() + part.first);
        large.erase(guid);
        if (!isCommand(joined) || (joined[4] != Packet && joined[4] != Packet2Data)) receive(from, joined);
        return;
    }
    default:
        return;
    }
}
void DirectPlay::poll(uint64_t now) {
    clock = now;
    Endpoint source;
    Bytes packet;
    for (int budget = 400; budget-- && wire.receive(source, packet);) {
        if (packet.size() < 27) continue;
        IpxAddress to, from;
        std::copy_n(packet.data() + 1, 12, to.raw.begin());
        std::copy_n(packet.data() + 13, 12, from.raw.begin());
        const size_t size = size_t(packet[25]) << 8 | packet[26];
        if (from == self || size != packet.size() - 27) continue;
        const bool everyone = std::all_of(to.raw.begin() + 4, to.raw.begin() + 10, [](uint8_t v) { return v == 255; });
        const auto socket = uint16_t(to.raw[10] << 8 | to.raw[11]);
        if (!(to == self) && !(everyone && socket == enumerationSocket)) continue;
        if (endpoints.size() > 256) endpoints.clear();
        endpoints[from] = source;
        for (const auto &p : table) if (p.second.at == from) { heard[p.second.systemId] = clock; break; }
        receive(from, Bytes(packet.data() + 27, packet.data() + packet.size()));
    }
    if (status == State::Joining) {
        if (clock > deadline) {
            fail("The host did not answer");
            return;
        }
        if (clock >= retryAt) {
            retryAt = clock + 1000;
            control(current.host, step == 2 ? AddForwardRequest : RequestPlayerId, retry);
        }
    }
    for (auto &entry : links)
        for (auto &p : entry.second.out) {
            if (clock - p.at < uint64_t(150 * (1 + std::min(p.tries, 6)))) continue;
            p.at = clock;
            ++p.tries;
            for (size_t i = 0; i < p.parts.size(); ++i) transmit(p.from, p.to, p, i, true);
        }
    for (size_t i = 0; i < joiners.size();)
        if (!joiners[i].waiting.empty() && clock - joiners[i].started > 5000) finishJoiner(i);
        else {
            auto &j = joiners[i++];
            if (j.waiting.empty() || clock - j.told < 300) continue;
            j.told = clock;
            for (const auto q : j.waiting) controlTo(q, AddForward, j.notice);
        }
    if (status != State::Joined && status != State::Hosting) return;
    for (const auto &p : table) { // a machine that answers nothing for 30 seconds has gone
        if (!p.second.system() || p.first == systemId) continue;
        const auto last = heard.emplace(p.first, clock).first->second;
        if (clock - last > 30000) {
            log("timed out");
            removePlayer(p.first);
            break;
        }
    }
    if (clock < pingAt) return;
    pingAt = clock + 5000;
    for (const auto &p : table)
        if (p.second.system() && p.first != systemId && clock - heard[p.first] > 4000)
            control(p.second.at, Ping, Writer().u32(systemId).u32(uint32_t(clock)).b);
}
#ifdef RQ_LAN_SOCKETS
UdpDatagrams::~UdpDatagrams() { if (fd >= 0) close(fd); }
bool UdpDatagrams::open(std::string &error) {
    if (fd >= 0) return true;
    fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    const int on = 1;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    broadcasts.clear();
    if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on) ||
        setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof on) || bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a)) {
        error = std::strerror(errno);
    } else {
        ifaddrs *list = nullptr;
        if (!getifaddrs(&list)) {
            for (auto *i = list; i; i = i->ifa_next)
                if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) && (i->ifa_flags & IFF_BROADCAST) && i->ifa_broadaddr)
                    broadcasts.push_back(reinterpret_cast<sockaddr_in *>(i->ifa_broadaddr)->sin_addr.s_addr);
            freeifaddrs(list);
        }
        if (!broadcasts.empty()) return true;
        error = "No Wi-Fi network";
    }
    if (fd >= 0) close(fd);
    fd = -1;
    return false;
}
bool UdpDatagrams::send(const Endpoint &to, const Bytes &data) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = to.ip;
    a.sin_port = to.port;
    return fd >= 0 && sendto(fd, data.data(), data.size(), 0, reinterpret_cast<sockaddr *>(&a), sizeof a) == ssize_t(data.size());
}
bool UdpDatagrams::broadcast(const Bytes &data) {
    bool sent = false;
    for (const auto ip : broadcasts) sent |= send({ip, htons(port)}, data);
    return sent;
}
bool UdpDatagrams::receive(Endpoint &from, Bytes &data) {
    if (fd < 0) return false;
    data.resize(2048);
    sockaddr_in a{};
    socklen_t size = sizeof a;
    const auto n = recvfrom(fd, data.data(), data.size(), 0, reinterpret_cast<sockaddr *>(&a), &size);
    if (n < 0) return false;
    data.resize(size_t(n));
    from = {a.sin_addr.s_addr, a.sin_port};
    return true;
}
#else
UdpDatagrams::~UdpDatagrams() = default;
bool UdpDatagrams::open(std::string &error) { error = "Not supported here"; return false; }
bool UdpDatagrams::send(const Endpoint &, const Bytes &) { return false; }
bool UdpDatagrams::broadcast(const Bytes &) { return false; }
bool UdpDatagrams::receive(Endpoint &, Bytes &) { return false; }
#endif
} // namespace rq::lan
