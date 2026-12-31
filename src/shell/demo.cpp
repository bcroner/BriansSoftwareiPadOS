#include "app.hpp"
#include "shell.hpp"
#include "sketch.hpp"
#include "stylus_engine.hpp"
#include <cmath>
#include <vector>

namespace brians::ipados {

// Sample documents and the three-app layout used for screenshots and first looks.
void Shell::load_demo() {
    const auto& docs = storage_->documents();
    docs.write("Office/Demo budget.csv", "Item,Qty,Price,Total\nPen tips,4,6.5,=B2*C2\nPaper,12,3.25,=B3*C3\nStand,1,49,=B4*C4\n,,Sum,=SUM(D2:D4)\n");
    docs.write("Office/Demo letter.md", "# Hello from BriansiPadOS\n\nThis is a document in Documents/Office. Edit it, and it saves itself.\n");
    StylusEngine ink;
    auto curve = [&](uint32_t color, InkTool tool, float y0, float amp) {
        ink.set_tool(tool, 3.0f);
        for (int i = 0; i <= 90; ++i) {
            const float t = static_cast<float>(i) / 90.0f;
            const float x = 40 + 430 * t, y = y0 + amp * std::sin(t * 12.0f) * (1 - t * 0.4f);
            const float pressure = 0.25f + 0.7f * std::fabs(std::sin(t * 6.0f));
            if (i == 0) ink.begin_stroke(x, y, pressure, 1.4f, 1, color);
            else ink.append_sample(x, y, pressure, 1.4f, static_cast<uint64_t>(i) * 4000);
        }
        ink.end_stroke();
    };
    curve(0xF5C518FF, InkTool::Highlighter, 120, 6);
    curve(0x1E293BFF, InkTool::Pen, 120, 46);
    curve(0x1D4ED8FF, InkTool::Pen, 260, 30);
    curve(0xDC2626FF, InkTool::Pen, 370, 18);
    docs.write("Notes/Demo ink.bsink", ink.serialize());
    Sketch s;
    s.add(SketchKind::Rect, {0, 0}, {80, 50});
    s.add(SketchKind::Circle, {20, 25}, {30, 25});
    s.add(SketchKind::Circle, {60, 25}, {66, 25});
    s.add(SketchKind::Line, {0, 50}, {40, 74});
    s.add(SketchKind::Line, {40, 74}, {80, 50});
    docs.write("Sketches/Demo bracket.bsketch", s.serialize());

    for (const auto& w : std::vector<TabletWindow>(stage_.windows())) close_window(w.window_id);
    open_app("org.brianssoftware.officesuite", WindowMode::FullScreen);
    open_document("Office/Demo budget.csv");
    open_app("org.brianssoftware.notes", WindowMode::SplitViewRight);
    open_document("Notes/Demo ink.bsink");
}

} // namespace brians::ipados
