#include "apps.hpp"
#include "games.hpp"
#include <algorithm>
#include <cmath>
#include <memory>

namespace brians::ipados {

namespace {
class GamesApp final : public App {
public:
    using App::App;

    void draw(ImVec2, bool focused) override {
        if (ui::button("games:bricks", "Bricks", {0, 0}, tiles_on_ ? ui::Tone::Normal : ui::Tone::Selected)) tiles_on_ = false;
        ImGui::SameLine();
        if (ui::button("games:tiles", "Tiles", {0, 0}, tiles_on_ ? ui::Tone::Selected : ui::Tone::Normal)) tiles_on_ = true;
        ImGui::SameLine();
        if (ui::button("games:new", "New game")) { if (tiles_on_) tiles_.reset(); else bricks_.reset(); }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        const char* key = tiles_on_ ? "best.tiles" : "best.bricks";
        const int score = tiles_on_ ? tiles_.score() : bricks_.score();
        const int best = std::max(score, static_cast<int>(svc.settings.get_float(key, 0)));
        svc.settings.set_float(key, static_cast<float>(best));
        if (tiles_on_) ImGui::Text("Score %d   Best %d", score, best);
        else ImGui::Text("Score %d   Best %d   Lives %d   Level %d", score, best, bricks_.lives(), bricks_.level());
        if (tiles_on_) draw_tiles(focused);
        else draw_bricks(focused);
    }

private:
    void draw_bricks(bool focused) {
        const ImVec2 av = ImGui::GetContentRegionAvail();
        const float k = std::max(1.0f, std::min(av.x / BricksGame::kW, av.y / BricksGame::kH));
        const ImVec2 c = ImGui::GetCursorScreenPos();
        const ImVec2 o{c.x + (av.x - k * BricksGame::kW) / 2, c.y};
        ImGui::InvisibleButton("field", {std::max(av.x, 10.0f), k * BricksGame::kH});
        ui::probe("games:field");
        if (focused) {
            if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
                const ImVec2 d = ImGui::GetIO().MouseDelta;
                if (d.x != 0 || d.y != 0 || ImGui::IsItemActivated()) bricks_.set_paddle((ImGui::GetIO().MousePos.x - o.x) / k);
            }
            if (ImGui::IsKeyDown(ImGuiKey_LeftArrow)) bricks_.set_paddle(bricks_.paddle() - 80 * svc.dt);
            if (ImGui::IsKeyDown(ImGuiKey_RightArrow)) bricks_.set_paddle(bricks_.paddle() + 80 * svc.dt);
            if (ImGui::IsItemDeactivated() || ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
                if (bricks_.over()) bricks_.reset();
                else bricks_.launch();
            }
            bricks_.step(svc.dt); // pauses when another app has focus
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        auto P = [&](float x, float y) { return ImVec2(o.x + x * k, o.y + y * k); };
        dl->AddRectFilled(P(0, 0), P(BricksGame::kW, BricksGame::kH), IM_COL32(18, 20, 36, 255), 10);
        const ImU32 row[] = {IM_COL32(240, 90, 90, 255), IM_COL32(245, 150, 70, 255), IM_COL32(245, 205, 75, 255), IM_COL32(95, 205, 120, 255), IM_COL32(80, 170, 245, 255), IM_COL32(170, 120, 240, 255)};
        for (int r = 0; r < BricksGame::kRowsMax; ++r) {
            for (int q = 0; q < BricksGame::kCols; ++q) {
                if (!bricks_.brick(q, r)) continue;
                const float x = static_cast<float>(q) * BricksGame::brick_w(), y = BricksGame::brick_top() + static_cast<float>(r) * BricksGame::brick_h();
                dl->AddRectFilled(P(x + 0.3f, y + 0.3f), P(x + BricksGame::brick_w() - 0.3f, y + BricksGame::brick_h() - 0.3f), row[r], 0.7f * k);
            }
        }
        dl->AddRectFilled(P(bricks_.paddle() - BricksGame::kPaddleHalf, BricksGame::kPaddleY), P(bricks_.paddle() + BricksGame::kPaddleHalf, BricksGame::kPaddleY + 1.8f), IM_COL32(230, 236, 250, 255), 0.9f * k);
        dl->AddCircleFilled(P(bricks_.ball_x(), bricks_.ball_y()), BricksGame::kBall * k, IM_COL32_WHITE);
        if (bricks_.over()) ui::text_at(dl, P(50, 45), 5 * k, IM_COL32_WHITE, "Game over. Tap to play again.");
        else if (bricks_.waiting()) ui::text_at(dl, P(50, 45), 4 * k, IM_COL32(210, 218, 240, 255), "Tap to launch");
        else if (!focused) ui::text_at(dl, P(50, 45), 5 * k, IM_COL32_WHITE, "Paused");
    }

    void draw_tiles(bool focused) {
        const ImVec2 av = ImGui::GetContentRegionAvail();
        const float s = std::max(120.0f, std::min(av.x, av.y));
        const ImVec2 c = ImGui::GetCursorScreenPos();
        const ImVec2 o{c.x + (av.x - s) / 2, c.y};
        ImGui::InvisibleButton("board", {std::max(av.x, 10.0f), s});
        ui::probe("games:board");
        if (ImGui::IsItemDeactivated()) {
            const ImVec2 m{ImGui::GetIO().MousePos.x - ImGui::GetIO().MouseClickedPos[0].x, ImGui::GetIO().MousePos.y - ImGui::GetIO().MouseClickedPos[0].y};
            if (std::max(std::fabs(m.x), std::fabs(m.y)) > 24) {
                if (std::fabs(m.x) > std::fabs(m.y)) tiles_.slide(m.x > 0 ? 1 : -1, 0);
                else tiles_.slide(0, m.y > 0 ? 1 : -1);
            } else if (tiles_.stuck()) tiles_.reset();
        }
        const ImGuiIO& io = ImGui::GetIO();
        if (focused && !io.KeyCtrl && !io.KeySuper) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) tiles_.slide(-1, 0);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) tiles_.slide(1, 0);
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) tiles_.slide(0, -1);
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) tiles_.slide(0, 1);
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(o, {o.x + s, o.y + s}, ui::pal().panel, 14);
        const float g = s * 0.02f, q = (s - 5 * g) / 4;
        for (int r = 0; r < 4; ++r) {
            for (int k = 0; k < 4; ++k) {
                const ImVec2 p{o.x + g + static_cast<float>(k) * (q + g), o.y + g + static_cast<float>(r) * (q + g)};
                const int v = tiles_.at(k, r);
                ImU32 bg = ui::pal().field;
                if (v) {
                    const float step = std::log2(static_cast<float>(v));
                    float red, green, blue;
                    ImGui::ColorConvertHSVtoRGB(std::fmod(0.58f + step * 0.075f, 1.0f), 0.55f, 0.80f, red, green, blue);
                    bg = ImGui::ColorConvertFloat4ToU32({red, green, blue, 1});
                }
                dl->AddRectFilled(p, {p.x + q, p.y + q}, bg, 10);
                if (v) ui::text_at(dl, {p.x + q / 2, p.y + q / 2}, q * (v < 1000 ? 0.38f : 0.28f), IM_COL32(16, 20, 34, 255), std::to_string(v));
            }
        }
        if (tiles_.stuck()) {
            dl->AddRectFilled(o, {o.x + s, o.y + s}, IM_COL32(0, 0, 0, 150), 14);
            ui::text_at(dl, {o.x + s / 2, o.y + s / 2}, 26, IM_COL32_WHITE, "No moves left. Tap to play again.");
        }
    }

    BricksGame bricks_;
    TilesGame tiles_;
    bool tiles_on_ = false;
};
} // namespace

std::unique_ptr<App> make_games(AppServices& s) { return std::make_unique<GamesApp>(s); }

} // namespace brians::ipados
