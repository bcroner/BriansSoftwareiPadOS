#include "plugin_loader.hpp"
#include <algorithm>
#include <dlfcn.h>
#include <utility>
#include <vector>
#include <string>
#include <memory>
#include <filesystem>

namespace brians::ipados {

namespace fs = std::filesystem;

PluginLoader::~PluginLoader() {
    for (auto& p : plugins_) {
        if (p->handle) dlclose(p->handle);
    }
}

bool PluginLoader::fail(const std::string& path, const std::string& why) {
    const std::string line = fs::path(path).filename().string() + ": " + why;
    if (std::find(errors_.begin(), errors_.end(), line) == errors_.end()) errors_.push_back(line);
    return false;
}

const LoadedPlugin* PluginLoader::find(const std::string& bundle_id) const {
    for (const auto& p : plugins_) {
        if (p->bundle_id == bundle_id) return p.get();
    }
    return nullptr;
}

bool PluginLoader::load_plugin(const std::string& path) {
    for (const auto& p : plugins_) if (p->path == path) return false; // already loaded
    std::error_code ec;
    std::string binary = path;
    if (fs::is_directory(path, ec)) {
        binary.clear();
        for (const auto& f : fs::directory_iterator(path, ec)) {
            const auto ext = f.path().extension();
            if (f.is_regular_file(ec) && (ext == ".so" || ext == ".dylib")) binary = f.path().string();
        }
        if (binary.empty()) return fail(path, "the folder holds no .so or .dylib");
    }

    void* handle = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* why = dlerror();
        return fail(path, why ? why : "could not be opened");
    }
    auto p = std::make_unique<LoadedPlugin>();
    p->path = path;

    if (auto get_desc = reinterpret_cast<BsAppGetDescriptorFn>(dlsym(handle, "bsapp_get_descriptor"))) {
        const BsAppDescriptor* d = get_desc();
        if (!d || d->abi_version < BSAPP_ABI_OLDEST_SUPPORTED || d->abi_version > BSAPP_ABI_VERSION) {
            dlclose(handle);
            return fail(path, "made for a different plugin version");
        }
        p->bundle_id = d->bundle_id ? d->bundle_id : "";
        p->display_name = d->display_name ? d->display_name : "";
        p->version = d->version ? d->version : "0.1.0";
        p->render_fn = reinterpret_cast<BsAppRenderFrameFn>(dlsym(handle, "bsapp_render_frame"));
        if (d->abi_version >= 2) p->attach_fn = reinterpret_cast<BsAppAttachHostFn>(dlsym(handle, "bsapp_attach_host"));
    } else if (auto entry = reinterpret_cast<const IosAppDescriptor* (*)()>(dlsym(handle, "bsios_plugin_entry"))) {
        const IosAppDescriptor* d = entry();
        if (!d || d->abi_version != 1) {
            dlclose(handle);
            return fail(path, "made for a different plugin version");
        }
        p->bundle_id = d->bundle_id ? d->bundle_id : "";
        p->display_name = d->display_name ? d->display_name : "";
        p->version = "iOS";
        p->ios = d;
    } else {
        dlclose(handle);
        return fail(path, "not a .bsapp plugin");
    }
    if (p->bundle_id.empty() || p->display_name.empty() || find(p->bundle_id)) {
        const bool twice = !p->bundle_id.empty() && find(p->bundle_id);
        dlclose(handle);
        return fail(path, twice ? "another app already uses its bundle ID" : "has no name or bundle ID");
    }
    p->handle = handle;
    plugins_.push_back(std::move(p));
    return true;
}

int PluginLoader::scan_directory(const std::string& dir_path) {
    std::error_code ec;
    std::vector<std::string> found;
    for (fs::directory_iterator it(dir_path, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".bsapp") found.push_back(it->path().string());
    }
    std::sort(found.begin(), found.end());
    int n = 0;
    for (const auto& f : found) n += load_plugin(f) ? 1 : 0;
    return n;
}

} // namespace brians::ipados
