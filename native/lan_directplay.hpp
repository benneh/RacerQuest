// SPDX-License-Identifier: AGPL-3.0-or-later
// A small client and host for the LAN protocol spoken by the 1999 PC game:
// DirectPlay 4 over IPX, with IPX carried in UDP by IPXWrapper.
// Written from Microsoft's published [MC-DPL4CS] and [MC-DPL4R] documents and
// from observing traffic. Holds no code or data from the original game.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace rq::lan {
using Bytes = std::vector<uint8_t>;
using Guid = std::array<uint8_t, 16>;
struct Endpoint { // where a UDP datagram came from, in network byte order
    uint32_t ip = 0;
    uint16_t port = 0;
};
struct IpxAddress { // net, node and socket exactly as on the wire
    std::array<uint8_t, 12> raw{};
    bool operator==(const IpxAddress &o) const { return raw == o.raw; }
    bool operator<(const IpxAddress &o) const { return raw < o.raw; }
};
struct SessionInfo {
    uint64_t heard = 0; // when this machine last saw it
    Guid instance{}, application{};
    uint32_t flags = 0, maxPlayers = 0, players = 0, idMask = 0, user[4]{};
    std::u16string name;
    IpxAddress host;
};
struct PlayerInfo {
    uint32_t id = 0, flags = 0, systemId = 0, version = 0;
    std::u16string name;
    Bytes address; // service provider data, echoed unchanged
    IpxAddress at;
    bool system() const { return flags & 1; }
    bool nameServer() const { return flags & 2; }
};
struct Event {
    enum Type { Data, PlayerAdded, PlayerLeft, BecameHost, SessionLost } type = Data;
    uint32_t from = 0, to = 0;
    Bytes data;
};
// Datagram socket, replaceable so that the protocol can be tested without a network.
struct Datagrams {
    virtual ~Datagrams() = default;
    virtual bool send(const Endpoint &to, const Bytes &data) = 0;
    virtual bool broadcast(const Bytes &data) = 0;
    virtual bool receive(Endpoint &from, Bytes &data) = 0;
};
class UdpDatagrams final : public Datagrams {
    int fd = -1;
    std::vector<uint32_t> broadcasts;

  public:
    static constexpr uint16_t port = 54792; // IPXWrapper's fixed port
    ~UdpDatagrams() override;
    bool open(std::string &error);
    bool send(const Endpoint &to, const Bytes &data) override;
    bool broadcast(const Bytes &data) override;
    bool receive(Endpoint &from, Bytes &data) override;
};
class DirectPlay {
  public:
    enum class State { Idle, Joining, Joined, Hosting, Failed };
    // nodeSeed makes this device's IPX node address; it need only differ between devices.
    DirectPlay(Datagrams &wire, Guid application, uint64_t nodeSeed);
    void enumerate(const std::u16string &password = {});
    const std::vector<SessionInfo> &sessions() const { return found; }
    void clearSessions() { found.clear(); }
    bool join(const SessionInfo &session, std::u16string playerName, std::u16string password = {});
    bool host(SessionInfo session, std::u16string playerName, std::u16string password = {});
    void updateSession(const SessionInfo &session);
    void leave();
    // Call often. now is in milliseconds from any steady clock.
    void poll(uint64_t now);
    bool next(Event &event);
    bool send(uint32_t to, const Bytes &data, bool reliable = false);
    State state() const { return status; }
    const std::string &error() const { return failure; }
    uint32_t localId() const { return playerId; }
    uint32_t hostSystemId() const;
    const SessionInfo &session() const { return current; }
    const std::map<uint32_t, PlayerInfo> &players() const { return table; }
    std::function<void(const std::string &)> trace;

  private:
    struct Partial { uint64_t started = 0; std::map<uint8_t, Bytes> parts; int first = -1, last = -1; };
    struct Pending { uint32_t from = 0, to = 0; uint8_t message = 0; std::vector<Bytes> parts; uint64_t at = 0; int tries = 0; uint8_t serial = 0; };
    struct Link { // reliable-layer state for one other machine
        uint8_t nextReliable = 1, nextUnreliable = 1, expected = 1;
        uint32_t received = 0;
        std::map<uint8_t, Partial> in, looseIn;
        std::map<uint8_t, std::pair<uint32_t, Bytes>> ready; // with its sender
        std::deque<Pending> out;
    };
    Datagrams &wire;
    Guid app;
    IpxAddress self;
    std::map<IpxAddress, Endpoint> endpoints;
    std::vector<SessionInfo> found;
    SessionInfo current;
    std::u16string ownName, secret;
    std::map<uint32_t, PlayerInfo> table;
    std::map<uint32_t, Link> links; // by the other machine's system player
    std::deque<Event> events;
    struct Large { std::map<uint32_t, Bytes> parts; };
    std::map<Guid, Large> large;
    struct Joiner { PlayerInfo player; std::vector<uint32_t> waiting; uint64_t started = 0, told = 0; Bytes notice; };
    std::vector<Joiner> joiners;
    std::map<uint32_t, uint64_t> heard;
    State status = State::Idle;
    std::string failure;
    uint32_t systemId = 0, playerId = 0;
    uint64_t clock = 0, retryAt = 0, deadline = 0, pingAt = 0;
    int step = 0;
    uint16_t unique = 0;
    Bytes retry;

    void raw(const IpxAddress &to, const Bytes &data);
    void control(const IpxAddress &to, uint16_t command, const Bytes &body);
    void controlTo(uint32_t systemPlayer, uint16_t command, const Bytes &body);
    uint32_t machine(uint32_t id) const;
    void frames(uint32_t from, uint32_t to, const Bytes &data, bool reliable);
    void transmit(uint32_t from, uint32_t to, Pending &pending, size_t part, bool first);
    void receive(const IpxAddress &from, const Bytes &data);
    bool receiveFrame(const IpxAddress &from, const Bytes &data);
    void message(const IpxAddress &from, uint32_t idFrom, const Bytes &data);
    void command(const IpxAddress &from, uint16_t type, const Bytes &data);
    void acknowledge(const IpxAddress &to, uint32_t from, uint32_t target, uint8_t message, uint8_t sequence, uint8_t serial, uint32_t received, bool reliable);
    void addPlayer(const PlayerInfo &player, bool announce);
    void removePlayer(uint32_t id);
    void unlink(uint32_t id);
    void clear();
    void hostLost();
    void finishJoiner(size_t index);
    void welcome(const IpxAddress &to);
    uint32_t newId();
    void fail(std::string reason);
    void log(const std::string &text) const { if (trace) trace(text); }
};
std::u16string widen(const std::string &utf8);
std::string narrow(const std::u16string &text);
} // namespace rq::lan
