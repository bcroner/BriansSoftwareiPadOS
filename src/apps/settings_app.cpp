#include "apps.hpp"
#include <vector>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
class SettingsApp final : public App {
public:
    using App::App;

    void draw(ImVec2, bool) override {
        section("Display");
        toggle("dark", "Dark appearance", true);
        if (ui::button("set:rotate", "Rotate screen")) svc.request_rotate();

        section("Multitasking");
        bool strip = svc.stage.stage_strip_enabled();
        if (ui::toggle("set:stage_strip", "Stage Strip", &strip)) {
            svc.settings.set_bool("stage_strip", strip);
            svc.stage.toggle_stage_strip(strip);
        }
        toggle("restore_session", "Reopen my apps at launch", true);

        section("Pen");
        toggle("palm_rejection", "Palm rejection", true);
        ui::text_dim("Ignores fingers while the pen draws and for a moment after it lifts.");
        toggle("stylus_only", "Draw with the pen only", false);

        section("Dock");
        for (const auto& a : std::vector<AppEntry>(svc.dock.apps())) {
            bool on = a.pinned_to_dock;
            if (ui::toggle("set:dock:" + a.bundle_id, a.display_name, &on)) {
                svc.dock.pin_app(a.bundle_id, on);
                svc.settings.set_bool("dock." + a.bundle_id, on);
            }
        }

        section("Plugins");
        ui::text_dim("Put .bsapp plugins in the Applications folder of the data folder below. A plugin is native code with full access to this computer, so add only ones you trust.");
        if (ui::button("set:scan", "Look for new plugins")) {
            const int n = svc.scan_plugins();
            svc.notify(n == 0 ? "No new plugins" : std::to_string(n) + (n == 1 ? " plugin added" : " plugins added"));
        }
        for (const auto& p : svc.plugins.plugins()) ImGui::BulletText("%s %s", p->display_name.c_str(), p->version.c_str());
        for (const auto& e : svc.plugins.errors()) ui::text_dim(e);

        section("About");
        ImGui::Text("BriansiPadOS %s", svc.version.c_str());
        ImGui::Text("Network address: %s", svc.net.ready() ? svc.net.address().c_str() : "none");
        ImGui::TextWrapped("Data folder: %s", svc.storage.root().string().c_str());
        ui::text_dim("Free software under the GNU Affero General Public License, version 3 or later.");
    }

private:
    void section(const char* name) {
        ImGui::Dummy({0, 6});
        ui::heading(name);
    }
    void toggle(const char* key, const char* label, bool fallback) {
        bool v = svc.settings.get_bool(key, fallback);
        if (ui::toggle(std::string("set:") + key, label, &v)) svc.settings.set_bool(key, v);
    }
};
} // namespace

std::unique_ptr<App> make_settings(AppServices& s) { return std::make_unique<SettingsApp>(s); }

} // namespace brians::ipados
