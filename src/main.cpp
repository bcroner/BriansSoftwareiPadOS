#include "ipados_core.hpp"
#include "stage_manager.hpp"
#include "stylus_engine.hpp"
#include "dock_launcher.hpp"
#include "plugin_loader.hpp"

#include <SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>

using namespace brians::ipados;

int main(int argc, char** argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) {
            headless = true;
        }
    }

    if (headless) {
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    const int win_w = 1376;
    const int win_h = 1032;
    Uint32 window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (headless) {
        window_flags = SDL_WINDOW_HIDDEN;
    }

    SDL_Window* window = SDL_CreateWindow(
        "BriansiPadOS v0.2.0 - Tablet Compositor & Stage Manager (GNU AGPL-3.0)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        win_w, win_h, window_flags);

    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    Uint32 renderer_flags = headless ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, renderer_flags);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();

    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    StageManager stage(static_cast<float>(win_w), static_cast<float>(win_h));
    StylusEngine stylus;
    DockLauncher dock;
    PluginLoader plugins;
    plugins.scan_directory("./plugins");

    stage.open_window("org.brianssoftware.officesuite", "BriansOfficeSuite", WindowMode::SplitViewLeft);
    stage.open_window("org.brianssoftware.notes", "BriansNotes (Apple Pencil Canvas)", WindowMode::SplitViewRight);
    stage.open_window("org.brianssoftware.bdecad", "BDECAD Quick Inspector", WindowMode::SlideOver);

    bool show_slide_over = true;
    float simulated_pressure = 0.75f;
    float simulated_tilt = 1.25f;
    bool simulate_finger_mode = false;
    char spotlight_buf[128] = "";

    bool running = true;
    int frame_counter = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            }
        }

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        int cur_w = win_w;
        int cur_h = win_h;
        SDL_GetWindowSize(window, &cur_w, &cur_h);

        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->AddRectFilledMultiColor(
            ImVec2(0, 0), ImVec2(static_cast<float>(cur_w), static_cast<float>(cur_h)),
            IM_COL32(18, 28, 48, 255), IM_COL32(34, 52, 86, 255),
            IM_COL32(22, 36, 62, 255), IM_COL32(12, 20, 38, 255));

        bg->AddRectFilled(ImVec2(0, 0), ImVec2(static_cast<float>(cur_w), 34.0f), IM_COL32(10, 14, 24, 220));
        bg->AddText(ImVec2(16, 9), IM_COL32(240, 244, 255, 255), "BriansiPadOS v0.2.0  |  120Hz ProMotion");
        bg->AddText(ImVec2(static_cast<float>(cur_w) - 290.0f, 9), IM_COL32(180, 220, 255, 255),
                    "Stage Manager: ON   Pencil: 100%   Wi-Fi");

        if (stage.stage_strip_visible()) {
            bg->AddRectFilled(ImVec2(8, 44), ImVec2(142, static_cast<float>(cur_h) - 104.0f),
                              IM_COL32(15, 22, 36, 170), 14.0f);
            ImGui::SetNextWindowPos(ImVec2(12, 48), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(126, static_cast<float>(cur_h) - 112.0f), ImGuiCond_Always);
            ImGui::Begin("##StageStrip", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);
            ImGui::TextDisabled("STAGE STRIP");
            ImGui::Separator();
            for (auto& w : stage.windows_mut()) {
                ImGui::PushID(static_cast<int>(w.window_id));
                if (ImGui::Button(w.title.c_str(), ImVec2(110, 54))) {
                    stage.focus_window(w.window_id);
                }
                ImGui::PopID();
            }
            ImGui::End();
        }

        float split_x = static_cast<float>(cur_w) * stage.split_ratio();
        ImGui::SetNextWindowPos(ImVec2(split_x - 8.0f, 34.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(16.0f, static_cast<float>(cur_h) - 130.0f), ImGuiCond_Always);
        ImGui::Begin("##SplitDivider", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);
        ImGui::Button("||", ImVec2(12.0f, static_cast<float>(cur_h) - 144.0f));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            float new_ratio = io.MousePos.x / static_cast<float>(cur_w);
            stage.set_split_ratio(new_ratio);
        }
        ImGui::End();
        for (auto& w : stage.windows_mut()) {
            if (w.mode == WindowMode::SlideOver && !show_slide_over) {
                continue;
            }
            ImGui::SetNextWindowPos(ImVec2(w.x, w.y), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(w.width, w.height), ImGuiCond_Always);
            ImGuiWindowFlags wflags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;

            if (ImGui::Begin(w.title.c_str(), nullptr, wflags)) {
                if (ImGui::Button("Full")) stage.set_window_mode(w.window_id, WindowMode::FullScreen);
                ImGui::SameLine();
                if (ImGui::Button("Split L")) stage.set_window_mode(w.window_id, WindowMode::SplitViewLeft);
                ImGui::SameLine();
                if (ImGui::Button("Split R")) stage.set_window_mode(w.window_id, WindowMode::SplitViewRight);
                ImGui::SameLine();
                if (ImGui::Button("SlideOver")) stage.set_window_mode(w.window_id, WindowMode::SlideOver);
                ImGui::SameLine();
                if (ImGui::Button("Stage")) stage.set_window_mode(w.window_id, WindowMode::StageFloating);
                ImGui::Separator();

                if (w.app_bundle_id == "org.brianssoftware.notes") {
                    ImGui::SliderFloat("Pencil Pressure", &simulated_pressure, 0.1f, 1.0f);
                    ImGui::SameLine();
                    ImGui::SliderFloat("Tilt", &simulated_tilt, 0.3f, 1.57f);
                    ImGui::Checkbox("Simulate Finger Touch (Test Palm Rejection)", &simulate_finger_mode);
                    ImGui::SameLine();
                    if (ImGui::Button("Clear Ink")) {
                        stylus.clear_strokes();
                    }

                    ImVec2 canvas_p0 = ImGui::GetCursorScreenPos();
                    ImVec2 canvas_sz = ImGui::GetContentRegionAvail();
                    if (canvas_sz.x < 50.0f) canvas_sz.x = 50.0f;
                    if (canvas_sz.y < 50.0f) canvas_sz.y = 50.0f;
                    ImVec2 canvas_p1(canvas_p0.x + canvas_sz.x, canvas_p0.y + canvas_sz.y);

                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(canvas_p0, canvas_p1, IM_COL32(250, 248, 242, 255), 8.0f);
                    dl->AddRect(canvas_p0, canvas_p1, IM_COL32(180, 185, 195, 255), 8.0f);

                    ImGui::InvisibleButton("stylus_canvas", canvas_sz);
                    bool hovered = ImGui::IsItemHovered();
                    GestureEvent ev{
                        .source = simulate_finger_mode ? InputSource::TouchFinger : InputSource::ActiveStylus,
                        .x = io.MousePos.x,
                        .y = io.MousePos.y,
                        .pressure = simulated_pressure,
                        .tilt_altitude = simulated_tilt
                    };

                    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && stylus.should_accept_input(ev)) {
                        stylus.begin_stroke(io.MousePos.x - canvas_p0.x, io.MousePos.y - canvas_p0.y,
                                            simulated_pressure, simulated_tilt, SDL_GetTicks64() * 1000);
                    } else if (stylus.is_drawing() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && stylus.should_accept_input(ev)) {
                        stylus.append_sample(io.MousePos.x - canvas_p0.x, io.MousePos.y - canvas_p0.y,
                                             simulated_pressure, simulated_tilt, SDL_GetTicks64() * 1000);
                    } else if (stylus.is_drawing() && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                        stylus.end_stroke();
                    }

                    auto draw_stroke = [&](const InkStroke& s) {
                        for (size_t i = 1; i < s.points.size(); ++i) {
                            const auto& a = s.points[i - 1];
                            const auto& b = s.points[i];
                            float thickness = s.base_width * (0.4f + b.pressure * 2.2f);
                            dl->AddLine(ImVec2(canvas_p0.x + a.x, canvas_p0.y + a.y),
                                        ImVec2(canvas_p0.x + b.x, canvas_p0.y + b.y),
                                        IM_COL32(20, 32, 68, 255), thickness);
                        }
                    };
                    for (const auto& s : stylus.strokes()) draw_stroke(s);
                    if (stylus.is_drawing()) draw_stroke(stylus.current_stroke());
                } else {
                    ImGui::Text("Bundle ID: %s", w.app_bundle_id.c_str());
                    ImGui::Text("Split Ratio: %.0f%% / %.0f%%", stage.split_ratio() * 100.0f, (1.0f - stage.split_ratio()) * 100.0f);
                    ImGui::Spacing();
                    ImGui::Text("Loaded .bsapp Plugins (%zu):", plugins.plugins().size());
                    for (const auto& p : plugins.plugins()) {
                        ImGui::BulletText("%s v%s (%s)", p.display_name.c_str(), p.version.c_str(), p.bundle_id.c_str());
                    }
                    ImGui::Spacing();
                    ImGui::InputTextWithHint("##Spotlight", "Spotlight App Search...", spotlight_buf, sizeof(spotlight_buf));
                    if (std::strlen(spotlight_buf) > 0) {
                        for (const auto& match : dock.search_spotlight(spotlight_buf)) {
                            if (ImGui::Button(("Launch " + match.display_name).c_str())) {
                                stage.open_window(match.bundle_id, match.display_name, WindowMode::StageFloating);
                            }
                        }
                    }
                }
            }
            ImGui::End();
        }
        float dock_w = 760.0f;
        float dock_h = 68.0f;
        float dock_x = (static_cast<float>(cur_w) - dock_w) * 0.5f;
        float dock_y = static_cast<float>(cur_h) - dock_h - 14.0f;
        bg->AddRectFilled(ImVec2(dock_x, dock_y), ImVec2(dock_x + dock_w, dock_y + dock_h),
                          IM_COL32(28, 38, 60, 225), 22.0f);

        ImGui::SetNextWindowPos(ImVec2(dock_x + 12.0f, dock_y + 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(dock_w - 24.0f, dock_h - 16.0f), ImGuiCond_Always);
        ImGui::Begin("##TabletDock", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
        for (const auto& app : dock.dock_apps()) {
            if (ImGui::Button(app.display_name.c_str(), ImVec2(0, 38))) {
                stage.open_window(app.bundle_id, app.display_name, WindowMode::StageFloating);
            }
            ImGui::SameLine();
        }
        if (ImGui::Button(show_slide_over ? "Hide SlideOver" : "Show SlideOver", ImVec2(0, 38))) {
            show_slide_over = !show_slide_over;
        }
        ImGui::End();

        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 14, 22, 38, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        if (headless && ++frame_counter >= 3) {
            running = false;
        }
    }

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    if (headless) {
        std::cout << "BriansiPadOS v0.2.0 headless smoke test passed (" << frame_counter << " frames rendered).\n";
    }
    return 0;
}
