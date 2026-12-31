#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace brians::ipados {

struct FileInfo {
    std::string name;
    bool is_dir = false;
    uint64_t size = 0;
    int64_t modified_unix = 0;
};

// A folder the shell may use, and nothing outside it. Paths are relative with '/'
// separators; any path that would leave the root ("..", absolute, or through a
// symlink) is refused.
class Sandbox {
public:
    explicit Sandbox(std::filesystem::path root);

    [[nodiscard]] const std::filesystem::path& root() const { return root_; }
    [[nodiscard]] std::optional<std::filesystem::path> resolve(const std::string& rel) const;
    [[nodiscard]] std::vector<FileInfo> list(const std::string& rel) const; // folders first, then by name
    [[nodiscard]] bool exists(const std::string& rel) const;
    [[nodiscard]] bool is_dir(const std::string& rel) const;
    [[nodiscard]] std::optional<std::string> read(const std::string& rel, std::size_t max_bytes = 16u << 20) const;
    bool write(const std::string& rel, const std::string& data) const; // whole file or nothing
    bool append(const std::string& rel, const std::string& data) const;
    bool make_dir(const std::string& rel) const;
    bool rename(const std::string& from, const std::string& to) const; // never overwrites
    bool copy(const std::string& from, const std::string& to) const;
    bool remove(const std::string& rel, bool recursive) const;
    [[nodiscard]] std::string unique_name(const std::string& dir, const std::string& stem, const std::string& ext) const;

private:
    std::filesystem::path root_;
};

// <root>/Documents, <root>/Trash, <root>/Applications, <root>/Containers/<bundle id>, <root>/Library
class DeviceStorage {
public:
    explicit DeviceStorage(std::filesystem::path root);
    [[nodiscard]] const std::filesystem::path& root() const { return root_; }
    [[nodiscard]] const Sandbox& documents() const { return documents_; }
    [[nodiscard]] const Sandbox& trash() const { return trash_; }
    [[nodiscard]] const Sandbox& library() const { return library_; }
    [[nodiscard]] std::filesystem::path applications_dir() const { return root_ / "Applications"; }
    [[nodiscard]] std::filesystem::path container_for(const std::string& bundle_id) const;
    // Moves a document to Trash and returns the name it has there.
    std::optional<std::string> move_to_trash(const std::string& doc_path) const;
    bool restore_from_trash(const std::string& name) const; // back to the top of Documents
    bool empty_trash() const;

private:
    std::filesystem::path root_;
    Sandbox documents_, trash_, library_;
};

// key=value settings, one per line.
class Settings {
public:
    explicit Settings(const Sandbox& where, std::string file);
    [[nodiscard]] std::string get(const std::string& key, const std::string& fallback) const;
    [[nodiscard]] bool get_bool(const std::string& key, bool fallback) const;
    [[nodiscard]] float get_float(const std::string& key, float fallback) const;
    void set(const std::string& key, const std::string& value);
    void set_bool(const std::string& key, bool value) { set(key, value ? "1" : "0"); }
    void set_float(const std::string& key, float value);
    bool save_if_changed();

private:
    const Sandbox& where_;
    std::string file_;
    std::map<std::string, std::string> values_;
    bool dirty_ = false;
};

std::string file_extension(const std::string& path); // lower case, with the dot
std::string path_join(const std::string& dir, const std::string& name);
std::string format_size(uint64_t bytes);

} // namespace brians::ipados
