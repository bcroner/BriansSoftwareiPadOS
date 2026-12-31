#include "net_service.hpp"
#include "bs_net.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <vector>
#include <utility>
#include <functional>
#include <string>
#include <memory>
#include <future>

namespace brians::ipados {

namespace {
UserNat* g_nat = nullptr; // set before the stack starts; the stack's callbacks take no context

int nic_send(const void* f, uint32_t n) { return g_nat ? g_nat->send_frame(static_cast<const uint8_t*>(f), n) : -1; }
int nic_recv(void* b, uint32_t n) { return g_nat ? g_nat->recv_frame(static_cast<uint8_t*>(b), n) : 0; }
void nic_mac(uint8_t m[6]) { UserNat::mac(m); }
// Real time limits, however fast this computer polls.
uint32_t nic_now_ms() {
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool valid_host(const std::string& h) {
    if (h.empty() || h.size() > 200) return false;
    std::size_t label = 0;
    for (char c : h) {
        if (c == '.') {
            if (label == 0) return false;
            label = 0;
        } else if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') {
            if (++label > 63) return false;
        } else {
            return false;
        }
    }
    return label > 0;
}
constexpr std::size_t kMaxPath = 1100; // with a 200-character host, still one packet
constexpr int kMaxBody = 1 << 20;
} // namespace

bool parse_url(const std::string& text, Url& out) {
    std::string s = text;
    s.erase(0, s.find_first_not_of(" \t") == std::string::npos ? s.size() : s.find_first_not_of(" \t"));
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    out = Url{"http", "", "/"};
    const auto sep = s.find("://");
    if (sep != std::string::npos) {
        out.scheme = lower(s.substr(0, sep));
        s = s.substr(sep + 3);
    }
    if (out.scheme != "http" && out.scheme != "https") return false;
    const auto end = s.find_first_of("/?#");
    out.host = lower(s.substr(0, end));
    if (end != std::string::npos) out.path = s.substr(end);
    out.path = out.path.substr(0, out.path.find('#'));
    if (out.path.empty() || out.path[0] != '/') out.path = "/" + out.path;
    if (out.host.size() > 3 && out.host.ends_with(":80")) out.host.resize(out.host.size() - 3);
    for (char c : out.path) if (static_cast<unsigned char>(c) <= ' ' || c == 0x7F) return false;
    return valid_host(out.host);
}

std::string resolve_link(const Url& base, const std::string& href) {
    const auto colon = href.find(':');
    if (colon != std::string::npos && href.find_first_of("/?#") > colon) return href; // has its own scheme
    if (href.starts_with("//")) return base.scheme + ":" + href;
    const std::string origin = base.scheme + "://" + base.host;
    const std::string path = base.path.substr(0, base.path.find('?'));
    if (href.empty() || href[0] == '#') return origin + base.path;
    if (href[0] == '?') return origin + path + href;
    // Merge with the base folder and fold away "." and "..".
    const std::string joined = href[0] == '/' ? href : path.substr(0, path.rfind('/') + 1) + href;
    const auto q = joined.find('?');
    std::string query = q == std::string::npos ? "" : joined.substr(q);
    std::vector<std::string> parts;
    std::string seg;
    const std::string p = joined.substr(0, q) + "/";
    for (std::size_t i = 1; i < p.size(); ++i) {
        if (p[i] != '/') { seg += p[i]; continue; }
        if (seg == "..") { if (!parts.empty()) parts.pop_back(); }
        else if (seg != ".") parts.push_back(seg);
        seg.clear();
    }
    std::string out;
    for (const auto& s : parts) out += "/" + s;
    return origin + (out.empty() ? "/" : out) + query;
}

bool parse_http_response(const std::string& raw, WebPage& page, std::string& location) {
    if (!raw.starts_with("HTTP/")) return false;
    const auto sp = raw.find(' ');
    if (sp == std::string::npos) return false;
    page.status = std::atoi(raw.c_str() + sp + 1);
    auto head_end = raw.find("\r\n\r\n");
    std::size_t gap = 4;
    if (head_end == std::string::npos) { head_end = raw.find("\n\n"); gap = 2; }
    const std::string head = raw.substr(0, head_end);
    page.body = head_end == std::string::npos ? "" : raw.substr(head_end + gap);
    bool chunked = false;
    for (std::size_t i = head.find('\n'); i != std::string::npos; i = head.find('\n', i + 1)) {
        const auto eol = head.find_first_of("\r\n", i + 1);
        const std::string line = head.substr(i + 1, eol == std::string::npos ? std::string::npos : eol - i - 1);
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string name = lower(line.substr(0, colon));
        const auto v = line.find_first_not_of(" \t", colon + 1);
        const std::string value = v == std::string::npos ? "" : line.substr(v);
        if (name == "location") location = value;
        if (name == "content-type") page.content_type = lower(value);
        if (name == "transfer-encoding") chunked = lower(value).find("chunked") != std::string::npos;
    }
    if (chunked) {
        std::string out;
        std::size_t i = 0;
        while (i < page.body.size()) {
            const auto eol = page.body.find("\r\n", i);
            if (eol == std::string::npos) break;
            const unsigned long n = std::strtoul(page.body.c_str() + i, nullptr, 16);
            if (n == 0) break;
            const std::size_t have = std::min<std::size_t>(n, page.body.size() - (eol + 2));
            out.append(page.body, eol + 2, have);
            if (have < n) { page.truncated = true; break; }
            i = eol + 2 + n + 2;
        }
        page.body = std::move(out);
    }
    return true;
}

NetService::NetService(UserNat::Options options) : nat_(std::make_unique<UserNat>(std::move(options))) {
    thread_ = std::thread([this] { run(); });
}

NetService::~NetService() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
        jobs_.clear();
    }
    wake_.notify_all();
    thread_.join();
}

void NetService::run() {
    static std::mutex one_stack; // a second NetService waits for the first to finish
    std::lock_guard only(one_stack);
    g_nat = nat_.get();
    const bs_net_nic_ops_t ops{nic_send, nic_recv, nic_mac, nullptr, nic_now_ms};
    bs_net_init(&ops);
    if (bs_net_get_config()->dhcp_bound) {
        char ip[20];
        bs_net_format_ip(bs_net_get_config()->local_ip, ip);
        std::lock_guard lock(mutex_);
        address_ = ip;
        ready_ = true;
    }
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (stop_) break;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        job();
    }
    g_nat = nullptr;
}

void NetService::post(std::function<void()> job) {
    {
        std::lock_guard lock(mutex_);
        jobs_.push_back(std::move(job));
    }
    wake_.notify_one();
}

std::string NetService::address() const {
    std::lock_guard lock(mutex_);
    return address_;
}

std::future<WebPage> NetService::fetch(const std::string& url) {
    auto p = std::make_shared<std::promise<WebPage>>();
    auto f = p->get_future();
    post([this, p, url] { p->set_value(fetch_now(url)); });
    return f;
}

std::future<std::string> NetService::lookup(const std::string& host) {
    auto p = std::make_shared<std::promise<std::string>>();
    auto f = p->get_future();
    post([this, p, host] { p->set_value(lookup_now(host)); });
    return f;
}

std::string NetService::lookup_now(const std::string& host) {
    uint32_t ip = 0;
    if (!valid_host(host) || bs_net_dns_lookup(host.c_str(), &ip) != 0) return {};
    char text[20];
    bs_net_format_ip(ip, text);
    return text;
}

WebPage NetService::fetch_now(const std::string& start) {
    WebPage page;
    page.url = start;
    std::vector<char> buf(kMaxBody);
    for (int hop = 0; hop < 6; ++hop) {
        Url u;
        if (!parse_url(page.url, u)) {
            page.error = "That address is not a web page this browser can open.";
            return page;
        }
        page.url = u.scheme + "://" + u.host + u.path;
        if (u.scheme == "https") {
            page.error = "This site needs HTTPS. BriansSoftwareNet has no TLS yet, so only plain http:// pages open here.";
            return page;
        }
        if (u.path.size() > kMaxPath) {
            page.error = "That address is too long for BriansSoftwareNet (1100 characters after the host name).";
            return page;
        }
        const int n = bs_net_http_get(u.host.c_str(), u.path.c_str(), buf.data(), kMaxBody);
        if (n == -1) { page.error = "Could not find " + u.host + "."; return page; }
        if (n == -2) { page.error = u.host + " did not accept the connection."; return page; }
        if (n == BS_NET_ERR_TIMEOUT) { page.error = u.host + " stopped answering."; return page; }
        if (n == BS_NET_ERR_RESET) { page.error = u.host + " closed the connection before the page was complete."; return page; }
        if (n <= 0) { page.error = u.host + " sent nothing back."; return page; }
        WebPage next;
        next.url = page.url;
        std::string location;
        if (!parse_http_response(std::string(buf.data(), static_cast<std::size_t>(n)), next, location)) {
            page.error = u.host + " did not answer with a web page.";
            return page;
        }
        next.truncated = next.truncated || n >= kMaxBody - 2;
        page = std::move(next);
        if (page.status >= 300 && page.status < 400 && !location.empty()) {
            page.url = resolve_link(u, location);
            continue;
        }
        page.ok = true;
        return page;
    }
    page.error = "Too many redirects.";
    return page;
}

} // namespace brians::ipados
