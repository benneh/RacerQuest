// Test only: datagrams over the USB cable, through UsbRelay on the PC.
#pragma once
#include "lan_directplay.hpp"
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
namespace rq::lan {
class UsbDatagrams final : public Datagrams {
    int fd = -1;
    Bytes pending;
    bool write(uint32_t ip, uint16_t port, const Bytes &data) {
        Bytes b(8);
        b[0] = uint8_t(data.size());
        b[1] = uint8_t(data.size() >> 8);
        for (size_t i = 0; i < 4; ++i) b[2 + i] = reinterpret_cast<const uint8_t *>(&ip)[i];
        for (size_t i = 0; i < 2; ++i) b[6 + i] = reinterpret_cast<const uint8_t *>(&port)[i];
        b.insert(b.end(), data.begin(), data.end());
        return ::send(fd, b.data(), b.size(), MSG_NOSIGNAL) == ssize_t(b.size());
    }

  public:
    ~UsbDatagrams() override { if (fd >= 0) close(fd); }
    bool open(std::string &error) {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(54793);
        if (connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a)) { error = "no relay"; return false; }
        const int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
        return true;
    }
    bool send(const Endpoint &to, const Bytes &data) override { return write(to.ip, to.port, data); }
    bool broadcast(const Bytes &data) override { return write(0xffffffff, htons(54792), data); }
    bool receive(Endpoint &from, Bytes &data) override {
        uint8_t b[8192];
        for (ssize_t n; (n = recv(fd, b, sizeof b, MSG_DONTWAIT)) > 0;) pending.insert(pending.end(), b, b + n);
        if (pending.size() < 8) return false;
        const size_t size = size_t(pending[0] | pending[1] << 8);
        if (pending.size() < 8 + size) return false;
        for (size_t i = 0; i < 4; ++i) reinterpret_cast<uint8_t *>(&from.ip)[i] = pending[2 + i];
        for (size_t i = 0; i < 2; ++i) reinterpret_cast<uint8_t *>(&from.port)[i] = pending[6 + i];
        data.assign(pending.begin() + 8, pending.begin() + 8 + long(size));
        pending.erase(pending.begin(), pending.begin() + 8 + long(size));
        return true;
    }
};
} // namespace rq::lan
