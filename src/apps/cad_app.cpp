#include "apps.hpp"
#include "sketch.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
class CadApp final : public App {
public:
    explicit CadApp(AppServices& s)
        : App(s), doc_(s, "cad", "Sketches", "Sketch", {".bsketch"}, [this] { return sketch_.serialize(); },
                       [this](const std::string& t) { const bool ok = sketch_.deserialize(t); picked_ = -1; seen_ = sketch_.revision(); fit_ = ok; return ok; },
                       [this] { sketch_.deserialize("BSKETCH 1\n"); picked_ = -1; seen_ = sketch_.revision(); }) {
        const std::string last = svc.settings.get("cad.last", "");
        if (!last.empty() && svc.storage.documents().exists(last)) doc_.open(last);
    }

    void draw(ImVec2 size, bool focused) override {
        doc_.toolbar();
        ImGui::SameLine();
        if (ui::button("cad:dxf", "Export DXF")) {
            const auto& docs = svc.storage.documents();
            const std::string f = path_join("Sketches", docs.unique_name("Sketches", doc_.name(), ".dxf"));
            svc.notify(docs.write(f, sketch_.to_dxf()) ? "Exported " + f : "Could not export");
        }
        const std::pair<const char*, Tool> tools[] = {{"Select", Tool::Select}, {"Line", Tool::Line}, {"Rectangle", Tool::Rect}, {"Circle", Tool::Circle}, {"Pan", Tool::Pan}};
        for (const auto& [label, t] : tools) {
            if (ui::button(std::string("cad:") + label, label, {0, 0}, tool_ == t ? ui::Tone::Selected : ui::Tone::Normal)) { tool_ = t; dragging_ = false; }
            ImGui::SameLine();
            if (ImGui::GetCursorPosX() > size.x - 100) ImGui::NewLine();
        }
        if (ui::button("cad:undo", "Undo")) undo();
        ImGui::SameLine();
        if (ui::button("cad:redo", "Redo")) redo();
        ImGui::SameLine();
        if (ui::button("cad:fit", "Fit")) fit_ = true;
        ImGui::SameLine();
        ui::toggle("cad:snap", "Snap", &snap_);
        canvas(focused);
        if (sketch_.revision() != seen_) { seen_ = sketch_.revision(); doc_.touch(); }
        doc_.tick();
    }

    bool open_document(const std::string& p) override { return doc_.open(p); }
    void document_moved(const std::string& a, const std::string& b) override { doc_.moved(a, b); }
    void undo() override { sketch_.undo(); picked_ = -1; }
    void redo() override { sketch_.redo(); picked_ = -1; }
    void save() override {
        if (sketch_.revision() != seen_) { seen_ = sketch_.revision(); doc_.touch(); }
        doc_.flush();
        svc.settings.set("cad.last", doc_.path());
    }

private:
    enum class Tool { Select, Line, Rect, Circle, Pan };

    static double grid_for(double scale) { // a 1-2-5 step that stays at least 14 points apart
        double g = 0.001;
        for (int i = 0; g * scale < 14 && i < 60; ++i) g *= i % 3 == 1 ? 2.5 : 2;
        return g;
    }

    void canvas(bool focused) {
        const ImGuiIO& io = ImGui::GetIO();
        const float foot = 34;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImGui::GetContentRegionAvail();
        sz.x = std::max(sz.x, 60.0f);
        sz.y = std::max(sz.y - foot, 60.0f);
        const ImVec2 p1{p0.x + sz.x, p0.y + sz.y};
        if (fit_) fit(sz);
        auto to_screen = [&](SketchPoint p) {
            return ImVec2(p0.x + sz.x / 2 + static_cast<float>((p.x - cx_) * scale_), p0.y + sz.y / 2 - static_cast<float>((p.y - cy_) * scale_));
        };
        auto to_model = [&](ImVec2 p) {
            return SketchPoint{cx_ + static_cast<double>(p.x - p0.x - sz.x / 2) / scale_, cy_ - static_cast<double>(p.y - p0.y - sz.y / 2) / scale_};
        };
        ImGui::InvisibleButton("canvas", sz, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        ui::probe("cad:canvas");
        const bool hot = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
        if (hot && io.MouseWheel != 0) {
            const SketchPoint before = to_model(io.MousePos);
            scale_ = std::clamp(scale_ * std::pow(1.15, static_cast<double>(io.MouseWheel)), 0.01, 2000.0);
            const SketchPoint after = to_model(io.MousePos);
            cx_ += before.x - after.x;
            cy_ += before.y - after.y;
        }
        const bool pan = active && (tool_ == Tool::Pan ? ImGui::IsMouseDown(0) : ImGui::IsMouseDown(1) || ImGui::IsMouseDown(2));
        if (pan) {
            cx_ -= static_cast<double>(io.MouseDelta.x) / scale_;
            cy_ += static_cast<double>(io.MouseDelta.y) / scale_;
        }

        const double grid = grid_for(scale_);
        const SketchPoint raw = to_model(io.MousePos);
        const SketchPoint at = snap_ ? sketch_.snap(raw, 12 / scale_, grid) : raw;
        const bool draws = tool_ == Tool::Line || tool_ == Tool::Rect || tool_ == Tool::Circle;
        const SketchKind kind = tool_ == Tool::Rect ? SketchKind::Rect : tool_ == Tool::Circle ? SketchKind::Circle : SketchKind::Line;
        if (svc.multi_touch) dragging_ = false;
        else if (hot && ImGui::IsMouseClicked(0)) {
            if (draws) { start_ = at; dragging_ = true; }
            else if (tool_ == Tool::Select) {
                picked_ = sketch_.pick(raw, 10 / scale_);
                moving_ = false;
                start_ = at;
                dragging_ = picked_ >= 0;
            }
        } else if (dragging_ && tool_ == Tool::Select && ImGui::IsMouseDragging(0, 5) && picked_ >= 0) {
            const double dx = at.x - start_.x, dy = at.y - start_.y;
            // Snapping to its own points would stop the shape moving, so move on the grid only.
            const double mx = snap_ ? std::round((raw.x - start_.x) / grid) * grid : dx, my = snap_ ? std::round((raw.y - start_.y) / grid) * grid : dy;
            if (mx != 0 || my != 0) {
                sketch_.move(static_cast<std::size_t>(picked_), mx, my, !moving_);
                moving_ = true;
                start_ = {start_.x + mx, start_.y + my};
            }
        }
        if (dragging_ && ImGui::IsMouseReleased(0)) {
            if (draws) {
                if (sketch_.add(kind, start_, at)) picked_ = static_cast<int>(sketch_.entities().size()) - 1;
            }
            dragging_ = false;
        }
        if (focused && picked_ >= 0 && !io.WantTextInput && (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) erase();

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, p1, IM_COL32(16, 26, 46, 255), 8);
        dl->PushClipRect(p0, p1, true);
        const SketchPoint lo = to_model({p0.x, p1.y}), hi = to_model({p1.x, p0.y});
        for (double x = std::floor(lo.x / grid) * grid; x <= hi.x; x += grid) {
            const float sx = to_screen({x, 0}).x;
            const bool major = std::fabs(std::remainder(x, grid * 10)) < grid * 0.01;
            dl->AddLine({sx, p0.y}, {sx, p1.y}, IM_COL32(120, 160, 220, major ? 70 : 26));
        }
        for (double y = std::floor(lo.y / grid) * grid; y <= hi.y; y += grid) {
            const float sy = to_screen({0, y}).y;
            const bool major = std::fabs(std::remainder(y, grid * 10)) < grid * 0.01;
            dl->AddLine({p0.x, sy}, {p1.x, sy}, IM_COL32(120, 160, 220, major ? 70 : 26));
        }
        const ImVec2 origin = to_screen({0, 0});
        dl->AddLine({origin.x - 12, origin.y}, {origin.x + 12, origin.y}, IM_COL32(255, 120, 120, 255), 2);
        dl->AddLine({origin.x, origin.y - 12}, {origin.x, origin.y + 12}, IM_COL32(120, 255, 150, 255), 2);

        auto shape = [&](const SketchEntity& e, ImU32 col) {
            const ImVec2 a = to_screen(e.a), b = to_screen(e.b);
            if (e.kind == SketchKind::Line) dl->AddLine(a, b, col, 2.5f);
            else if (e.kind == SketchKind::Rect) dl->AddRect({std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}, col, 0, 2.5f);
            else dl->AddCircle(a, std::hypot(a.x - b.x, a.y - b.y), col, 0, 2.5f);
        };
        for (std::size_t i = 0; i < sketch_.entities().size(); ++i) {
            shape(sketch_.entities()[i], static_cast<int>(i) == picked_ ? IM_COL32(255, 196, 60, 255) : IM_COL32(214, 232, 255, 255));
        }
        if (dragging_ && draws) {
            const SketchEntity e{kind, start_, at};
            shape(e, IM_COL32(110, 200, 255, 255));
            const std::string t = describe(e);
            const ImVec2 m{io.MousePos.x + 18, io.MousePos.y - 30};
            const ImVec2 ts = ImGui::CalcTextSize(t.c_str());
            dl->AddRectFilled({m.x - 6, m.y - 4}, {m.x + ts.x + 6, m.y + ts.y + 4}, IM_COL32(0, 0, 0, 190), 6);
            dl->AddText(m, IM_COL32_WHITE, t.c_str());
        }
        if (hot && draws) dl->AddCircle(to_screen(at), 6, IM_COL32(110, 200, 255, 255), 0, 2);
        dl->PopClipRect();

        if (picked_ >= 0 && picked_ < static_cast<int>(sketch_.entities().size())) {
            const auto& e = sketch_.entities()[static_cast<std::size_t>(picked_)];
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(describe(e).c_str());
            ImGui::SameLine();
            if (ui::button("cad:delete", "Delete", {0, 28}, ui::Tone::Danger)) erase();
        } else {
            char buf[96];
            if (!hot) std::snprintf(buf, sizeof(buf), "grid %g mm   %zu shapes", grid, sketch_.entities().size());
            else std::snprintf(buf, sizeof(buf), "x %.6g  y %.6g mm   grid %g mm   %zu shapes", at.x, at.y, grid, sketch_.entities().size());
            ui::text_dim(buf);
        }
    }

    void erase() {
        sketch_.remove(static_cast<std::size_t>(picked_));
        picked_ = -1;
        dragging_ = false;
    }

    static std::string describe(const SketchEntity& e) {
        char b[120];
        if (e.kind == SketchKind::Line) std::snprintf(b, sizeof(b), "Line %.6g mm", e.length());
        else if (e.kind == SketchKind::Rect) std::snprintf(b, sizeof(b), "%.6g x %.6g mm, area %.6g", std::fabs(e.b.x - e.a.x), std::fabs(e.b.y - e.a.y), e.area());
        else std::snprintf(b, sizeof(b), "Radius %.6g mm, area %.6g", std::hypot(e.b.x - e.a.x, e.b.y - e.a.y), e.area());
        return b;
    }

    void fit(ImVec2 sz) {
        fit_ = false;
        if (sketch_.entities().empty()) { cx_ = cy_ = 0; scale_ = 4; return; }
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (const auto& e : sketch_.entities()) {
            for (const auto& p : e.snap_points()) {
                x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
                y0 = std::min(y0, p.y); y1 = std::max(y1, p.y);
            }
        }
        cx_ = (x0 + x1) / 2;
        cy_ = (y0 + y1) / 2;
        scale_ = std::clamp(0.85 * std::min(static_cast<double>(sz.x) / std::max(x1 - x0, 1e-6), static_cast<double>(sz.y) / std::max(y1 - y0, 1e-6)), 0.01, 2000.0);
    }

    Sketch sketch_;
    unsigned long seen_ = 0;
    DocSlot doc_;
    Tool tool_ = Tool::Line;
    double cx_ = 0, cy_ = 0, scale_ = 4;
    SketchPoint start_{};
    int picked_ = -1;
    bool snap_ = true, dragging_ = false, moving_ = false, fit_ = false;
};
} // namespace

std::unique_ptr<App> make_cad(AppServices& s) { return std::make_unique<CadApp>(s); }

} // namespace brians::ipados
