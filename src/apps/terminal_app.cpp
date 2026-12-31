#include "apps.hpp"
#include "html_text.hpp"
#include "terminal_session.hpp"
#include <chrono>
#include <algorithm>
#include <string>
#include <memory>
#include <future>

namespace brians::ipados {

namespace {
template <class T>
bool done(const std::future<T>& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

class TerminalApp final : public App {
public:
    explicit TerminalApp(AppServices& s) : App(s), term_(s.storage.documents(), host()) {}

    void draw(ImVec2, bool focused) override {
        if (done(lookup_)) {
            const std::string ip = lookup_.get();
            term_.print(ip.empty() ? asked_ + ": not found" : asked_ + "  " + ip);
            follow_ = true;
        }
        if (done(page_)) {
            const WebPage p = page_.get();
            if (!p.ok) term_.print(p.error);
            else {
                term_.print("HTTP " + std::to_string(p.status) + "  " + p.url + "  " + format_size(p.body.size()));
                if (p.content_type.find("html") == std::string::npos) term_.print(p.body);
                else {
                    std::string text;
                    for (const auto& r : read_html(p.body).runs) text += (r.new_block && !text.empty() ? "\n" : "") + r.text;
                    term_.print(text);
                }
            }
            follow_ = true;
        }
        ImGui::PushFont(ui::mono(), 15);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(16, 18, 24, 255));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(214, 226, 216, 255));
        const float row = ImGui::GetFrameHeightWithSpacing();
        ImGui::BeginChild("out", {0, -row}, ImGuiChildFlags_AlwaysUseWindowPadding);
        for (const auto& l : term_.lines()) ImGui::TextWrapped("%s", l.c_str());
        if (lookup_.valid() || page_.valid()) ImGui::TextDisabled("waiting for the network...");
        if (follow_) { ImGui::SetScrollHereY(1); follow_ = false; }
        if (focused && ImGui::IsWindowHovered() && ImGui::IsMouseReleased(0) && ImGui::GetMouseDragDelta(0).y == 0) grab_ = true;
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(term_.prompt().c_str());
        ImGui::SameLine(0, 0);
        ImGui::SetNextItemWidth(-1);
        if (grab_) { ImGui::SetKeyboardFocusHere(); grab_ = false; }
        ImGui::InputText("##line", buf_, sizeof(buf_), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackCompletion, edit, this);
        ui::probe("term:input");
        if (ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
            const std::string line = buf_;
            buf_[0] = 0;
            back_ = 0;
            follow_ = grab_ = true;
            term_.run(line);
        }
        ImGui::PopFont();
    }

    const TerminalSession& session() const { return term_; }

private:
    TerminalSession::Host host() {
        TerminalSession::Host h;
        h.version = svc.version;
        h.list_windows = [this] {
            std::string s;
            for (const auto& w : svc.stage.windows()) s += std::to_string(w.window_id) + "  " + w.title + "  " + window_mode_name(w.mode) + (w.minimized_to_strip ? "  (strip)" : "") + "\n";
            return s;
        };
        h.open_app = [this](const std::string& q) {
            const auto m = svc.dock.search_spotlight(q);
            if (m.empty()) return "no app matches " + q;
            svc.open_app(m[0].bundle_id);
            return "opened " + m[0].display_name;
        };
        h.close_app = [this](const std::string& q) {
            for (const auto& m : svc.dock.search_spotlight(q)) {
                if (!svc.stage.find_app(m.bundle_id)) continue;
                svc.close_app(m.bundle_id);
                return "closed " + m.display_name;
            }
            return "no open app matches " + q;
        };
        h.lookup = [this](const std::string& host) { asked_ = host; lookup_ = svc.net.lookup(host); };
        h.fetch = [this](const std::string& url) { page_ = svc.net.fetch(url); };
        return h;
    }

    static int edit(ImGuiInputTextCallbackData* d) {
        auto* self = static_cast<TerminalApp*>(d->UserData);
        auto replace = [d](const std::string& s) { d->DeleteChars(0, d->BufTextLen); d->InsertChars(0, s.c_str()); };
        if (d->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
            const auto& h = self->term_.history();
            const int n = static_cast<int>(h.size());
            self->back_ = std::clamp(self->back_ + (d->EventKey == ImGuiKey_UpArrow ? 1 : -1), 0, n);
            replace(self->back_ == 0 ? "" : h[static_cast<std::size_t>(n - self->back_)]);
        } else if (d->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
            const std::string line(d->Buf, static_cast<std::size_t>(d->CursorPos));
            const auto sp = line.find_last_of(' ');
            const std::string stem = sp == std::string::npos ? line : line.substr(sp + 1);
            const auto m = self->term_.complete(stem);
            if (m.empty()) return 0;
            std::string common = m[0];
            for (const auto& x : m) while (!x.starts_with(common)) common.pop_back();
            if (common.size() > stem.size()) d->InsertChars(d->CursorPos, common.c_str() + stem.size());
            else if (m.size() > 1) {
                std::string all;
                for (const auto& x : m) all += x + "  ";
                self->term_.print(all);
                self->follow_ = true;
            }
        }
        return 0;
    }

    TerminalSession term_;
    std::future<std::string> lookup_;
    std::future<WebPage> page_;
    std::string asked_;
    char buf_[1024] = "";
    int back_ = 0;
    bool follow_ = true, grab_ = true;
};
} // namespace

std::unique_ptr<App> make_terminal(AppServices& s) { return std::make_unique<TerminalApp>(s); }

} // namespace brians::ipados
