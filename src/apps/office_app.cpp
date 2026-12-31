#include "apps.hpp"
#include "spreadsheet.hpp"
#include <cctype>
#include <algorithm>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
class OfficeApp final : public App {
public:
    explicit OfficeApp(AppServices& s)
        : App(s),
          text_doc_(s, "write", "Office", "Document", {".txt", ".md", ".log", ".sql", ".dxf", ".svg"}, [this] { return text_; },
                    [this](const std::string& t) {
                        if (t.find('\0') != std::string::npos) return false; // not a text file
                        text_ = t;
                        reload_ = true;
                        return true;
                    },
                    [this] { text_.clear(); reload_ = true; }),
          sheet_doc_(s, "sheet", "Office", "Sheet", {".csv"}, [this] { return sheet_.to_csv(); },
                     [this](const std::string& t) { const bool ok = sheet_.from_csv(t); load_cell(); return ok; },
                     [this] { sheet_.clear(); load_cell(); }) {}

    void draw(ImVec2 size, bool) override {
        if (ui::button("office:write", "Document", {0, 0}, on_sheet_ ? ui::Tone::Normal : ui::Tone::Selected)) on_sheet_ = false;
        ImGui::SameLine();
        if (ui::button("office:sheet", "Sheet", {0, 0}, on_sheet_ ? ui::Tone::Selected : ui::Tone::Normal)) on_sheet_ = true;
        if (size.x > 480) ImGui::SameLine(0, 24);
        if (on_sheet_) draw_sheet();
        else draw_text();
        text_doc_.tick();
        sheet_doc_.tick();
    }

    bool open_document(const std::string& p) override {
        on_sheet_ = file_extension(p) == ".csv";
        return (on_sheet_ ? sheet_doc_ : text_doc_).open(p);
    }
    void document_moved(const std::string& a, const std::string& b) override {
        text_doc_.moved(a, b);
        sheet_doc_.moved(a, b);
    }
    void save() override {
        text_doc_.flush();
        sheet_doc_.flush();
    }

private:
    void draw_text() {
        text_doc_.toolbar();
        const float foot = 30;
        if (reload_) { // drop the text box's own copy, so it takes the new document
            ++generation_;
            reload_ = false;
        }
        ImGui::PushID(generation_);
        if (ui::input_area("office:text", text_, {-1, ImGui::GetContentRegionAvail().y - foot}, ImGuiInputTextFlags_WordWrap)) text_doc_.touch();
        ImGui::PopID();
        std::size_t words = 0, chars = 0;
        bool in = false;
        for (unsigned char c : text_) {
            if ((c & 0xC0) != 0x80) ++chars;
            const bool sp = std::isspace(c) != 0;
            if (!sp && !in) ++words;
            in = !sp;
        }
        ui::text_dim(std::to_string(words) + (words == 1 ? " word, " : " words, ") + std::to_string(chars) + " characters");
    }

    void load_cell() {
        edit_ = sheet_.raw(col_, row_);
        ++generation_;
    }
    void commit() {
        if (sheet_.raw(col_, row_) == edit_) return;
        sheet_.set(col_, row_, edit_);
        sheet_doc_.touch();
    }
    void select(int c, int r) {
        commit();
        col_ = std::clamp(c, 0, Spreadsheet::kCols - 1);
        row_ = std::clamp(r, 0, Spreadsheet::kRows - 1);
        load_cell();
        focus_ = true;
    }

    void draw_sheet() {
        sheet_doc_.toolbar();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", Spreadsheet::cell_name(col_, row_).c_str());
        ImGui::SameLine(56);
        ImGui::SetNextItemWidth(-1);
        if (focus_) { ImGui::SetKeyboardFocusHere(); focus_ = false; }
        ImGui::PushID(generation_);
        const bool enter = ui::input("office:cell", edit_, "Number, text, or a formula such as =SUM(A1:A5)", ImGuiInputTextFlags_EnterReturnsTrue);
        const bool left = ImGui::IsItemDeactivated();
        ImGui::PopID();
        if (enter) select(col_, row_ + 1);
        else if (left && ImGui::IsKeyPressed(ImGuiKey_Tab)) select(col_ + (ImGui::GetIO().KeyShift ? -1 : 1), row_);
        else if (left && ImGui::IsKeyPressed(ImGuiKey_Escape)) load_cell();
        else if (left) commit();

        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6, 5));
        if (ImGui::BeginTable("grid", Spreadsheet::kCols + 1, flags, ImGui::GetContentRegionAvail())) {
            ImGui::TableSetupScrollFreeze(1, 1);
            ImGui::TableSetupColumn("", 0, 32);
            for (int c = 0; c < Spreadsheet::kCols; ++c) ImGui::TableSetupColumn(std::string(1, static_cast<char>('A' + c)).c_str(), ImGuiTableColumnFlags_WidthFixed, 92);
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin(Spreadsheet::kRows);
            int pick_c = -1, pick_r = -1;
            while (clip.Step()) {
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, ui::pal().panel);
                    ImGui::TextDisabled("%d", r + 1);
                    for (int c = 0; c < Spreadsheet::kCols; ++c) {
                        if (!ImGui::TableSetColumnIndex(c + 1)) continue;
                        const bool sel = c == col_ && r == row_;
                        const std::string text = sheet_.display(c, r);
                        ImGui::PushID(r * 100 + c);
                        const ImVec2 at = ImGui::GetCursorScreenPos();
                        const float w = ImGui::GetContentRegionAvail().x;
                        if (ImGui::Selectable("##cell", sel)) { pick_c = c; pick_r = r; }
                        if (r < 12 && c < 8) ui::probe("cell:" + Spreadsheet::cell_name(c, r));
                        ImGui::PopID();
                        if (text.empty()) continue;
                        const std::string shown = ui::elide(text, w);
                        const float x = sheet_.is_number(c, r) ? at.x + w - ImGui::CalcTextSize(shown.c_str()).x : at.x;
                        const bool bad = text[0] == '#' && sheet_.raw(c, r).starts_with("=");
                        ImGui::GetWindowDrawList()->AddText({x, at.y}, bad ? ui::pal().danger : ui::pal().text, shown.c_str());
                    }
                }
            }
            ImGui::EndTable();
            if (pick_c >= 0) select(pick_c, pick_r);
        }
        ImGui::PopStyleVar();
    }

    std::string text_, edit_;
    Spreadsheet sheet_;
    int col_ = 0, row_ = 0, generation_ = 0;
    bool on_sheet_ = false, focus_ = false, reload_ = false;
    DocSlot text_doc_, sheet_doc_;
};
} // namespace

std::unique_ptr<App> make_office(AppServices& s) { return std::make_unique<OfficeApp>(s); }

} // namespace brians::ipados
