#include "plugin_loader.hpp"
#include <dlfcn.h>
#include <filesystem>

namespace brians::ipados {

PluginLoader::~PluginLoader() {
    for (auto& p : plugins_) {
        if (p.handle) {
            dlclose(p.handle);
        }
    }
}

bool PluginLoader::load_plugin(const std::string& so_or_dylib_path) {
    void* handle = dlopen(so_or_dylib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        return false;
    }

    auto get_desc = reinterpret_cast<BsAppGetDescriptorFn>(dlsym(handle, "bsapp_get_descriptor"));
    auto render_fn = reinterpret_cast<BsAppRenderFrameFn>(dlsym(handle, "bsapp_render_frame"));
    if (!get_desc) {
        dlclose(handle);
        return false;
    }

    const BsAppDescriptor* desc = get_desc();
    if (!desc || desc->abi_version != BSAPP_ABI_VERSION) {
        dlclose(handle);
        return false;
    }

    plugins_.push_back(LoadedPlugin{
        .path = so_or_dylib_path,
        .bundle_id = desc->bundle_id ? desc->bundle_id : "org.brianssoftware.unknown",
        .display_name = desc->display_name ? desc->display_name : "Unnamed .bsapp",
        .version = desc->version ? desc->version : "0.1.0",
        .handle = handle,
        .render_fn = render_fn
    });
    return true;
}

void PluginLoader::scan_directory(const std::string& dir_path) {
    namespace fs = std::filesystem;
    if (!fs::exists(dir_path) || !fs::is_directory(dir_path)) {
        return;
    }
    for (const auto& entry : fs::directory_iterator(dir_path)) {
        if (entry.is_regular_file() && entry.path().extension() == ".bsapp") {
            load_plugin(entry.path().string());
        }
    }
}

} // namespace brians::ipados
