#include "ipados_core.hpp"
#include "stage_manager.hpp"
#include "stylus_engine.hpp"
#include "dock_launcher.hpp"
#include <iostream>

int main() {
    using namespace brians::ipados;

    DisplayMetrics display{};
    StageManager stage(static_cast<float>(display.width_px) / display.scale_factor,
                       static_cast<float>(display.height_px) / display.scale_factor);
    StylusEngine stylus;
    DockLauncher dock;

    std::cout << "=== BriansiPadOS v0.1.0 (GNU AGPL-3.0-or-later) ===\n";
    std::cout << "Display: " << display.width_px << "x" << display.height_px
              << " @" << display.refresh_hz << "Hz ProMotion\n";

    stage.open_window("org.brianssoftware.officesuite", "BriansOfficeSuite", WindowMode::SplitViewLeft);
    stage.open_window("org.brianssoftware.bdecad", "BDECAD Tablet", WindowMode::SplitViewRight);
    stage.open_window("org.brianssoftware.notes", "BriansNotes Quick Note", WindowMode::SlideOver);

    std::cout << "\nActive Workspace Windows (" << stage.windows().size() << "):\n";
    for (const auto& win : stage.windows()) {
        std::cout << "  [" << win.window_id << "] " << win.title
                  << " -> (" << win.x << ", " << win.y << ") "
                  << win.width << "x" << win.height << "\n";
    }

    stylus.begin_stroke(420.0f, 310.0f, 0.78f, 1.15f, 1000);
    GestureEvent accidental_palm{.source = InputSource::TouchFinger, .x = 300.0f, .y = 500.0f};
    std::cout << "\nPalm Rejection Active: Finger touch accepted = "
              << (stylus.should_accept_input(accidental_palm) ? "YES" : "NO (Rejected)") << "\n";
    stylus.append_sample(435.5f, 318.2f, 0.85f, 1.12f, 5166);
    stylus.end_stroke();
    std::cout << "Recorded Stylus Strokes: " << stylus.stroke_count() << "\n";

    std::cout << "\nPinned Dock Apps:\n";
    for (const auto& app : dock.dock_apps()) {
        std::cout << "  - " << app.display_name << " (" << app.bundle_id << ")\n";
    }

    return 0;
}
