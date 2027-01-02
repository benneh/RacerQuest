// SPDX-License-Identifier: AGPL-3.0-or-later
// The lobby and race conversation between machines, on top of DirectPlay.
// Every machine simulates its own pod and tells the others where it is; nobody
// waits for anybody except at the two points where the original does: before
// the countdown and at the start signal. Holds no original code or data.
#pragma once
#include "lan_directplay.hpp"
namespace rq::lan {
constexpr int maxRacers = 20;
struct LobbySettings {
    std::array<int32_t, maxRacers> pilots{};
    int32_t track = 0, computerRacers = 0, laps = 3, reserved = 10000;
};
struct LobbyPlayer {
    bool active = false, ready = false, finished = false, left = false;
    uint32_t id = 0;
    std::string name;
};
struct PodState {
    std::array<float, 16> transform{}; // rows: right, forward, up, position
    float speed = 0, lapProgress = 0, lapProgressMax = 0;
    int32_t lap = 0, place = 0, lapIndex = 0;
    float lapTime = 0, totalTime = 0;
    bool computer = false;
    uint32_t flags0 = 0, flags1 = 0;
    uint64_t at = 0; // local arrival time in milliseconds, 0 when none has come
};
struct RaceNews { // things for the screen or the sound system to show
    enum Type { Chat, Joined, Left, NewHost, LapDone, Finished, Taunt, Trigger, Flame, Parked } type = Chat;
    int slot = -1;
    std::string text;
    int32_t number = 0;
    float value = 0, value2 = 0;
};
class LanRace {
  public:
    enum class Phase { Closed, Joining, Lobby, Starting, Racing, Failed };
    enum Gate { Countdown = 1, Go = 2 };
    static constexpr Guid game{0x84, 0xb5, 0x5f, 0xc9, 0x31, 0xfa, 0xd2, 0x11,
                               0x90, 0x9d, 0, 0xaa, 0, 0xa3, 0x22, 0xad};
    explicit LanRace(DirectPlay &net) : net(net) {}
    bool host(const std::string &player, const std::string &gameName, const std::string &password, uint64_t random);
    bool join(const SessionInfo &session, const std::string &player, const std::string &password);
    void leave();
    void poll(uint64_t now);
    bool next(RaceNews &news);

    Phase phase() const { return stage; }
    const std::string &error() const { return failure; }
    bool isHost() const { return hosting; }
    int localSlot() const { return own; }
    int playerCount() const;
    const std::array<LobbyPlayer, maxRacers> &players() const { return people; }
    const LobbySettings &settings() const { return lobby; }
    static std::string title(const SessionInfo &session); // name without the original's suffix

    void pick(int pilot);
    void setCourse(int track, int laps); // host only
    void chat(const std::string &text);
    bool canStart() const;
    bool start(); // host only; everyone moves to Starting

    // In the race. Arm a gate, say this machine is ready, and wait for it to open.
    void arm(Gate gate);
    void ready(Gate gate);
    bool open(Gate gate) const { return gates[gate].state == 0 || gates[gate].state == 2; }
    void racing() { if (stage == Phase::Starting) stage = Phase::Racing; }
    // As often as you like; sends about 31 times a second. The host adds the pods it drives for leavers.
    void publish(const PodState &pod) { publish({{own, pod}}); }
    void publish(const std::vector<std::pair<int, PodState>> &driven);
    const PodState &pod(int slot) const { return pods.at(size_t(slot)); }
    void lapDone(int lap, float seconds);
    void finish();
    void quit();
    void parked(int slot);
    void taunt(int bank, float a, float b);
    void trigger(int a, int b);
    void flame(int slot);
    void backToLobby();

    static Bytes encodePods(const std::vector<std::pair<int, PodState>> &pods);
    static bool decodePods(const uint8_t *data, size_t size, std::vector<std::pair<int, PodState>> &pods);

  private:
    struct GateState { int state = 0; uint32_t mask = 0; bool told = false; uint64_t since = 0; };
    DirectPlay &net;
    Phase stage = Phase::Closed;
    std::string failure, ownName;
    bool hosting = false;
    int own = -1;
    std::array<LobbyPlayer, maxRacers> people{};
    std::array<PodState, maxRacers> pods{};
    std::array<GateState, 3> gates{};
    LobbySettings lobby;
    std::deque<RaceNews> news;
    uint64_t clock = 0, lobbyAt = 0, podAt = 0, joinAt = 0;
    int32_t lastReady = 0;
    uint32_t server = 0;

    void send(uint32_t to, uint16_t type, const Bytes &body, bool reliable = true);
    void everyone(uint16_t type, const Bytes &body, bool reliable = true);
    void event(uint32_t code, const Bytes &arguments);
    void message(uint32_t from, const Bytes &data);
    void joined(uint32_t from, const Bytes &data);
    void sendPlayers(uint32_t to);
    void sendLobby();
    void sendReady(int32_t value);
    void checkGate(int gate);
    void setOpen(bool open);
    int slotOf(uint32_t id) const;
    uint32_t hostPlayer() const;
    void reset();
    void post(RaceNews::Type type, int slot, std::string text = {});
};
} // namespace rq::lan
