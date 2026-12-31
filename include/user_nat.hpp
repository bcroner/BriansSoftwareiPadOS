#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace brians::ipados {

// The network card and router that BriansSoftwareNet sees inside the simulator.
// It answers ARP and DHCP itself, resolves DNS through the host, and carries one
// TCP connection at a time over an ordinary host socket. No root, no TAP device.
class UserNat {
public:
    struct Options {
        std::function<std::optional<uint32_t>(const std::string&)> resolve; // host-order IPv4; empty = system resolver
        std::function<uint16_t(uint16_t)> map_port;                         // for tests; empty = same port
        int connect_timeout_ms = 5000;
        int idle_timeout_ms = 10000;
    };
    UserNat() : UserNat(Options{}) {}
    explicit UserNat(Options options);
    ~UserNat();
    UserNat(const UserNat&) = delete;
    UserNat& operator=(const UserNat&) = delete;

    int send_frame(const uint8_t* frame, uint32_t len);
    int recv_frame(uint8_t* out, uint32_t max_len);
    static void mac(uint8_t out[6]);

private:
    void on_arp(const uint8_t* f, uint32_t len);
    void on_udp(const uint8_t* f, uint32_t len);
    void on_tcp(const uint8_t* f, uint32_t len);
    void push_udp(uint32_t src, uint32_t dst, uint16_t sport, uint16_t dport, const std::vector<uint8_t>& body);
    void push_tcp(uint8_t flags, const uint8_t* data, std::size_t len);
    void push_ip(uint8_t proto, uint32_t src, uint32_t dst, const std::vector<uint8_t>& l4);
    void pump_socket();
    void close_socket();

    Options opt_;
    std::deque<std::vector<uint8_t>> rx_;
    int fd_ = -1;
    uint32_t guest_ip_ = 0, remote_ip_ = 0;
    uint16_t guest_port_ = 0, remote_port_ = 0;
    uint32_t our_seq_ = 0, their_next_ = 0;
    int64_t last_data_ms_ = 0;
};

} // namespace brians::ipados
