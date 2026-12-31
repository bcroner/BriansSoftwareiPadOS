#pragma once
#include "user_nat.hpp"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace brians::ipados {

struct Url {
    std::string scheme, host, path;
};
// Accepts "example.com/x" as http. False when the text is not a usable http(s) URL.
bool parse_url(const std::string& text, Url& out);
std::string resolve_link(const Url& base, const std::string& href);

struct WebPage {
    bool ok = false;
    int status = 0;
    std::string url;    // after redirects
    std::string error;  // plain-language reason when !ok
    std::string content_type;
    std::string body;
    bool truncated = false;
};

// Owns the one BriansSoftwareNet instance (the stack keeps global state) and runs
// it on a worker thread, because its calls block while they wait for packets.
class NetService {
public:
    explicit NetService(UserNat::Options options = {});
    ~NetService();

    std::future<WebPage> fetch(const std::string& url);
    std::future<std::string> lookup(const std::string& host); // dotted address, or empty

    [[nodiscard]] bool ready() const { return ready_; }
    [[nodiscard]] std::string address() const;

private:
    void run();
    void post(std::function<void()> job);
    WebPage fetch_now(const std::string& url);
    std::string lookup_now(const std::string& host);

    std::unique_ptr<UserNat> nat_;
    std::atomic<bool> ready_{false};
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    std::string address_;
    bool stop_ = false;
    std::thread thread_;
};

// Parses a raw HTTP response, including chunked bodies. False if it is not HTTP.
bool parse_http_response(const std::string& raw, WebPage& page, std::string& location);

} // namespace brians::ipados
