#pragma once
#include "gesture_recognizer.hpp"
#include "stage_manager.hpp"
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace brians::ipados {

class App;
struct AppServices;
class DeviceStorage;
class Settings;
class NetService;
class DockLauncher;
class PluginLoader;

struct PlatformStatus {
    int battery_percent = -1; // -1: no battery
    bool charging = false;
};

// The tablet interface. Needs a current Dear ImGui context; knows nothing about SDL,
// so tests can drive it without a window.
class Shell {
public:
    static const char* const kVersion;

    Shell(const std::filesystem::path& data_dir, std::vector<std::filesystem::path> plugin_dirs);
    ~Shell();
    Shell(const Shell&) = delete;
    Shell& operator=(const Shell&) = delete;

    void frame(float width, float height, double now, const PlatformStatus& status); // between NewFrame() and Render()

    // Raw input the platform sees before ImGui does.
    void pointer_sample(float x, float y, uint64_t t_us);
    void touch(int phase, int64_t finger, float nx, float ny, float pressure, uint64_t t_us); // phase 0 down, 1 move, 2 up

    bool open_app(const std::string& bundle_id, WindowMode mode = WindowMode::StageFloating);
    bool open_document(const std::string& path);
    void load_demo();
    void perform(ShellGesture gesture);
    void save_all();
    [[nodiscard]] bool take_rotate_request();

    [[nodiscard]] StageManager& stage() { return stage_; }
    [[nodiscard]] AppServices& services() { return *svc_; }
    [[nodiscard]] App* app(const std::string& bundle_id) const;

private:
    enum class Overlay { None, Spotlight, Switcher, ControlCenter };
    struct Notice { std::string text; double at; };

    void build_services();
    void draw_home(float w, float h);
    void draw_status_bar(float w, const PlatformStatus& status);
    void draw_strip(float h);
    void draw_windows();
    void draw_window(uint64_t id);
    void draw_divider(float h);
    void draw_dock(float w, float h);
    void draw_spotlight(float w, float h);
    void draw_switcher(float w, float h);
    void draw_control_center(float w, float h);
    void draw_toasts(float w);
    void handle_keys();
    void close_window(uint64_t id);
    void save_session();
    void restore_session();
    int scan_plugins();
    void show(Overlay o);
    void stack(const std::vector<std::string>& order);
    void ensure_app(const std::string& bundle_id);

    std::unique_ptr<DeviceStorage> storage_;
    std::unique_ptr<Settings> settings_;
    std::unique_ptr<NetService> net_;
    std::unique_ptr<DockLauncher> dock_;
    std::unique_ptr<PluginLoader> plugins_; // must outlive apps_
    StageManager stage_{1376, 1032};
    std::unique_ptr<AppServices> svc_;
    std::map<std::string, std::unique_ptr<App>> apps_;
    std::vector<std::filesystem::path> plugin_dirs_;

    GestureRecognizer gestures_;
    std::vector<ShellGesture> pending_gestures_;
    Overlay overlay_ = Overlay::None;
    bool overlay_opened_ = false;
    std::string spotlight_;
    int spotlight_index_ = 0;
    std::vector<Notice> notices_;
    uint64_t focus_seen_ = 0;
    std::vector<std::string> stack_seen_;
    std::vector<uint64_t> to_close_;
    std::string session_seen_;
    double session_saved_at_ = 0;
    bool rotate_ = false;
    bool dark_ = true;
    bool first_frame_ = true;
};

} // namespace brians::ipados
