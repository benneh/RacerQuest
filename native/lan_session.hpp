// SPDX-License-Identifier: AGPL-3.0-or-later
// Keeps a LAN game talking on its own thread, so that loading a course or a
// slow frame never makes this player look gone to the others.
#pragma once
#include "lan_race.hpp"
#ifdef RQ_LAN_USB_TEST
#include "usb_datagrams.hpp"
#endif
#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
namespace rq::lan {
// The original numbers its courses by planet visit; RacerQuest's list differs for seven of them.
inline constexpr std::array<uint8_t, 25> catalogFromCourse{0, 1, 4, 5, 6, 2, 7, 8, 9, 10, 11, 12, 13,
                                                           14, 15, 3, 16, 17, 18, 19, 20, 21, 22, 23, 24};
inline int courseFromCatalog(int index) {
    const auto at = std::find(catalogFromCourse.begin(), catalogFromCourse.end(), index);
    return at == catalogFromCourse.end() ? 0 : int(at - catalogFromCourse.begin());
}
inline uint64_t milliseconds() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}
class LanSession {
    std::unique_ptr<Datagrams> wire;
    DirectPlay net;
    LanRace talk;
    std::mutex mutex;
    std::thread worker;
    bool stop = false, scanning = false;
    uint64_t scanAt = 0;
    LanSession(std::unique_ptr<Datagrams> datagrams, uint64_t seed)
        : wire(std::move(datagrams)), net(*wire, LanRace::game, seed), talk(net) {
        worker = std::thread([this] {
            for (;;) {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (stop) return;
                    const auto now = milliseconds();
                    talk.poll(now);
                    if (scanning && talk.phase() == LanRace::Phase::Closed && now >= scanAt) {
                        scanAt = now + 1000;
                        net.enumerate();
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        });
    }

  public:
    struct Access {
        std::unique_lock<std::mutex> lock;
        DirectPlay &net;
        LanRace &race;
    };
    static std::unique_ptr<LanSession> open(uint64_t seed, std::string &error) {
#ifdef RQ_LAN_USB_TEST
        auto usb = std::make_unique<UsbDatagrams>();
        if (usb->open(error)) return std::unique_ptr<LanSession>(new LanSession(std::move(usb), seed));
#endif
        auto udp = std::make_unique<UdpDatagrams>();
        if (!udp->open(error)) return {};
        return std::unique_ptr<LanSession>(new LanSession(std::move(udp), seed));
    }
    // For tests: play over something other than the network.
    static std::unique_ptr<LanSession> over(std::unique_ptr<Datagrams> datagrams, uint64_t seed) {
        return std::unique_ptr<LanSession>(new LanSession(std::move(datagrams), seed));
    }
    ~LanSession() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stop = true;
        }
        worker.join();
        talk.leave();
        for (int i = 0; i < 5; ++i) { // let the goodbye out
            net.poll(milliseconds());
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }
    Access access() { return {std::unique_lock<std::mutex>(mutex), net, talk}; }
    void scan(bool on) {
        std::lock_guard<std::mutex> lock(mutex);
        scanning = on;
        scanAt = 0;
        if (on) net.clearSessions();
    }
};
} // namespace rq::lan
