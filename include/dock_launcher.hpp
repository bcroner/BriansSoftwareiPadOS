#pragma once
#include <string>
#include <vector>

namespace brians::ipados {

struct AppEntry {
    std::string bundle_id;
    std::string display_name;
    std::string category;
    bool pinned_to_dock;
};

class DockLauncher {
public:
    DockLauncher();
    void pin_app(const std::string& bundle_id);
    [[nodiscard]] std::vector<AppEntry> dock_apps() const;
    [[nodiscard]] std::vector<AppEntry> search_spotlight(const std::string& query) const;

private:
    std::vector<AppEntry> registry_;
};

} // namespace brians::ipados
