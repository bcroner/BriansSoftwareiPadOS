#pragma once
#include "db_session.hpp"
#include "dock_launcher.hpp"
#include "net_service.hpp"
#include "plugin_loader.hpp"
#include "stage_manager.hpp"
#include "storage.hpp"
#include "ui.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <utility>

namespace brians::ipados {

struct PointerSample {
    float x, y;
    uint64_t t_us;
};

// What the shell offers to an app.
struct AppServices {
    DeviceStorage& storage;
    Settings& settings;
    NetService& net;
    DockLauncher& dock;
    StageManager& stage;
    PluginLoader& plugins;

    std::function<bool(const std::string& bundle_id)> open_app;
    std::function<void(const std::string& bundle_id)> close_app;
    std::function<bool(const std::string& doc_path)> open_document; // picks the app by file type
    std::function<void(const std::string& from, const std::string& to)> document_moved; // to is empty when deleted
    std::function<void(const std::string& text)> notify;
    std::function<int()> scan_plugins;
    std::function<void()> request_rotate;

    // Refreshed every frame.
    double now = 0;
    uint64_t now_us = 0;
    float dt = 0;
    bool finger = false;       // the pointer is a finger, not a pen or mouse
    bool multi_touch = false;  // a shell gesture is in progress
    float touch_pressure = 0;  // 0 when the hardware does not report it
    std::vector<PointerSample> samples{}; // every pointer move since the last frame, in screen points
    std::string version{};
};

class App {
public:
    explicit App(AppServices& s) : svc(s) {}
    virtual ~App() = default;
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    virtual void draw(ImVec2 size, bool focused) = 0;
    virtual bool open_document(const std::string&) { return false; }
    virtual void document_moved(const std::string&, const std::string&) {}
    virtual void undo() {}
    virtual void redo() {}
    virtual void save() {}

protected:
    AppServices& svc;
};

// One open file in an app: naming, opening, and saving a second after the last change.
class DocSlot {
public:
    using Get = std::function<std::string()>;
    using Set = std::function<bool(const std::string&)>;
    using Reset = std::function<void()>;
    DocSlot(AppServices& s, std::string id, std::string folder, std::string stem, std::vector<std::string> exts, Get get, Set set, Reset reset)
        : svc_(s), id_(std::move(id)), folder_(std::move(folder)), stem_(std::move(stem)), exts_(std::move(exts)),
          get_(std::move(get)), set_(std::move(set)), reset_(std::move(reset)) {}

    void touch() { if (dirty_since_ < 0) dirty_since_ = svc_.now; last_change_ = svc_.now; }
    void tick();
    bool flush();
    bool open(const std::string& path);
    void create();
    void moved(const std::string& from, const std::string& to);
    void toolbar(); // New, Open and the file name; leaves the cursor on the same line
    [[nodiscard]] const std::string& path() const { return path_; }
    [[nodiscard]] std::string name() const;

private:
    AppServices& svc_;
    std::string id_, folder_, stem_;
    std::vector<std::string> exts_;
    Get get_;
    Set set_;
    Reset reset_;
    std::string path_, rename_;
    double dirty_since_ = -1, last_change_ = 0;
};

std::unique_ptr<App> make_app(const std::string& bundle_id, AppServices& services);
std::unique_ptr<App> make_plugin_app(const LoadedPlugin& plugin, AppServices& services);

} // namespace brians::ipados
