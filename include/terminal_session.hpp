#pragma once
#include "storage.hpp"
#include <functional>
#include <string>
#include <vector>

namespace brians::ipados {

// The command interpreter behind BriansTerminal. It works on the Documents
// sandbox only and never starts host programs.
class TerminalSession {
public:
    struct Host {
        std::function<std::string()> list_windows;
        std::function<std::string(const std::string&)> open_app;  // reply text
        std::function<std::string(const std::string&)> close_app; // reply text
        std::function<void(const std::string&)> lookup;           // replies later through print()
        std::function<void(const std::string&)> fetch;            // replies later through print()
        std::string version;
    };
    TerminalSession(const Sandbox& files, Host host);

    void run(const std::string& line);
    void print(const std::string& text); // splits on newlines
    [[nodiscard]] const std::vector<std::string>& lines() const { return lines_; }
    [[nodiscard]] const std::vector<std::string>& history() const { return history_; }
    [[nodiscard]] std::string prompt() const { return "/" + cwd_ + " $ "; }
    [[nodiscard]] std::vector<std::string> complete(const std::string& partial_path) const;

    static std::vector<std::string> split(const std::string& line, bool& unterminated);

private:
    std::string absolute(const std::string& arg) const;
    std::string execute(const std::vector<std::string>& args);
    const Sandbox& files_;
    Host host_;
    std::string cwd_;
    std::vector<std::string> lines_, history_;
    bool clear_ = false;
};

} // namespace brians::ipados
