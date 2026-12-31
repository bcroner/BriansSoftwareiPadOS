#include "user_nat.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>
#include <optional>
#include <vector>
#include <string>

namespace brians::ipados {

namespace {
constexpr uint8_t kGuestMac[6] = {0x52, 0x54, 0x00, 0x69, 0x50, 0x01};
constexpr uint8_t kGateMac[6] = {0x52, 0x54, 0x00, 0x69, 0x50, 0xFE};
constexpr uint32_t kGuest = 0x0A00020F;   // 10.0.2.15
constexpr uint32_t kGateway = 0x0A000202; // 10.0.2.2
constexpr uint32_t kDns = 0x0A000203;     // 10.0.2.3
constexpr uint8_t kFin = 0x01, kSyn = 0x02, kRst = 0x04, kPsh = 0x08, kAck = 0x10;

uint16_t rd16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void wr16(uint8_t* p, uint32_t v) { p[0] = static_cast<uint8_t>(v >> 8); p[1] = static_cast<uint8_t>(v); }
void wr32(uint8_t* p, uint32_t v) { wr16(p, v >> 16); wr16(p + 2, v & 0xFFFF); }

uint32_t sum16(const uint8_t* p, std::size_t n, uint32_t acc = 0) {
    for (std::size_t i = 0; i + 1 < n; i += 2) acc += rd16(p + i);
    if (n & 1) acc += uint32_t(p[n - 1]) << 8;
    return acc;
}
uint16_t fold(uint32_t s) {
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return static_cast<uint16_t>(~s);
}
int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::optional<uint32_t> system_resolve(const std::string& host) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return std::nullopt;
    const uint32_t ip = ntohl(reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(res);
    return ip;
}

int connect_timeout(uint32_t ip, uint16_t port, int timeout_ms) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    const int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(ip);
    if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0) return fd;
    if (errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        int err = 0;
        socklen_t len = sizeof(err);
        if (poll(&p, 1, timeout_ms) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) return fd;
    }
    close(fd);
    return -1;
}
} // namespace

UserNat::UserNat(Options options) : opt_(std::move(options)) {
    if (!opt_.resolve) opt_.resolve = system_resolve;
    if (!opt_.map_port) opt_.map_port = [](uint16_t p) { return p; };
}

UserNat::~UserNat() { close_socket(); }

void UserNat::mac(uint8_t out[6]) { std::memcpy(out, kGuestMac, 6); }

void UserNat::close_socket() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
}

int UserNat::send_frame(const uint8_t* f, uint32_t len) {
    if (len >= 42 && rd16(f + 12) == 0x0806) on_arp(f, len);
    else if (len >= 34 && rd16(f + 12) == 0x0800 && f[14] == 0x45) {
        const uint32_t total = 14u + rd16(f + 16);
        if (total <= len && f[23] == 17 && total >= 42) on_udp(f, total);
        else if (total <= len && f[23] == 6 && total >= 54) on_tcp(f, total);
    }
    return static_cast<int>(len);
}

int UserNat::recv_frame(uint8_t* out, uint32_t max_len) {
    if (rx_.empty() && fd_ >= 0) pump_socket();
    if (rx_.empty()) return 0;
    const auto frame = std::move(rx_.front());
    rx_.pop_front();
    if (frame.size() > max_len) return 0;
    std::memcpy(out, frame.data(), frame.size());
    return static_cast<int>(frame.size());
}

void UserNat::on_arp(const uint8_t* f, uint32_t) {
    const uint8_t* a = f + 14;
    const uint32_t target = rd32(a + 24);
    if (rd16(a + 6) != 1 || (target != kGateway && target != kDns)) return;
    std::vector<uint8_t> r(42);
    std::memcpy(&r[0], f + 6, 6);
    std::memcpy(&r[6], kGateMac, 6);
    std::memcpy(&r[12], f + 12, 8); // type, then hardware and protocol fields
    wr16(&r[20], 2);
    std::memcpy(&r[22], kGateMac, 6);
    wr32(&r[28], target);
    std::memcpy(&r[32], a + 8, 10); // back to the sender
    rx_.push_back(std::move(r));
}

void UserNat::push_ip(uint8_t proto, uint32_t src, uint32_t dst, const std::vector<uint8_t>& l4) {
    std::vector<uint8_t> f(34 + l4.size());
    std::memcpy(&f[0], kGuestMac, 6);
    std::memcpy(&f[6], kGateMac, 6);
    wr16(&f[12], 0x0800);
    uint8_t* ip = &f[14];
    ip[0] = 0x45;
    wr16(ip + 2, static_cast<uint32_t>(20 + l4.size()));
    ip[8] = 64;
    ip[9] = proto;
    wr32(ip + 12, src);
    wr32(ip + 16, dst);
    wr16(ip + 10, fold(sum16(ip, 20)));
    std::copy(l4.begin(), l4.end(), f.begin() + 34);
    uint8_t pseudo[12];
    wr32(pseudo, src);
    wr32(pseudo + 4, dst);
    pseudo[8] = 0;
    pseudo[9] = proto;
    wr16(pseudo + 10, static_cast<uint32_t>(l4.size()));
    const uint16_t c = fold(sum16(l4.data(), l4.size(), sum16(pseudo, 12)));
    wr16(&f[34] + (proto == 6 ? 16 : 6), c ? c : 0xFFFF);
    rx_.push_back(std::move(f));
}

void UserNat::push_udp(uint32_t src, uint32_t dst, uint16_t sport, uint16_t dport, const std::vector<uint8_t>& body) {
    std::vector<uint8_t> u(8 + body.size());
    wr16(&u[0], sport);
    wr16(&u[2], dport);
    wr16(&u[4], static_cast<uint32_t>(u.size()));
    std::copy(body.begin(), body.end(), u.begin() + 8);
    push_ip(17, src, dst, u);
}

void UserNat::on_udp(const uint8_t* f, uint32_t len) {
    const uint8_t* udp = f + 34;
    const uint8_t* b = f + 42;
    const uint32_t n = len - 42;
    const uint16_t dport = rd16(udp + 2);

    if (dport == 67 && n >= 244) {
        uint8_t type = 0;
        for (uint32_t i = 240; i + 2 < n && b[i] != 255;) {
            if (b[i] == 0) { ++i; continue; }
            if (b[i] == 53) type = b[i + 2];
            i += 2u + b[i + 1];
        }
        if (type != 1 && type != 3) return;
        std::vector<uint8_t> r(300, 0);
        r[0] = 2; r[1] = 1; r[2] = 6;
        std::memcpy(&r[4], b + 4, 4);
        wr32(&r[16], kGuest);
        wr32(&r[20], kGateway);
        std::memcpy(&r[28], b + 28, 6);
        wr32(&r[236], 0x63825363);
        std::size_t p = 240;
        auto opt32 = [&](uint8_t code, uint32_t v) { r[p] = code; r[p + 1] = 4; wr32(&r[p + 2], v); p += 6; };
        r[p++] = 53; r[p++] = 1; r[p++] = type == 1 ? 2 : 5;
        opt32(54, kGateway);
        opt32(51, 86400);
        opt32(1, 0xFFFFFF00);
        opt32(3, kGateway);
        opt32(6, kDns);
        r[p] = 255;
        push_udp(kGateway, 0xFFFFFFFF, 67, 68, r);
        return;
    }

    if (dport == 53 && n >= 17 && rd16(b + 4) == 1) {
        std::string host;
        uint32_t i = 12;
        while (i < n && b[i] != 0 && b[i] < 64 && i + 1 + b[i] < n) {
            if (!host.empty()) host += '.';
            host.append(reinterpret_cast<const char*>(b + i + 1), b[i]);
            i += 1u + b[i];
        }
        if (i + 5 > n || b[i] != 0) return;
        const uint32_t qend = i + 5;
        const auto ip = rd16(b + i + 1) == 1 ? opt_.resolve(host) : std::nullopt;
        std::vector<uint8_t> r(b, b + qend);
        r[2] = 0x81;
        r[3] = ip ? 0x80 : 0x83; // NXDOMAIN when the host cannot be found
        std::fill(r.begin() + 6, r.begin() + 12, uint8_t{0});
        if (ip) {
            r[7] = 1;
            const uint8_t a[12] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4};
            r.insert(r.end(), a, a + 12);
            r.resize(r.size() + 4);
            wr32(&r[r.size() - 4], *ip);
        }
        push_udp(kDns, rd32(f + 26), 53, rd16(udp), r);
    }
}

void UserNat::push_tcp(uint8_t flags, const uint8_t* data, std::size_t len) {
    std::vector<uint8_t> t(20 + len, 0);
    wr16(&t[0], remote_port_);
    wr16(&t[2], guest_port_);
    wr32(&t[4], our_seq_);
    wr32(&t[8], their_next_);
    t[12] = 0x50;
    t[13] = flags;
    wr16(&t[14], 65535);
    if (len) std::memcpy(&t[20], data, len);
    push_ip(6, remote_ip_, guest_ip_, t);
    our_seq_ += static_cast<uint32_t>(len) + ((flags & (kSyn | kFin)) ? 1 : 0);
}

void UserNat::on_tcp(const uint8_t* f, uint32_t len) {
    const uint8_t* t = f + 34;
    const uint32_t hdr = static_cast<uint32_t>(t[12] >> 4) * 4;
    if (hdr < 20 || 34 + hdr > len) return;
    const uint8_t flags = t[13];
    const uint8_t* data = t + hdr;
    const uint32_t n = len - 34 - hdr;

    if (flags & kSyn) {
        close_socket();
        rx_.clear(); // anything queued belongs to the previous connection
        guest_ip_ = rd32(f + 26);
        remote_ip_ = rd32(f + 30);
        guest_port_ = rd16(t);
        remote_port_ = rd16(t + 2);
        their_next_ = rd32(t + 4) + 1;
        our_seq_ = 0x5EED0000;
        fd_ = connect_timeout(remote_ip_, opt_.map_port(remote_port_), opt_.connect_timeout_ms);
        last_data_ms_ = now_ms();
        push_tcp(fd_ >= 0 ? (kSyn | kAck) : (kRst | kAck), nullptr, 0);
        return;
    }
    if (fd_ < 0 || rd16(t) != guest_port_) return;
    if (flags & kRst) { close_socket(); return; }
    if (n > 0 && rd32(t + 4) == their_next_) {
        uint32_t sent = 0;
        while (sent < n) {
#ifdef MSG_NOSIGNAL
            const auto k = send(fd_, data + sent, n - sent, MSG_NOSIGNAL);
#else
            const auto k = send(fd_, data + sent, n - sent, 0);
#endif
            if (k > 0) { sent += static_cast<uint32_t>(k); continue; }
            pollfd p{fd_, POLLOUT, 0};
            if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && poll(&p, 1, opt_.idle_timeout_ms) == 1) continue;
            push_tcp(kRst | kAck, nullptr, 0);
            close_socket();
            return;
        }
        their_next_ += n;
        last_data_ms_ = now_ms();
        push_tcp(kAck, nullptr, 0);
    }
    if (flags & kFin) close_socket();
}

void UserNat::pump_socket() {
    pollfd p{fd_, POLLIN, 0};
    if (poll(&p, 1, 50) <= 0) {
        // The stack polls in a loop; a silent server must not hold it forever.
        if (now_ms() - last_data_ms_ > opt_.idle_timeout_ms) {
            push_tcp(kFin | kAck, nullptr, 0);
            close_socket();
        }
        return;
    }
    uint8_t buf[1400];
    const auto k = recv(fd_, buf, sizeof(buf), 0);
    if (k > 0) {
        last_data_ms_ = now_ms();
        push_tcp(kPsh | kAck, buf, static_cast<std::size_t>(k));
    } else if (k == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
        push_tcp(kFin | kAck, nullptr, 0);
        close_socket();
    }
}

} // namespace brians::ipados
