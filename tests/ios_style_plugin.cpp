// Follows the BriansSoftwareiOS plugin contract without that repository.
#include "imgui.h"
#include <cstdint>

struct Host { const char* bundle_id; const char* container_path; float viewport_width, viewport_height; void* imgui_context; };
struct Descriptor {
    uint32_t abi_version; const char* bundle_id; const char* display_name; uint32_t accent_rgba; bool in_dock;
    void (*on_launch)(const Host*); void (*on_render)(const Host*); void (*on_terminate)(const Host*);
};

static int g_launched = 0, g_rendered = 0;
extern "C" int ios_style_launched() { return g_launched; }
extern "C" int ios_style_rendered() { return g_rendered; }

static void launch(const Host*) { ++g_launched; }
static void render(const Host* h) {
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(h->imgui_context));
    ImGui::Text("Hello from %s", h->bundle_id);
    ++g_rendered;
}
static void terminate(const Host*) { --g_launched; }
static const Descriptor kDesc = {1, "com.example.iosstyle", "iOS Style", 0xFF32ADE6, false, launch, render, terminate};
extern "C" const Descriptor* bsios_plugin_entry() { return &kDesc; }
