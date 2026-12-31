// Drives the real BriansSoftwareNet stack through the simulator's virtual network
// card to a small HTTP server in this process. Needs no outside network.
#include "check.hpp"
#include "net_service.hpp"
#include <arpa/inet.h>
#include <atomic>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <cstdlib>
#include <optional>
#include <string>

using namespace brians::ipados;

class Server {
public:
    Server() {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t len = sizeof(a);
        if (bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof(a)) || listen(fd_, 8) || getsockname(fd_, reinterpret_cast<sockaddr*>(&a), &len)) std::abort();
        port = ntohs(a.sin_port);
        thread_ = std::thread([this] { serve(); });
    }
    ~Server() {
        stop_ = true;
        const int c = socket(AF_INET, SOCK_STREAM, 0); // wake accept()
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(port);
        (void)!connect(c, reinterpret_cast<sockaddr*>(&a), sizeof(a));
        close(c);
        thread_.join();
        close(fd_);
    }
    uint16_t port = 0;

private:
    void serve() {
        while (!stop_) {
            const int c = accept(fd_, nullptr, nullptr);
            if (c < 0 || stop_) { if (c >= 0) close(c); continue; }
            std::string req;
            char b[1024];
            while (req.find("\r\n\r\n") == std::string::npos) {
                const auto k = recv(c, b, sizeof(b), 0);
                if (k <= 0) break;
                req.append(b, static_cast<std::size_t>(k));
            }
            const std::string path = req.substr(4, req.find(' ', 4) - 4);
            std::string out;
            if (path == "/") out = "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\n\r\n<h1>Hello tablet</h1>" + std::string(req.find("Host: site.test\r\n") != std::string::npos ? "host-ok" : "host-bad");
            else if (path == "/big") out = "HTTP/1.0 200 OK\r\n\r\n" + std::string(200000, 'x') + "END";
            else if (path == "/moved") out = "HTTP/1.0 302 Found\r\nLocation: /dir/../\r\n\r\n";
            else if (path == "/secure") out = "HTTP/1.0 301 Moved\r\nLocation: https://site.test/\r\n\r\n";
            else if (path == "/loop") out = "HTTP/1.0 302 Found\r\nLocation: /loop\r\n\r\n";
            else if (path == "/chunked") out = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";
            else if (path == "/silent") { usleep(900000); }
            else out = "HTTP/1.0 404 Not Found\r\n\r\nnope";
            for (std::size_t i = 0; i < out.size();) {
                const auto k = send(c, out.data() + i, out.size() - i, 0);
                if (k <= 0) break;
                i += static_cast<std::size_t>(k);
            }
            close(c);
        }
    }
    int fd_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

int main() {
    Url u;
    CHECK(parse_url("Example.com/a b", u) == false);
    CHECK(parse_url("Example.com/a?q=1#frag", u) && u.scheme == "http" && u.host == "example.com" && u.path == "/a?q=1");
    CHECK(parse_url("https://x.org", u) && u.scheme == "https" && u.path == "/");
    CHECK(!parse_url("ftp://x.org", u));
    CHECK(!parse_url("", u));
    CHECK(!parse_url("a..b", u));
    CHECK(!parse_url(std::string(64, 'a') + ".com", u)); // would overrun a DNS label
    CHECK(!parse_url("host\r\nX: y", u));
    const Url base{"http", "h.org", "/a/b?x=1"};
    CHECK_EQ(resolve_link(base, "c.html"), std::string("http://h.org/a/c.html"));
    CHECK_EQ(resolve_link(base, "../../c?y=/z"), std::string("http://h.org/c?y=/z"));
    CHECK_EQ(resolve_link(base, "/r"), std::string("http://h.org/r"));
    CHECK_EQ(resolve_link(base, "//o.org/r"), std::string("http://o.org/r"));
    CHECK_EQ(resolve_link(base, "https://o.org/"), std::string("https://o.org/"));

    Server server;
    UserNat::Options opt;
    opt.resolve = [](const std::string& h) { return h == "site.test" || h == "closed.test" ? std::optional<uint32_t>(0x7F000001) : std::nullopt; };
    bool closed = false;
    opt.map_port = [&](uint16_t) { return closed ? uint16_t{1} : server.port; };
    opt.idle_timeout_ms = 300;
    NetService net(opt);

    CHECK_EQ(net.lookup("site.test").get(), std::string("127.0.0.1"));
    CHECK_EQ(net.lookup("missing.test").get(), std::string(""));
    CHECK(net.ready());
    CHECK_EQ(net.address(), std::string("10.0.2.15")); // from DHCP

    auto p = net.fetch("site.test").get();
    CHECK(p.ok);
    CHECK_EQ(p.status, 200);
    CHECK_EQ(p.body, std::string("<h1>Hello tablet</h1>host-ok"));
    CHECK_EQ(p.content_type, std::string("text/html"));
    p = net.fetch("http://site.test/big").get();
    CHECK_EQ(p.body.size(), std::size_t{200003});
    CHECK(p.body.ends_with("END") && !p.truncated);
    p = net.fetch("http://site.test/moved").get();
    CHECK(p.ok && p.url == "http://site.test/");
    p = net.fetch("http://site.test/chunked").get();
    CHECK_EQ(p.body, std::string("hello world"));
    p = net.fetch("http://site.test/nothing").get();
    CHECK(p.ok && p.status == 404);
    p = net.fetch("http://site.test/secure").get();
    CHECK(!p.ok && p.error.find("HTTPS") != std::string::npos);
    CHECK(!net.fetch("http://site.test/loop").get().ok);
    p = net.fetch("http://site.test/silent").get();
    CHECK(!p.ok && p.error.find("sent nothing") != std::string::npos);
    CHECK(!net.fetch("http://missing.test/").get().ok);
    CHECK(!net.fetch("http://site.test/" + std::string(1500, 'a')).get().ok); // too long for one packet
    CHECK(net.fetch("http://site.test/" + std::string(600, 'a')).get().ok);
    closed = true;
    p = net.fetch("http://closed.test/").get();
    CHECK(!p.ok && p.error.find("did not accept") != std::string::npos);
    return finish("net_test");
}
