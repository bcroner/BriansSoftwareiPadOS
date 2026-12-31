#include "apps.hpp"
#include <ctime>
#include <filesystem>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
class FilesApp final : public App {
public:
    using App::App;

    void draw(ImVec2 size, bool) override {
        if (ui::button("files:docs", "Documents", {0, 0}, trash_ ? ui::Tone::Normal : ui::Tone::Selected)) { trash_ = false; dir_.clear(); pick_.clear(); }
        ImGui::SameLine();
        if (ui::button("files:trash-view", "Trash", {0, 0}, trash_ ? ui::Tone::Selected : ui::Tone::Normal)) { trash_ = true; pick_.clear(); }
        ImGui::SameLine();
        if (trash_) trash_bar();
        else docs_bar();
        ImGui::Separator();
        const auto& box = trash_ ? svc.storage.trash() : svc.storage.documents();
        const std::string at = trash_ ? "" : dir_;
        const auto list = box.list(at);
        if (!trash_) breadcrumbs();
        const float foot = 34;
        ImGui::BeginChild("list", {0, ImGui::GetContentRegionAvail().y - foot});
        if (list.empty()) ui::text_dim(trash_ ? "Trash is empty." : "This folder is empty.");
        std::string enter, open;
        for (const auto& f : list) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            ImGui::PushID(f.name.c_str());
            const bool tapped = ImGui::InvisibleButton("row", {w, 40});
            const bool twice = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0);
            const bool hot = ImGui::IsItemHovered();
            ImGui::PopID();
            ui::probe("files:row:" + f.name);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const bool sel = pick_ == f.name;
            if (sel || hot) dl->AddRectFilled(p, {p.x + w, p.y + 40}, sel ? ui::pal().accent : ui::pal().panel, 8);
            const ImU32 ink = sel ? ui::pal().accent_text : (f.is_dir ? ui::pal().accent : ui::pal().dim);
            if (f.is_dir) {
                dl->AddRectFilled({p.x + 10, p.y + 11}, {p.x + 21, p.y + 18}, ink, 2);
                dl->AddRectFilled({p.x + 10, p.y + 14}, {p.x + 32, p.y + 29}, ink, 3);
            } else {
                dl->AddRect({p.x + 13, p.y + 9}, {p.x + 29, p.y + 31}, ink, 3, 2);
            }
            const ImU32 fg = sel ? ui::pal().accent_text : ui::pal().text;
            dl->AddText({p.x + 44, p.y + 11}, fg, ui::elide(f.name, w - 44 - (size.x > 460 ? 260.0f : 90.0f)).c_str());
            const std::string sz = f.is_dir ? "" : format_size(f.size);
            dl->AddText({p.x + w - 12 - ImGui::CalcTextSize(sz.c_str()).x, p.y + 11}, sel ? fg : ui::pal().dim, sz.c_str());
            if (size.x > 460) {
                char when[32];
                const std::time_t t = static_cast<std::time_t>(f.modified_unix);
                std::tm tm{};
                localtime_r(&t, &tm);
                std::strftime(when, sizeof(when), "%b %e, %H:%M", &tm);
                dl->AddText({p.x + w - 215, p.y + 11}, sel ? fg : ui::pal().dim, when);
            }
            if (twice && !trash_) (f.is_dir ? enter : open) = f.name;
            else if (tapped) pick_ = f.name;
        }
        ImGui::EndChild();
        std::size_t files = 0;
        uint64_t bytes = 0;
        for (const auto& f : list) if (!f.is_dir) { ++files; bytes += f.size; }
        ui::text_dim(std::to_string(list.size() - files) + " folders, " + std::to_string(files) + " files, " + format_size(bytes));
        if (!enter.empty()) { dir_ = path_join(dir_, enter); pick_.clear(); }
        if (!open.empty()) open_file(open);
    }

private:
    [[nodiscard]] std::string picked() const { return path_join(dir_, pick_); }

    void open_file(const std::string& name) {
        if (!svc.open_document(path_join(dir_, name))) svc.notify("No app opens " + name);
    }

    void breadcrumbs() {
        if (dir_.empty()) return;
        if (ui::button("files:up", "< Back")) { dir_ = std::filesystem::path(dir_).parent_path().string(); pick_.clear(); }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(("Documents / " + dir_).c_str());
    }

    void ask(const char* what, const std::string& start) {
        prompt_ = what;
        text_ = start;
        ImGui::OpenPopup("ask");
    }

    void docs_bar() {
        const auto& docs = svc.storage.documents();
        if (ui::button("files:new-folder", "New folder")) ask("New folder", "New folder");
        ImGui::SameLine();
        const bool any = !pick_.empty() && docs.exists(picked());
        ImGui::BeginDisabled(!any);
        if (ui::button("files:open", "Open")) {
            if (docs.is_dir(picked())) { dir_ = picked(); pick_.clear(); }
            else open_file(pick_);
        }
        ImGui::SameLine();
        if (ui::button("files:rename", "Rename")) ask("Rename", pick_);
        ImGui::SameLine();
        if (ui::button("files:copy", "Duplicate") && !docs.is_dir(picked())) {
            const std::filesystem::path p(pick_);
            const std::string to = docs.unique_name(dir_, p.stem().string() + " copy", p.extension().string());
            if (!docs.copy(picked(), path_join(dir_, to))) svc.notify("Could not duplicate " + pick_);
        }
        ImGui::SameLine();
        if (ui::button("files:trash", "Move to Trash")) {
            const std::string p = picked();
            svc.document_moved(p, "");
            if (svc.storage.move_to_trash(p)) svc.notify("Moved " + pick_ + " to Trash");
            else svc.notify("Could not move " + pick_);
            pick_.clear();
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("ask")) {
            ImGui::TextUnformatted(prompt_.c_str());
            ImGui::SetNextItemWidth(260);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool enter = ui::input("files:name", text_, "Name", ImGuiInputTextFlags_EnterReturnsTrue);
            if (ui::button("files:name-ok", prompt_ == "Rename" ? "Rename" : "Create", {-1, 0}, ui::Tone::Primary) || enter) {
                const std::string to = path_join(dir_, text_);
                if (text_.empty() || text_[0] == '.' || text_.find('/') != std::string::npos) svc.notify("That name cannot be used");
                else if (docs.exists(to)) svc.notify(text_ + " already exists");
                else if (prompt_ == "Rename") {
                    const std::string from = picked();
                    if (docs.rename(from, to)) { svc.document_moved(from, to); pick_ = text_; }
                    else svc.notify("Could not rename " + pick_);
                } else if (docs.make_dir(to)) pick_ = text_;
                else svc.notify("Could not create the folder");
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void trash_bar() {
        ImGui::BeginDisabled(pick_.empty());
        if (ui::button("files:restore", "Put back in Documents")) {
            svc.notify(svc.storage.restore_from_trash(pick_) ? "Restored " + pick_ : "Could not restore " + pick_);
            pick_.clear();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ui::button("files:empty", "Empty Trash")) ImGui::OpenPopup("empty");
        if (ImGui::BeginPopup("empty")) {
            ImGui::TextUnformatted("Delete everything in Trash for good?");
            if (ui::button("files:empty-ok", "Delete", {-1, 0}, ui::Tone::Danger)) {
                if (!svc.storage.empty_trash()) svc.notify("Some files could not be deleted");
                pick_.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    std::string dir_, pick_, prompt_, text_;
    bool trash_ = false;
};
} // namespace

std::unique_ptr<App> make_files(AppServices& s) { return std::make_unique<FilesApp>(s); }

} // namespace brians::ipados
