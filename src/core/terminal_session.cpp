#include "terminal_session.hpp"
#include "spreadsheet.hpp"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <utility>
#include <vector>
#include <string>

namespace brians::ipados {

TerminalSession::TerminalSession(const Sandbox& files, Host host) : files_(files), host_(std::move(host)) {
    print("BriansTerminal. Type help for the commands.");
}

void TerminalSession::print(const std::string& text) {
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) lines_.push_back(line);
    if (lines_.size() > 5000) lines_.erase(lines_.begin(), lines_.end() - 4000);
}

std::vector<std::string> TerminalSession::split(const std::string& line, bool& unterminated) {
    std::vector<std::string> out;
    std::string cur;
    char quote = 0;
    bool any = false;
    auto push = [&] {
        if (any) out.push_back(cur);
        cur.clear();
        any = false;
    };
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) quote = 0;
            else cur += c;
        } else if (c == '"' || c == '\'') {
            quote = c;
            any = true;
        } else if (c == ' ' || c == '\t') push();
        else if (c == '>') {
            push();
            const bool twice = i + 1 < line.size() && line[i + 1] == '>';
            out.push_back(twice ? "\x01>>" : "\x01>"); // marked, so a quoted ">" stays text
            if (twice) ++i;
        } else {
            cur += c;
            any = true;
        }
    }
    push();
    unterminated = quote != 0;
    return out;
}

// Path from the Documents root, with "." and ".." folded.
std::string TerminalSession::absolute(const std::string& arg) const {
    const std::string joined = !arg.empty() && arg[0] == '/' ? arg.substr(1) : cwd_ + "/" + arg;
    std::vector<std::string> parts;
    std::istringstream is(joined);
    std::string seg;
    while (std::getline(is, seg, '/')) {
        if (seg.empty() || seg == ".") continue;
        if (seg == "..") { if (!parts.empty()) parts.pop_back(); }
        else parts.push_back(seg);
    }
    std::string out;
    for (const auto& p : parts) out += (out.empty() ? "" : "/") + p;
    return out;
}

std::vector<std::string> TerminalSession::complete(const std::string& partial) const {
    const auto slash = partial.rfind('/');
    const std::string dir = slash == std::string::npos ? "" : partial.substr(0, slash + 1);
    const std::string stem = slash == std::string::npos ? partial : partial.substr(slash + 1);
    std::vector<std::string> out;
    for (const auto& f : files_.list(absolute(dir))) {
        if (f.name.starts_with(stem)) out.push_back(dir + f.name + (f.is_dir ? "/" : ""));
    }
    return out;
}

void TerminalSession::run(const std::string& line) {
    lines_.push_back(prompt() + line);
    if (line.find_first_not_of(" \t") == std::string::npos) return;
    if (history_.empty() || history_.back() != line) history_.push_back(line);
    bool open_quote = false;
    auto args = split(line, open_quote);
    if (open_quote) { print("missing closing quote"); return; }

    std::string target;
    bool append = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i][0] != '\x01') continue;
        if (i + 2 != args.size() || i == 0) { print("usage: command > file"); return; }
        append = args[i] == "\x01>>";
        target = args[i + 1];
        args.resize(i);
        break;
    }
    const std::string out = execute(args);
    if (clear_) {
        clear_ = false;
        lines_.clear();
        return;
    }
    if (target.empty()) { print(out); return; }
    const std::string path = absolute(target);
    const std::string data = out.empty() || out.back() == '\n' ? out : out + "\n";
    if (!(append ? files_.append(path, data) : files_.write(path, data))) print("cannot write " + target);
}

std::string TerminalSession::execute(const std::vector<std::string>& args) {
    if (args.empty()) return {};
    const std::string& cmd = args[0];
    const std::size_t n = args.size();
    auto arg = [&](std::size_t i) { return i < n ? args[i] : std::string(); };
    auto rest = [&] {
        std::string s;
        for (std::size_t i = 1; i < n; ++i) s += (i > 1 ? " " : "") + args[i];
        return s;
    };
    auto read = [&](const std::string& f, std::string& out) {
        auto t = files_.read(absolute(f));
        if (t) out = *t;
        return t.has_value();
    };

    if (cmd == "help") {
        return "Files:   ls cd pwd cat head wc grep echo touch mkdir cp mv rm (rm -r for folders)\n"
               "         command > file writes the output, >> adds to it\n"
               "Apps:    open <app>  close <app>  ps\n"
               "Network: nslookup <host>  http <address>\n"
               "Other:   calc <expression>  date  uname  history  clear";
    }
    if (cmd == "clear") { clear_ = true; return {}; }
    if (cmd == "pwd") return "/" + cwd_;
    if (cmd == "echo") return rest();
    if (cmd == "uname") return "BriansiPadOS " + host_.version;
    if (cmd == "date") {
        const std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_r(&t, &tm);
        char buf[64];
        std::strftime(buf, sizeof(buf), "%a %b %e %H:%M:%S %Z %Y", &tm);
        return buf;
    }
    if (cmd == "history") {
        std::string s;
        for (std::size_t i = 0; i < history_.size(); ++i) s += std::to_string(i + 1) + "  " + history_[i] + "\n";
        return s;
    }
    if (cmd == "calc") {
        if (n < 2) return "usage: calc 2 * (3 + 4)";
        Spreadsheet s;
        s.set(0, 0, "=" + rest());
        return s.display(0, 0);
    }
    if (cmd == "cd") {
        const std::string to = n < 2 ? "" : absolute(arg(1));
        if (!files_.is_dir(to)) return "cd: no such folder: " + arg(1);
        cwd_ = to;
        return {};
    }
    if (cmd == "ls") {
        const std::string dir = absolute(arg(1));
        if (!files_.exists(dir)) return "ls: no such file or folder: " + arg(1);
        if (!files_.is_dir(dir)) return arg(1);
        std::string s;
        for (const auto& f : files_.list(dir)) s += f.is_dir ? f.name + "/\n" : f.name + "  " + format_size(f.size) + "\n";
        return s;
    }
    if (cmd == "cat" || cmd == "head" || cmd == "wc") {
        if (n < 2) return "usage: " + cmd + " <file>";
        std::string s;
        for (std::size_t i = 1; i < n; ++i) {
            std::string t;
            if (!read(args[i], t)) { s += cmd + ": cannot read " + args[i] + "\n"; continue; }
            if (cmd == "cat") s += t;
            else if (cmd == "head") {
                std::istringstream is(t);
                std::string l;
                for (int k = 0; k < 10 && std::getline(is, l); ++k) s += l + "\n";
            } else {
                std::istringstream is(t);
                std::string w;
                std::size_t words = 0;
                while (is >> w) ++words;
                s += std::to_string(std::count(t.begin(), t.end(), '\n')) + " lines, " + std::to_string(words) + " words, " +
                     std::to_string(t.size()) + " bytes  " + args[i] + "\n";
            }
        }
        return s;
    }
    if (cmd == "grep") {
        std::string t, s, l;
        if (n != 3) return "usage: grep <text> <file>";
        if (!read(arg(2), t)) return "grep: cannot read " + arg(2);
        std::istringstream is(t);
        while (std::getline(is, l)) if (l.find(arg(1)) != std::string::npos) s += l + "\n";
        return s;
    }
    if (cmd == "touch") {
        if (n != 2) return "usage: touch <file>";
        return files_.append(absolute(arg(1)), "") ? "" : "touch: cannot create " + arg(1);
    }
    if (cmd == "mkdir") {
        if (n != 2) return "usage: mkdir <folder>";
        return files_.make_dir(absolute(arg(1))) ? "" : "mkdir: cannot create " + arg(1);
    }
    if (cmd == "cp" || cmd == "mv") {
        if (n != 3) return "usage: " + cmd + " <from> <to>";
        const std::string from = absolute(arg(1));
        std::string to = absolute(arg(2));
        if (files_.is_dir(to)) to = path_join(to, std::filesystem::path(from).filename().string());
        const bool ok = cmd == "cp" ? files_.copy(from, to) : files_.rename(from, to);
        return ok ? "" : cmd + ": could not " + (cmd == "cp" ? "copy " : "move ") + arg(1) + (files_.exists(to) ? " (the destination exists)" : "");
    }
    if (cmd == "rm") {
        const bool rec = arg(1) == "-r";
        const std::string what = arg(rec ? 2 : 1);
        if (what.empty()) return "usage: rm <file>  or  rm -r <folder>";
        const std::string p = absolute(what);
        if (p.empty()) return "rm: refusing to remove all of Documents";
        if (files_.is_dir(p) && !rec) return "rm: " + what + " is a folder (use rm -r)";
        if (cwd_ == p || cwd_.starts_with(p + "/")) return "rm: you are inside " + what;
        return files_.remove(p, rec) ? "" : "rm: cannot remove " + what;
    }
    if (cmd == "ps") return host_.list_windows ? host_.list_windows() : "";
    if (cmd == "open" || cmd == "close") {
        if (n < 2) return "usage: " + cmd + " <app>";
        const auto& f = cmd == "open" ? host_.open_app : host_.close_app;
        return f ? f(rest()) : "not available";
    }
    if (cmd == "nslookup" || cmd == "http") {
        if (n != 2) return "usage: " + cmd + (cmd == "http" ? " <address>" : " <host>");
        const auto& f = cmd == "http" ? host_.fetch : host_.lookup;
        if (!f) return "no network";
        f(arg(1));
        return {};
    }
    return cmd + ": unknown command. Type help for the list.";
}

} // namespace brians::ipados
