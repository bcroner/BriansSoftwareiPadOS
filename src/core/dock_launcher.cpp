#include "dock_launcher.hpp"
#include <algorithm>
#include <cctype>
#include <utility>
#include <vector>
#include <string>

namespace brians::ipados {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

DockLauncher::DockLauncher() {
    registry_ = {
        {"org.brianssoftware.files", "BriansFiles", "Productivity", true},
        {"org.brianssoftware.officesuite", "BriansOfficeSuite", "Productivity", true},
        {"org.brianssoftware.bdecad", "BDECAD Tablet", "Engineering", true},
        {"org.brianssoftware.notes", "BriansNotes", "Creativity", true},
        {"org.brianssoftware.terminal", "BriansTerminal", "Developer", true},
        {"org.brianssoftware.web", "BriansWeb", "Internet", true},
        {"org.brianssoftware.briansdb", "BriansDB Studio", "Developer", false},
        {"org.brianssoftware.gameengine", "BriansGamePlayer", "Games", false},
        {"org.brianssoftware.settings", "Settings", "System", true}
    };
}

const AppEntry* DockLauncher::find(const std::string& bundle_id) const {
    for (const auto& app : registry_) {
        if (app.bundle_id == bundle_id) return &app;
    }
    return nullptr;
}

bool DockLauncher::register_app(const AppEntry& app) {
    if (find(app.bundle_id)) return false;
    registry_.push_back(app);
    return true;
}

void DockLauncher::pin_app(const std::string& bundle_id, bool pinned) {
    for (auto& app : registry_) {
        if (app.bundle_id == bundle_id) app.pinned_to_dock = pinned;
    }
}

std::vector<AppEntry> DockLauncher::dock_apps() const {
    std::vector<AppEntry> out;
    for (const auto& app : registry_) {
        if (app.pinned_to_dock) out.push_back(app);
    }
    return out;
}

std::vector<AppEntry> DockLauncher::search_spotlight(const std::string& query) const {
    const std::string q = lower(query);
    if (q.empty()) return {};
    std::vector<std::pair<int, AppEntry>> ranked;
    for (const auto& app : registry_) {
        const std::string name = lower(app.display_name);
        const auto at = name.find(q);
        int rank = -1;
        if (at == 0 || (name.starts_with("brians") && at == 6)) rank = 0;
        else if (at != std::string::npos && name[at - 1] == ' ') rank = 1;
        else if (at != std::string::npos) rank = 2;
        else if (lower(app.category).find(q) != std::string::npos) rank = 3;
        if (rank >= 0) ranked.emplace_back(rank, app);
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<AppEntry> matches;
    for (auto& r : ranked) matches.push_back(std::move(r.second));
    return matches;
}

} // namespace brians::ipados
