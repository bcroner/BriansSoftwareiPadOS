#include "apps.hpp"
#include <utility>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
class DbApp final : public App {
public:
    explicit DbApp(AppServices& s) : App(s), db_(s.storage.documents(), "BriansDB/studio.sql") {
        if (db_.replay_errors() > 0) last_.message = std::to_string(db_.replay_errors()) + " saved statements could not be replayed; see BriansDB/studio.sql.";
    }

    void draw(ImVec2 size, bool) override {
        ui::text_dim("Runs the BriansDB SQL engine: CREATE TABLE, INSERT INTO and SELECT with WHERE, WITHIN_BBOX and LIMIT.");
        const auto tables = db_.tables();
        for (const auto& t : tables) {
            if (ui::button("db:table:" + t, t)) run("SELECT * FROM " + t + " LIMIT 200");
            ImGui::SameLine();
            if (ImGui::GetCursorPosX() > size.x - 90) ImGui::NewLine();
        }
        if (tables.empty() && ui::button("db:sample", "Make a sample table")) {
            run("CREATE TABLE parts (id INT, name TEXT, mass_g DOUBLE, bounds BBOX3D)");
            run("INSERT INTO parts VALUES (1, 'bracket', 42.5, BBOX(0, 0, 0, 40, 20, 5))");
            run("INSERT INTO parts VALUES (2, 'shaft', 118, BBOX(-5, -5, 0, 5, 5, 120))");
            run("INSERT INTO parts VALUES (3, 'cover', 27.25, BBOX(100, 0, 0, 160, 40, 2))");
            run("SELECT * FROM parts");
        } else {
            ImGui::NewLine();
        }
        ui::input_area("db:sql", sql_, {-1, 92}, ImGuiInputTextFlags_WordWrap);
        const bool key = ImGui::IsItemFocused() && (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper) && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        if (ui::button("db:run", "Run", {90, 0}, ui::Tone::Primary) || key) run(sql_);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, last_.ok || last_.message.empty() ? ui::pal().dim : ui::pal().danger);
        ImGui::TextWrapped("%s", last_.message.c_str());
        ImGui::PopStyleColor();

        const int cols = static_cast<int>(last_.headers.size());
        if (cols == 0 || cols > 64) return;
        const ImGuiTableFlags f = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit;
        if (ImGui::BeginTable("rows", cols, f, ImGui::GetContentRegionAvail())) {
            ImGui::TableSetupScrollFreeze(0, 1);
            for (const auto& h : last_.headers) ImGui::TableSetupColumn(h.c_str());
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(last_.rows.size()));
            while (clip.Step()) {
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    ImGui::TableNextRow();
                    for (const auto& c : last_.rows[static_cast<std::size_t>(r)]) {
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(c.c_str());
                    }
                }
            }
            ImGui::EndTable();
        }
    }

private:
    void run(const std::string& sql) {
        DbResult r = db_.execute(sql);
        // Keep the last rows on screen when a statement returns none.
        if (r.headers.empty()) { r.headers = std::move(last_.headers); r.rows = std::move(last_.rows); }
        last_ = std::move(r);
    }
    DbSession db_;
    DbResult last_;
    std::string sql_ = "SELECT * FROM parts";
};
} // namespace

std::unique_ptr<App> make_db(AppServices& s) { return std::make_unique<DbApp>(s); }

} // namespace brians::ipados
