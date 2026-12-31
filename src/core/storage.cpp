#include "storage.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <sstream>
#include <utility>
#include <optional>
#include <vector>
#include <string>
#include <filesystem>

namespace brians::ipados {

namespace fs = std::filesystem;

Sandbox::Sandbox(fs::path root) {
    std::error_code ec;
    fs::create_directories(root, ec);
    root_ = fs::canonical(root, ec);
    if (ec) root_ = fs::absolute(root);
}

std::optional<fs::path> Sandbox::resolve(const std::string& rel) const {
    if (rel.find('\0') != std::string::npos) return std::nullopt;
    const fs::path r(rel);
    if (r.is_absolute()) return std::nullopt;
    std::error_code ec;
    fs::path full = (root_ / r).lexically_normal();
    // weakly_canonical follows symlinks in the part that exists.
    fs::path real = fs::weakly_canonical(full, ec);
    if (ec) return std::nullopt;
    auto [root_end, unused] = std::mismatch(root_.begin(), root_.end(), real.begin(), real.end());
    (void)unused;
    if (root_end != root_.end()) return std::nullopt;
    return real;
}

std::vector<FileInfo> Sandbox::list(const std::string& rel) const {
    std::vector<FileInfo> out;
    const auto dir = resolve(rel);
    if (!dir) return out;
    std::error_code ec;
    for (fs::directory_iterator it(*dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        FileInfo f;
        f.name = it->path().filename().string();
        if (f.name.empty() || f.name[0] == '.') continue;
        f.is_dir = it->is_directory(e2);
        if (!f.is_dir) {
            f.size = it->file_size(e2);
            if (e2) f.size = 0;
        }
        const auto t = it->last_write_time(e2);
        if (!e2) {
            const auto age = std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - t);
            f.modified_unix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() - age.count();
        }
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const FileInfo& a, const FileInfo& b) {
        if (a.is_dir != b.is_dir) return a.is_dir;
        return a.name < b.name;
    });
    return out;
}

bool Sandbox::exists(const std::string& rel) const {
    const auto p = resolve(rel);
    std::error_code ec;
    return p && fs::exists(*p, ec);
}

bool Sandbox::is_dir(const std::string& rel) const {
    const auto p = resolve(rel);
    std::error_code ec;
    return p && fs::is_directory(*p, ec);
}

std::optional<std::string> Sandbox::read(const std::string& rel, std::size_t max_bytes) const {
    const auto p = resolve(rel);
    std::error_code ec;
    if (!p || !fs::is_regular_file(*p, ec)) return std::nullopt;
    const auto size = fs::file_size(*p, ec);
    if (ec || size > max_bytes) return std::nullopt;
    std::ifstream in(*p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream os;
    os << in.rdbuf();
    return os.str();
}

bool Sandbox::write(const std::string& rel, const std::string& data) const {
    const auto p = resolve(rel);
    std::error_code ec;
    if (!p || *p == root_ || fs::is_directory(*p, ec)) return false;
    fs::create_directories(p->parent_path(), ec);
    fs::path tmp = *p;
    tmp.replace_filename("." + p->filename().string() + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, *p, ec);
    if (ec) {
        std::error_code e2;
        fs::remove(tmp, e2);
        return false;
    }
    return true;
}

bool Sandbox::append(const std::string& rel, const std::string& data) const {
    const auto p = resolve(rel);
    std::error_code ec;
    if (!p || *p == root_ || fs::is_directory(*p, ec)) return false;
    fs::create_directories(p->parent_path(), ec);
    std::ofstream out(*p, std::ios::binary | std::ios::app);
    out << data;
    out.flush();
    return static_cast<bool>(out);
}

bool Sandbox::make_dir(const std::string& rel) const {
    const auto p = resolve(rel);
    std::error_code ec;
    return p && fs::create_directories(*p, ec) && !ec;
}

bool Sandbox::rename(const std::string& from, const std::string& to) const {
    const auto a = resolve(from), b = resolve(to);
    std::error_code ec;
    if (!a || !b || *a == root_ || !fs::exists(*a, ec) || fs::exists(*b, ec)) return false;
    fs::rename(*a, *b, ec);
    return !ec;
}

bool Sandbox::copy(const std::string& from, const std::string& to) const {
    const auto a = resolve(from), b = resolve(to);
    std::error_code ec;
    if (!a || !b || !fs::is_regular_file(*a, ec) || fs::exists(*b, ec)) return false;
    return fs::copy_file(*a, *b, ec) && !ec;
}

bool Sandbox::remove(const std::string& rel, bool recursive) const {
    const auto p = resolve(rel);
    std::error_code ec;
    if (!p || *p == root_ || !fs::exists(*p, ec)) return false;
    // Never delete a folder that holds the root.
    if (recursive) return fs::remove_all(*p, ec) > 0 && !ec;
    return fs::remove(*p, ec) && !ec;
}

std::string Sandbox::unique_name(const std::string& dir, const std::string& stem, const std::string& ext) const {
    std::string name = stem + ext;
    for (int i = 2; exists(path_join(dir, name)); ++i) name = stem + " " + std::to_string(i) + ext;
    return name;
}

DeviceStorage::DeviceStorage(fs::path root)
    : root_(std::move(root)), documents_(root_ / "Documents"), trash_(root_ / "Trash"), library_(root_ / "Library") {
    std::error_code ec;
    fs::create_directories(applications_dir(), ec);
}

fs::path DeviceStorage::container_for(const std::string& bundle_id) const {
    std::string safe;
    for (char c : bundle_id) {
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
        safe += ok ? c : '_';
    }
    if (safe.empty() || safe[0] == '.') safe = "_" + safe;
    fs::path p = root_ / "Containers" / safe;
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}

std::optional<std::string> DeviceStorage::move_to_trash(const std::string& doc_path) const {
    const auto from = documents_.resolve(doc_path);
    std::error_code ec;
    if (!from || *from == documents_.root() || !fs::exists(*from, ec)) return std::nullopt;
    const std::string name = trash_.unique_name("", from->stem().string(), from->extension().string());
    fs::rename(*from, trash_.root() / name, ec);
    if (ec) return std::nullopt;
    return name;
}

bool DeviceStorage::restore_from_trash(const std::string& name) const {
    const auto from = trash_.resolve(name);
    std::error_code ec;
    if (!from || *from == trash_.root() || !fs::exists(*from, ec)) return false;
    fs::rename(*from, documents_.root() / documents_.unique_name("", from->stem().string(), from->extension().string()), ec);
    return !ec;
}

bool DeviceStorage::empty_trash() const {
    bool ok = true;
    for (const auto& f : trash_.list("")) ok = trash_.remove(f.name, true) && ok;
    return ok;
}

Settings::Settings(const Sandbox& where, std::string file) : where_(where), file_(std::move(file)) {
    const auto text = where_.read(file_);
    if (!text) return;
    std::istringstream is(*text);
    std::string line;
    while (std::getline(is, line)) {
        const auto eq = line.find('=');
        if (eq != std::string::npos && eq > 0) values_[line.substr(0, eq)] = line.substr(eq + 1);
    }
}

std::string Settings::get(const std::string& key, const std::string& fallback) const {
    const auto it = values_.find(key);
    return it == values_.end() ? fallback : it->second;
}

bool Settings::get_bool(const std::string& key, bool fallback) const {
    return get(key, fallback ? "1" : "0") == "1";
}

float Settings::get_float(const std::string& key, float fallback) const {
    std::istringstream is(get(key, ""));
    is.imbue(std::locale::classic());
    float v = 0;
    return (is >> v) && std::isfinite(v) ? v : fallback;
}

void Settings::set(const std::string& key, const std::string& value) {
    std::string clean = value;
    std::replace(clean.begin(), clean.end(), '\n', ' ');
    auto it = values_.find(key);
    if (it != values_.end() && it->second == clean) return;
    values_[key] = clean;
    dirty_ = true;
}

void Settings::set_float(const std::string& key, float value) {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << value;
    set(key, os.str());
}

bool Settings::save_if_changed() {
    if (!dirty_) return true;
    std::string out;
    for (const auto& [k, v] : values_) out += k + "=" + v + "\n";
    if (!where_.write(file_, out)) return false;
    dirty_ = false;
    return true;
}

std::string file_extension(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return e;
}

std::string path_join(const std::string& dir, const std::string& name) {
    return dir.empty() ? name : dir + "/" + name;
}

std::string format_size(uint64_t bytes) {
    const char* unit[] = {"B", "KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
    char buf[32];
    std::snprintf(buf, sizeof(buf), u == 0 ? "%.0f %s" : "%.1f %s", v, unit[u]);
    return buf;
}

} // namespace brians::ipados
