#include "dock_launcher.hpp"
#include <algorithm>
#include <cctype>

namespace brians::ipados {

DockLauncher::DockLauncher() {
    registry_ = {
        {"org.brianssoftware.files", "BriansFiles", "Productivity", true},
        {"org.brianssoftware.officesuite", "BriansOfficeSuite", "Productivity", true},
        {"org.brianssoftware.bdecad", "BDECAD Tablet", "Engineering", true},
        {"org.brianssoftware.notes", "BriansNotes (Stylus)", "Creativity", true},
        {"org.brianssoftware.terminal", "BriansTerminal", "Developer", true},
        {"org.brianssoftware.briansdb", "BriansDB Studio", "Developer", false},
        {"org.brianssoftware.gameengine", "BriansGamePlayer", "Games", false}
    };
}

void DockLauncher::pin_app(const std::string& bundle_id) {
    for (auto& app : registry_) {
        if (app.bundle_id == bundle_id) {
            app.pinned_to_dock = true;
        }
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
    std::string q_low = query;
    std::transform(q_low.begin(), q_low.end(), q_low.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    std::vector<AppEntry> matches;
    for (const auto& app : registry_) {
        std::string name_low = app.display_name;
        std::transform(name_low.begin(), name_low.end(), name_low.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (name_low.find(q_low) != std::string::npos) {
            matches.push_back(app);
        }
    }
    return matches;
}

} // namespace brians::ipados
