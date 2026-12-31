#include "app.hpp"
#include <algorithm>
#include <filesystem>
#include <vector>
#include <string>

namespace brians::ipados {

std::string DocSlot::name() const {
    return path_.empty() ? std::string("Untitled") : std::filesystem::path(path_).stem().string();
}

void DocSlot::tick() {
    // Save once the person pauses, and at least every 5 seconds while they work.
    if (dirty_since_ >= 0 && (svc_.now - last_change_ > 1.0 || svc_.now - dirty_since_ > 5.0)) flush();
}

bool DocSlot::flush() {
    if (dirty_since_ < 0) return true;
    const auto& docs = svc_.storage.documents();
    if (path_.empty()) path_ = path_join(folder_, docs.unique_name(folder_, stem_, exts_[0]));
    if (!docs.write(path_, get_())) {
        svc_.notify("Could not save " + name());
        last_change_ = dirty_since_ = svc_.now; // try again later, without a message every frame
        return false;
    }
    dirty_since_ = -1;
    return true;
}

bool DocSlot::open(const std::string& path) {
    if (!flush()) return false;
    const auto text = svc_.storage.documents().read(path);
    if (!text || !set_(*text)) {
        svc_.notify("Could not open " + std::filesystem::path(path).filename().string());
        return false;
    }
    path_ = path;
    dirty_since_ = -1;
    return true;
}

void DocSlot::create() {
    if (!flush()) return;
    reset_();
    path_.clear();
    dirty_since_ = -1;
}

void DocSlot::moved(const std::string& from, const std::string& to) {
    if (path_.empty() || (path_ != from && !path_.starts_with(from + "/"))) return;
    if (to.empty()) {
        // Trashed while open: start a new document rather than bringing the file back.
        path_.clear();
        dirty_since_ = -1;
        reset_();
    } else {
        path_ = to + path_.substr(from.size());
    }
}

void DocSlot::toolbar() {
    const auto& docs = svc_.storage.documents();
    if (ui::button(id_ + ":new", "New")) create();
    ImGui::SameLine();
    if (ui::button(id_ + ":open", "Open")) ImGui::OpenPopup((id_ + "open").c_str());
    if (ImGui::BeginPopup((id_ + "open").c_str())) {
        std::vector<std::string> found;
        for (const std::string& dir : {folder_, std::string()}) {
            for (const auto& f : docs.list(dir)) {
                if (!f.is_dir && std::find(exts_.begin(), exts_.end(), file_extension(f.name)) != exts_.end()) found.push_back(path_join(dir, f.name));
            }
        }
        if (found.empty()) ImGui::TextDisabled("No documents yet");
        ImGui::BeginChild("files", {280, std::min(320.0f, 44.0f * static_cast<float>(found.size()) + 4)});
        for (const auto& f : found) {
            if (ui::button(id_ + ":file:" + f, std::filesystem::path(f).filename().string(), {-1, 0}, f == path_ ? ui::Tone::Selected : ui::Tone::Quiet)) {
                open(f);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ui::button(id_ + ":name", ui::elide(name(), 150) + (dirty_since_ >= 0 ? " *" : ""), {0, 0}, ui::Tone::Quiet)) {
        rename_ = name();
        ImGui::OpenPopup((id_ + "rename").c_str());
    }
    if (ImGui::BeginPopup((id_ + "rename").c_str())) {
        ImGui::SetNextItemWidth(240);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ui::input(id_ + ":rename", rename_, "Name", ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ui::button(id_ + ":rename-ok", "Rename", {0, 0}, ui::Tone::Primary) || enter) {
            touch();
            const std::string ext = path_.empty() ? exts_[0] : std::filesystem::path(path_).extension().string();
            const std::string dir = path_.empty() ? folder_ : std::filesystem::path(path_).parent_path().string();
            const std::string to = path_join(dir, rename_ + ext);
            if (rename_.empty() || rename_[0] == '.' || rename_.find('/') != std::string::npos) svc_.notify("That name cannot be used");
            else if (flush() && to != path_) {
                if (docs.rename(path_, to)) path_ = to;
                else svc_.notify("A file with that name already exists");
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace brians::ipados
