#include "ui.hpp"
#include "roboto_medium.inc"
#include <algorithm>
#include <cmath>
#include <string>
#include <map>

namespace brians::ipados::ui {

namespace {
Palette g_pal{};
ImFont* g_mono = nullptr;
std::map<std::string, Rect> g_probes;

int grow(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = static_cast<std::string*>(d->UserData);
        s->resize(static_cast<size_t>(d->BufTextLen));
        d->Buf = s->data();
    }
    return 0;
}
ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
} // namespace

const Palette& pal() { return g_pal; }
ImFont* mono() { return g_mono; }

void load_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kRobotoMedium), static_cast<int>(sizeof(kRobotoMedium)), 16.0f, &cfg);
    g_mono = io.Fonts->AddFontDefaultVector();
    ImGui::GetStyle().FontSizeBase = 16.0f;
}

void apply_theme(bool dark) {
    if (dark) {
        ImGui::StyleColorsDark();
        g_pal = {IM_COL32(28, 30, 38, 255), IM_COL32(39, 42, 52, 255), IM_COL32(50, 54, 66, 255), IM_COL32(238, 240, 246, 255),
                 IM_COL32(158, 164, 180, 255), IM_COL32(74, 144, 255, 255), IM_COL32_WHITE, IM_COL32(66, 70, 84, 255),
                 IM_COL32(236, 84, 84, 255), IM_COL32(20, 22, 30, 225)};
    } else {
        ImGui::StyleColorsLight();
        g_pal = {IM_COL32(248, 249, 252, 255), IM_COL32(236, 239, 245, 255), IM_COL32(224, 228, 237, 255), IM_COL32(24, 28, 38, 255),
                 IM_COL32(94, 101, 118, 255), IM_COL32(20, 104, 230, 255), IM_COL32_WHITE, IM_COL32(206, 211, 222, 255),
                 IM_COL32(200, 44, 44, 255), IM_COL32(244, 246, 250, 230)};
    }
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 14;
    s.ChildRounding = 10;
    s.FrameRounding = 8;
    s.PopupRounding = 12;
    s.GrabRounding = 8;
    s.ScrollbarRounding = 8;
    s.TabRounding = 8;
    s.WindowBorderSize = 1;
    s.FramePadding = {11, 8}; // big enough to tap
    s.ItemSpacing = {8, 8};
    s.WindowPadding = {12, 12};
    s.ScrollbarSize = 13;
    auto set = [&](ImGuiCol c, ImU32 v) { s.Colors[c] = v4(v); };
    set(ImGuiCol_WindowBg, g_pal.window);
    set(ImGuiCol_PopupBg, g_pal.panel);
    set(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    set(ImGuiCol_Text, g_pal.text);
    set(ImGuiCol_TextDisabled, g_pal.dim);
    set(ImGuiCol_Border, g_pal.line);
    set(ImGuiCol_FrameBg, g_pal.field);
    set(ImGuiCol_Button, g_pal.field);
    set(ImGuiCol_ButtonHovered, g_pal.line);
    set(ImGuiCol_ButtonActive, g_pal.accent);
    set(ImGuiCol_Separator, g_pal.line);
    set(ImGuiCol_CheckMark, g_pal.accent);
    set(ImGuiCol_SliderGrab, g_pal.accent);
    set(ImGuiCol_TableHeaderBg, g_pal.panel);
    set(ImGuiCol_TableBorderLight, g_pal.line);
    set(ImGuiCol_TableBorderStrong, g_pal.line);
}

void begin_probe_frame() { g_probes.clear(); }
void probe(const std::string& id) { g_probes[id] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()}; }
const std::map<std::string, Rect>& probes() { return g_probes; }

bool button(const std::string& id, const std::string& label, ImVec2 size, Tone tone) {
    ImU32 bg = g_pal.field, fg = g_pal.text;
    if (tone == Tone::Primary || tone == Tone::Selected) { bg = g_pal.accent; fg = g_pal.accent_text; }
    if (tone == Tone::Danger) { bg = g_pal.danger; fg = IM_COL32_WHITE; }
    if (tone == Tone::Quiet) bg = IM_COL32(0, 0, 0, 0);
    ImGui::PushStyleColor(ImGuiCol_Button, bg);
    if (tone != Tone::Normal && tone != Tone::Quiet) ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bg);
    ImGui::PushStyleColor(ImGuiCol_Text, fg);
    const bool hit = ImGui::Button((label + "###" + id).c_str(), size);
    ImGui::PopStyleColor(tone != Tone::Normal && tone != Tone::Quiet ? 3 : 2);
    probe(id);
    return hit;
}

bool toggle(const std::string& id, const std::string& label, bool* value) {
    const float h = 26, w = 46;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
    const bool hit = ImGui::InvisibleButton(id.c_str(), ImVec2(w + 12 + ts.x, std::max(h, ts.y) + 6));
    probe(id);
    if (hit) *value = !*value;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled({p.x, p.y + 3}, {p.x + w, p.y + 3 + h}, *value ? g_pal.accent : g_pal.line, h / 2);
    dl->AddCircleFilled({p.x + (*value ? w - h / 2 : h / 2), p.y + 3 + h / 2}, h / 2 - 3, IM_COL32_WHITE);
    dl->AddText({p.x + w + 12, p.y + 3 + (h - ts.y) / 2}, g_pal.text, label.c_str());
    return hit;
}

bool input(const std::string& id, std::string& text, const char* hint, ImGuiInputTextFlags flags) {
    const bool r = ImGui::InputTextWithHint(("##" + id).c_str(), hint, text.data(), text.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, grow, &text);
    probe(id);
    return r;
}

bool input_area(const std::string& id, std::string& text, ImVec2 size, ImGuiInputTextFlags flags) {
    const bool r = ImGui::InputTextMultiline(("##" + id).c_str(), text.data(), text.capacity() + 1, size, flags | ImGuiInputTextFlags_CallbackResize, grow, &text);
    probe(id);
    return r;
}

void text_dim(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, g_pal.dim);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}

void heading(const std::string& text, float size) {
    ImGui::PushFont(nullptr, size);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopFont();
}

std::string elide(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    std::string s = text;
    while (!s.empty() && ImGui::CalcTextSize((s + "...").c_str()).x > width) {
        do s.pop_back(); while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80);
        if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xC0) s.pop_back(); // never leave half a character
    }
    return s + "...";
}

void text_at(ImDrawList* dl, ImVec2 c, float size, ImU32 color, const std::string& text) {
    const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, 1e6f, 0, text.c_str());
    dl->AddText(ImGui::GetFont(), size, {c.x - ts.x / 2, c.y - ts.y / 2}, color, text.c_str());
}

ImU32 rgba(uint32_t c) { return IM_COL32(c >> 24, c >> 16 & 255, c >> 8 & 255, c & 255); }

void app_icon(ImDrawList* dl, ImVec2 p, float s, const std::string& bundle, const std::string& name) {
    const std::string key = bundle.substr(bundle.rfind('.') + 1);
    const float u = s / 48.0f;
    auto P = [&](float x, float y) { return ImVec2(p.x + x * u, p.y + y * u); };
    const ImU32 w = IM_COL32_WHITE;
    auto base = [&](ImU32 c) { dl->AddRectFilled(p, {p.x + s, p.y + s}, c, s * 0.24f); };
    if (key == "files") {
        base(IM_COL32(40, 128, 240, 255));
        dl->AddRectFilled(P(9, 13), P(24, 24), w, 3 * u);
        dl->AddRectFilled(P(9, 17), P(39, 36), w, 3 * u);
    } else if (key == "officesuite") {
        base(IM_COL32(222, 96, 44, 255));
        dl->AddRectFilled(P(12, 9), P(36, 39), w, 3 * u);
        for (int i = 0; i < 4; ++i) dl->AddLine(P(17, 16 + 5.5f * i), P(i == 3 ? 26 : 31, 16 + 5.5f * i), IM_COL32(222, 96, 44, 255), 2 * u);
    } else if (key == "bdecad") {
        base(IM_COL32(32, 60, 104, 255));
        dl->AddTriangle(P(10, 37), P(38, 37), P(10, 11), w, 2.5f * u);
        dl->AddCircle(P(30, 18), 7 * u, IM_COL32(110, 200, 255, 255), 0, 2.5f * u);
    } else if (key == "notes") {
        base(IM_COL32(250, 196, 40, 255));
        dl->AddRectFilled(P(10, 10), P(38, 38), w, 4 * u);
        dl->AddBezierCubic(P(14, 32), P(20, 12), P(26, 40), P(34, 18), IM_COL32(40, 48, 72, 255), 3 * u);
    } else if (key == "terminal") {
        base(IM_COL32(22, 26, 32, 255));
        dl->AddLine(P(12, 16), P(20, 23), IM_COL32(90, 230, 130, 255), 3 * u);
        dl->AddLine(P(20, 23), P(12, 30), IM_COL32(90, 230, 130, 255), 3 * u);
        dl->AddLine(P(23, 32), P(35, 32), w, 3 * u);
    } else if (key == "web") {
        base(IM_COL32(20, 156, 168, 255));
        dl->AddCircle(P(24, 24), 14 * u, w, 0, 2.2f * u);
        dl->AddEllipse(P(24, 24), {6 * u, 14 * u}, w, 0, 0, 2.2f * u);
        dl->AddLine(P(10, 24), P(38, 24), w, 2.2f * u);
    } else if (key == "briansdb") {
        base(IM_COL32(112, 78, 190, 255));
        for (int i = 2; i >= 0; --i) {
            const float y = 14 + 9.0f * i;
            dl->AddRectFilled(P(11, y), P(37, y + 7), w, 3.5f * u);
            dl->AddCircleFilled(P(16, y + 3.5f), 1.6f * u, IM_COL32(112, 78, 190, 255));
        }
    } else if (key == "gameengine") {
        base(IM_COL32(214, 48, 96, 255));
        dl->AddRectFilled(P(8, 16), P(40, 34), w, 9 * u);
        dl->AddLine(P(13, 25), P(21, 25), IM_COL32(214, 48, 96, 255), 3 * u);
        dl->AddLine(P(17, 21), P(17, 29), IM_COL32(214, 48, 96, 255), 3 * u);
        dl->AddCircleFilled(P(30, 27), 2.4f * u, IM_COL32(214, 48, 96, 255));
        dl->AddCircleFilled(P(35, 22), 2.4f * u, IM_COL32(214, 48, 96, 255));
    } else if (key == "settings") {
        base(IM_COL32(110, 118, 134, 255));
        for (int i = 0; i < 8; ++i) {
            const float a = 0.7854f * static_cast<float>(i);
            dl->AddLine(P(24 + 9 * std::cos(a), 24 + 9 * std::sin(a)), P(24 + 15 * std::cos(a), 24 + 15 * std::sin(a)), w, 5 * u);
        }
        dl->AddCircle(P(24, 24), 9 * u, w, 0, 4.5f * u);
    } else {
        unsigned h = 5381;
        for (char c : bundle) h = h * 33 + static_cast<unsigned char>(c);
        float r, g, b;
        ImGui::ColorConvertHSVtoRGB(static_cast<float>(h % 360) / 360.0f, 0.62f, 0.72f, r, g, b);
        base(ImGui::ColorConvertFloat4ToU32({r, g, b, 1}));
        text_at(dl, P(24, 24), 26 * u, w, name.substr(0, 1));
    }
}

} // namespace brians::ipados::ui
