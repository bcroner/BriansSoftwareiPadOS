#pragma once
#include "bsapp_abi.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace brians::ipados {

// The BriansSoftwareiOS plugin ABI (frameworks/FoundationClean/plugin_loader.hpp,
// version 1). Its plugins draw with Dear ImGui directly, so they work only when
// built against the same ImGui version as this shell.
struct IosHostContext {
    const char* bundle_id;
    const char* container_path;
    float viewport_width;
    float viewport_height;
    void* imgui_context;
};
struct IosAppDescriptor {
    uint32_t abi_version;
    const char* bundle_id;
    const char* display_name;
    uint32_t accent_rgba;
    bool in_dock;
    void (*on_launch)(const IosHostContext* ctx);
    void (*on_render)(const IosHostContext* ctx);
    void (*on_terminate)(const IosHostContext* ctx);
};

struct LoadedPlugin {
    std::string path;
    std::string bundle_id;
    std::string display_name;
    std::string version;
    void* handle = nullptr;
    BsAppRenderFrameFn render_fn = nullptr;  // tablet plugins
    BsAppAttachHostFn attach_fn = nullptr;   // tablet plugins, version 2
    const IosAppDescriptor* ios = nullptr;   // iOS plugins
};

// Loads native code into this process, so only load plugins you trust.
class PluginLoader {
public:
    PluginLoader() = default;
    ~PluginLoader();
    PluginLoader(const PluginLoader&) = delete;
    PluginLoader& operator=(const PluginLoader&) = delete;

    // A .bsapp may be a library file, or a folder holding one (the iOS layout).
    bool load_plugin(const std::string& path);
    int scan_directory(const std::string& dir_path); // returns how many were newly loaded
    [[nodiscard]] const LoadedPlugin* find(const std::string& bundle_id) const;
    [[nodiscard]] const std::vector<std::unique_ptr<LoadedPlugin>>& plugins() const { return plugins_; }
    [[nodiscard]] const std::vector<std::string>& errors() const { return errors_; }

private:
    bool fail(const std::string& path, const std::string& why);
    std::vector<std::unique_ptr<LoadedPlugin>> plugins_;
    std::vector<std::string> errors_;
};

} // namespace brians::ipados
