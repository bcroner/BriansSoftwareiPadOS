#pragma once
#include "imgui.h"
#include <cstdint>
#include <map>
#include <string>

// Look and small widgets shared by the shell and the apps.
namespace brians::ipados::ui {

struct Palette {
    ImU32 window, panel, field, text, dim, accent, accent_text, line, danger, bar;
};
const Palette& pal();
void apply_theme(bool dark);
void load_fonts();
ImFont* mono();

// Every widget made here records where it was drawn, so tests can tap it by name.
void begin_probe_frame();
void probe(const std::string& id);
struct Rect { ImVec2 min, max; };
const std::map<std::string, Rect>& probes();

enum class Tone { Normal, Primary, Selected, Danger, Quiet };
bool button(const std::string& id, const std::string& label, ImVec2 size = {0, 0}, Tone tone = Tone::Normal);
bool toggle(const std::string& id, const std::string& label, bool* value);
bool input(const std::string& id, std::string& text, const char* hint = "", ImGuiInputTextFlags flags = 0);
bool input_area(const std::string& id, std::string& text, ImVec2 size, ImGuiInputTextFlags flags = 0);
void text_dim(const std::string& text);
void heading(const std::string& text, float size = 20.0f);
// Text that never spills out of the given width.
std::string elide(const std::string& text, float width);
void text_at(ImDrawList* dl, ImVec2 center, float size, ImU32 color, const std::string& text);

void app_icon(ImDrawList* dl, ImVec2 pos, float size, const std::string& bundle_id, const std::string& name);
ImU32 rgba(uint32_t rrggbbaa); // 0xRRGGBBAA to ImGui's order

} // namespace brians::ipados::ui
