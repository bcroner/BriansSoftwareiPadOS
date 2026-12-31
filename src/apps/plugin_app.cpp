#include "app.hpp"
#include <algorithm>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
// The host functions take no context pointer, so the frame being drawn is kept here.
struct Frame {
    ImVec2 origin{}, size{};
    bool focused = false;
    std::string typed;
};
Frame* g_frame = nullptr;

ImDrawList* list() { return ImGui::GetWindowDrawList(); }
ImVec2 at(float x, float y) { return {g_frame->origin.x + x, g_frame->origin.y + y}; }

void h_rect(float x, float y, float w, float h, float r, uint32_t c) { if (g_frame) list()->AddRectFilled(at(x, y), at(x + w, y + h), ui::rgba(c), r); }
void h_line(float x0, float y0, float x1, float y1, float t, uint32_t c) { if (g_frame) list()->AddLine(at(x0, y0), at(x1, y1), ui::rgba(c), t); }
void h_circle(float x, float y, float r, uint32_t c) { if (g_frame) list()->AddCircleFilled(at(x, y), r, ui::rgba(c)); }
void h_text(float x, float y, float size, uint32_t c, const char* s) { if (g_frame && s) list()->AddText(ImGui::GetFont(), size, at(x, y), ui::rgba(c), s); }
float h_text_width(float size, const char* s) { return s ? ImGui::GetFont()->CalcTextSizeA(size, 1e6f, 0, s).x : 0; }
int h_button(const char* id, float x, float y, float w, float h, const char* label, uint32_t c) {
    if (!g_frame || !id || w < 1 || h < 1) return 0;
    ImGui::SetCursorScreenPos(at(x, y));
    const bool hit = ImGui::InvisibleButton(id, {w, h});
    ui::probe(std::string("plugin:") + id);
    list()->AddRectFilled(at(x, y), at(x + w, y + h), ui::rgba(c), 10);
    if (ImGui::IsItemHovered()) list()->AddRectFilled(at(x, y), at(x + w, y + h), ImGui::IsItemActive() ? IM_COL32(0, 0, 0, 60) : IM_COL32(255, 255, 255, 24), 10);
    if (label) {
        const int lum = static_cast<int>((c >> 24) * 3 + (c >> 16 & 255) * 6 + (c >> 8 & 255)) / 10;
        ui::text_at(list(), at(x + w / 2, y + h / 2), std::min(24.0f, h * 0.42f), lum > 150 ? IM_COL32(20, 24, 34, 255) : IM_COL32_WHITE, label);
    }
    return hit;
}
int h_pointer(float* x, float* y) {
    if (!g_frame) return 0;
    const ImVec2 m = ImGui::GetIO().MousePos;
    if (x) *x = m.x - g_frame->origin.x;
    if (y) *y = m.y - g_frame->origin.y;
    return ImGui::IsWindowHovered() && ImGui::IsMouseDown(0);
}
const char* h_typed() { return g_frame ? g_frame->typed.c_str() : ""; }

class PluginApp final : public App {
public:
    PluginApp(const LoadedPlugin& p, AppServices& s) : App(s), plugin_(p), container_(s.storage.container_for(p.bundle_id).string()) {
        host_ = {sizeof(BsAppHost), container_.c_str(), h_rect, h_line, h_circle, h_text, h_text_width, h_button, h_pointer, h_typed};
        if (p.attach_fn) p.attach_fn(&host_);
        if (p.ios && p.ios->on_launch) {
            const auto c = ios(390, 700);
            p.ios->on_launch(&c);
        }
    }
    ~PluginApp() override {
        if (plugin_.ios && plugin_.ios->on_terminate && ImGui::GetCurrentContext()) {
            const auto c = ios(390, 700);
            plugin_.ios->on_terminate(&c);
        }
    }

    void draw(ImVec2 size, bool focused) override {
        if (plugin_.ios) {
            // iOS apps lay out for a phone: a centered column of at most phone width.
            const float w = std::min(size.x, 430.0f);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (size.x - w) / 2);
            ImGui::BeginChild("ios", {w, size.y});
            const auto c = ios(w, size.y);
            if (plugin_.ios->on_render) plugin_.ios->on_render(&c);
            ImGui::EndChild();
            return;
        }
        if (!plugin_.render_fn || !plugin_.attach_fn) {
            ui::heading(plugin_.display_name);
            ui::text_dim("This plugin was made for version 1 of the plugin interface, which had no way to draw. Rebuild it for version 2 (include/bsapp_abi.h).");
            if (plugin_.render_fn) plugin_.render_fn(size.x, size.y, svc.dt);
            return;
        }
        Frame f{ImGui::GetCursorScreenPos(), size, focused, {}};
        const ImGuiIO& io = ImGui::GetIO();
        if (focused && !io.KeyCtrl && !io.KeySuper) {
            for (ImWchar c : io.InputQueueCharacters) if (c >= 32 && c < 127) f.typed += static_cast<char>(c);
            if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) f.typed += '\b';
            if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) f.typed += '\n';
        }
        g_frame = &f;
        plugin_.render_fn(size.x, size.y, svc.dt);
        g_frame = nullptr;
        ImGui::SetCursorScreenPos(f.origin);
        ImGui::Dummy({1, 1});
    }

private:
    [[nodiscard]] IosHostContext ios(float w, float h) const {
        return {plugin_.bundle_id.c_str(), container_.c_str(), w, h, ImGui::GetCurrentContext()};
    }
    const LoadedPlugin& plugin_;
    std::string container_;
    BsAppHost host_{};
};
} // namespace

std::unique_ptr<App> make_plugin_app(const LoadedPlugin& p, AppServices& s) { return std::make_unique<PluginApp>(p, s); }

} // namespace brians::ipados
