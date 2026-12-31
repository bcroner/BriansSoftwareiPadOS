#include "apps.hpp"
#include "stylus_engine.hpp"
#include <cmath>
#include <filesystem>
#include <algorithm>
#include <vector>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
struct Ink { const char* id; uint32_t rgba; };
constexpr Ink kInks[] = {{"ink", 0x1E293BFF}, {"blue", 0x1D4ED8FF}, {"red", 0xDC2626FF}, {"green", 0x15803DFF}, {"yellow", 0xF5C518FF}};

class NotesApp final : public App {
public:
    explicit NotesApp(AppServices& s)
        : App(s), doc_(s, "notes", "Notes", "Note", {".bsink"}, [this] { return ink_.serialize(); },
                       [this](const std::string& t) { const bool ok = ink_.deserialize(t); seen_ = ink_.revision(); return ok; },
                       [this] { ink_.deserialize("BSINK 1\n"); seen_ = ink_.revision(); }) {
        const std::string last = svc.settings.get("notes.last", "");
        if (!last.empty() && svc.storage.documents().exists(last)) doc_.open(last);
    }

    void draw(ImVec2 size, bool focused) override {
        ink_.set_palm_rejection(svc.settings.get_bool("palm_rejection", true));
        ink_.set_stylus_only(svc.settings.get_bool("stylus_only", false));
        doc_.toolbar();
        ImGui::SameLine();
        if (ui::button("notes:export", "Export SVG")) export_svg();

        auto tool = [&](const char* id, const char* label, Tool t) {
            if (ui::button(std::string("notes:") + id, label, {0, 0}, tool_ == t ? ui::Tone::Selected : ui::Tone::Normal)) tool_ = t;
            ImGui::SameLine();
        };
        tool("pen", "Pen", Tool::Pen);
        tool("marker", "Marker", Tool::Marker);
        tool("eraser", "Eraser", Tool::Eraser);
        for (const auto& k : kInks) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton(k.id, {30, 34})) color_ = k.rgba;
            ui::probe(std::string("notes:") + k.id);
            ImGui::GetWindowDrawList()->AddCircleFilled({p.x + 15, p.y + 17}, 10, ui::rgba(k.rgba));
            if (color_ == k.rgba) ImGui::GetWindowDrawList()->AddCircle({p.x + 15, p.y + 17}, 14, ui::pal().accent, 0, 2.5f);
            ImGui::SameLine(0, 4);
        }
        if (size.x < 560) ImGui::NewLine();
        ImGui::BeginDisabled(!ink_.can_undo());
        if (ui::button("notes:undo", "Undo")) ink_.undo();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!ink_.can_redo());
        if (ui::button("notes:redo", "Redo")) ink_.redo();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ui::button("notes:clear", "Clear")) ink_.clear_strokes();
        if (ImGui::CollapsingHeader("Pen simulator")) {
            ui::text_dim("A mouse has no pressure or tilt, so set them here. A touch screen's own pressure is used when it reports one.");
            ImGui::SetNextItemWidth(160);
            ImGui::SliderFloat("Pressure", &pressure_, 0.05f, 1.0f, "%.2f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160);
            ImGui::SliderFloat("Tilt", &tilt_, 0.3f, 1.57f, "%.2f");
            bool finger = svc.settings.get_bool("simulate_finger", false);
            if (ui::toggle("notes:finger", "Treat the mouse as a finger", &finger)) svc.settings.set_bool("simulate_finger", finger);
        }
        canvas(focused);
        if (ink_.revision() != seen_) {
            seen_ = ink_.revision();
            doc_.touch();
        }
        doc_.tick();
    }

    bool open_document(const std::string& p) override { return doc_.open(p); }
    void document_moved(const std::string& a, const std::string& b) override { doc_.moved(a, b); seen_ = ink_.revision(); }
    void undo() override { ink_.undo(); }
    void redo() override { ink_.redo(); }
    void save() override {
        ink_.end_stroke();
        if (ink_.revision() != seen_) { seen_ = ink_.revision(); doc_.touch(); }
        doc_.flush();
        svc.settings.set("notes.last", doc_.path());
    }
    StylusEngine& ink() { return ink_; }

private:
    enum class Tool { Pen, Marker, Eraser };

    void export_svg() {
        const auto& docs = svc.storage.documents();
        const std::string file = path_join("Notes", docs.unique_name("Notes", doc_.name(), ".svg"));
        svc.notify(docs.write(file, ink_.to_svg()) ? "Exported " + file : "Could not export");
    }

    void canvas(bool focused) {
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImGui::GetContentRegionAvail();
        sz.x = std::max(sz.x, 50.0f);
        sz.y = std::max(sz.y, 50.0f);
        const ImVec2 p1{p0.x + sz.x, p0.y + sz.y};
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, p1, IM_COL32(251, 250, 245, 255), 8);
        dl->PushClipRect(p0, p1, true);
        for (float y = p0.y + 34; y < p1.y; y += 34) dl->AddLine({p0.x, y}, {p1.x, y}, IM_COL32(214, 222, 236, 255));

        ImGui::InvisibleButton("canvas", sz);
        ui::probe("notes:canvas");
        const bool hot = ImGui::IsItemHovered();
        const GestureEvent ev{.source = svc.finger ? InputSource::TouchFinger : InputSource::ActiveStylus,
                              .x = io.MousePos.x, .y = io.MousePos.y, .pressure = pressure_, .tilt_altitude = tilt_};
        const float force = svc.finger && svc.touch_pressure > 0 ? svc.touch_pressure : pressure_;
        const float x = io.MousePos.x - p0.x, y = io.MousePos.y - p0.y;
        const bool allowed = ink_.should_accept_input(ev, svc.now_us);

        if (svc.multi_touch) {
            ink_.cancel_stroke(); // a second finger means a gesture, not ink
        } else if (tool_ == Tool::Eraser) {
            if (ImGui::IsItemActive() && allowed) ink_.erase_at(x, y, 10);
            if (!ImGui::IsMouseDown(0)) ink_.end_erase();
            if (hot) dl->AddCircle(io.MousePos, 10, IM_COL32(90, 90, 100, 255), 0, 1.5f);
        } else if (hot && ImGui::IsMouseClicked(0) && allowed) {
            ink_.set_tool(tool_ == Tool::Marker ? InkTool::Highlighter : InkTool::Pen, 3.0f);
            ink_.begin_stroke(x, y, force, tilt_, svc.now_us, color_, ev.source);
        } else if (ink_.is_drawing() && allowed) {
            // Use every move the hardware reported, not only where the pointer is this frame.
            for (const auto& s : svc.samples) ink_.append_sample(s.x - p0.x, s.y - p0.y, force, tilt_, s.t_us);
            if (ImGui::IsMouseDown(0)) ink_.append_sample(x, y, force, tilt_, svc.now_us);
        }
        if (ink_.is_drawing() && !ImGui::IsMouseDown(0)) ink_.end_stroke();

        for (const auto& s : ink_.strokes()) stroke(dl, p0, s);
        if (ink_.is_drawing()) {
            InkStroke live = ink_.current_stroke();
            if (const auto next = ink_.predict(12'000)) live.points.push_back(*next);
            stroke(dl, p0, live);
        }
        if (ink_.stroke_count() == 0 && !ink_.is_drawing()) ui::text_at(dl, {(p0.x + p1.x) / 2, (p0.y + p1.y) / 2}, 18, IM_COL32(150, 156, 170, 255), "Draw here");
        dl->PopClipRect();
        (void)focused;
    }

    static void stroke(ImDrawList* dl, ImVec2 o, const InkStroke& s) {
        ImU32 col = ui::rgba(s.rgba_color);
        const auto& p = s.points;
        if (p.empty()) return;
        if (s.tool == InkTool::Highlighter) {
            col = (col & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 90);
            std::vector<ImVec2> line;
            for (const auto& q : p) line.push_back({o.x + q.x, o.y + q.y});
            if (line.size() == 1) dl->AddCircleFilled(line[0], s.base_width * 2.5f, col);
            else dl->AddPolyline(line.data(), static_cast<int>(line.size()), col, s.base_width * 5);
            return;
        }
        // A dot at each joint rounds the corners and hides the change in width.
        for (std::size_t i = 0; i < p.size(); ++i) {
            const float w = StylusEngine::width_at(s, p[i]);
            const ImVec2 b{o.x + p[i].x, o.y + p[i].y};
            if (i) dl->AddLine({o.x + p[i - 1].x, o.y + p[i - 1].y}, b, col, w);
            dl->AddCircleFilled(b, w / 2, col, w < 4 ? 8 : 0);
        }
    }

    StylusEngine ink_;
    uint64_t seen_ = 0;
    DocSlot doc_;
    Tool tool_ = Tool::Pen;
    uint32_t color_ = kInks[0].rgba;
    float pressure_ = 0.6f, tilt_ = 1.4f;
};
} // namespace

std::unique_ptr<App> make_notes(AppServices& s) { return std::make_unique<NotesApp>(s); }

} // namespace brians::ipados
