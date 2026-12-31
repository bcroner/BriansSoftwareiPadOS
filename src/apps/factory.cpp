#include "apps.hpp"
#include <utility>
#include <string>
#include <memory>

namespace brians::ipados {

std::unique_ptr<App> make_app(const std::string& id, AppServices& s) {
    static const std::pair<const char*, std::unique_ptr<App> (*)(AppServices&)> table[] = {
        {"org.brianssoftware.files", make_files},       {"org.brianssoftware.officesuite", make_office},
        {"org.brianssoftware.bdecad", make_cad},        {"org.brianssoftware.notes", make_notes},
        {"org.brianssoftware.terminal", make_terminal}, {"org.brianssoftware.web", make_web},
        {"org.brianssoftware.briansdb", make_db},       {"org.brianssoftware.gameengine", make_games},
        {"org.brianssoftware.settings", make_settings}};
    for (const auto& [name, make] : table) {
        if (id == name) return make(s);
    }
    return nullptr;
}

} // namespace brians::ipados
