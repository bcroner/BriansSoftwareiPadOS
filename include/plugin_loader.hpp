#pragma once
#include "bsapp_abi.h"
#include <string>
#include <vector>

namespace brians::ipados {

struct LoadedPlugin {
    std::string path;
    std::string bundle_id;
    std::string display_name;
    std::string version;
    void* handle = nullptr;
    BsAppRenderFrameFn render_fn = nullptr;
};

class PluginLoader {
public:
    ~PluginLoader();
    bool load_plugin(const std::string& so_or_dylib_path);
    void scan_directory(const std::string& dir_path);
    [[nodiscard]] const std::vector<LoadedPlugin>& plugins() const { return plugins_; }

private:
    std::vector<LoadedPlugin> plugins_;
};

} // namespace brians::ipados
