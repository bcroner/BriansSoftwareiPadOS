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
    bool register_app(const AppEntry& app); // false if the bundle ID is taken
    void pin_app(const std::string& bundle_id, bool pinned = true);
    [[nodiscard]] const AppEntry* find(const std::string& bundle_id) const;
    [[nodiscard]] const std::vector<AppEntry>& apps() const { return registry_; }
    [[nodiscard]] std::vector<AppEntry> dock_apps() const;
    // Best match first: name prefix, then word prefix, then anywhere in the name or category.
    [[nodiscard]] std::vector<AppEntry> search_spotlight(const std::string& query) const;

private:
    std::vector<AppEntry> registry_;
};

} // namespace brians::ipados
