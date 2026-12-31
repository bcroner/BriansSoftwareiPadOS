#include "shell.hpp"
#include "stage_manager.hpp"
#include "ui.hpp"

#include <SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <unistd.h>

using namespace brians::ipados;
namespace fs = std::filesystem;

namespace {

struct Options {
    bool headless = false, demo = false, fullscreen = false, portrait = false;
    int frames = 0;
    std::string data, screenshot, open;
};

void usage() {
    std::cout << "BriansiPadOS " << Shell::kVersion << "\n"
                 "  --data DIR         keep documents and settings in DIR\n"
                 "  --demo             open sample documents side by side\n"
                 "  --open APP         open an app, for example --open notes\n"
                 "  --fullscreen       fill the display\n"
                 "  --portrait         start upright\n"
                 "  --headless         draw without a window, then exit (uses a temporary data folder)\n"
                 "  --frames N         exit after N frames\n"
                 "  --screenshot FILE  save the last frame as a BMP picture\n";
}

bool parse(int argc, char** argv, Options& o, int& exit_code) {
    exit_code = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--headless") o.headless = true;
        else if (a == "--demo") o.demo = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--portrait") o.portrait = true;
        else if (a == "--data" && more) o.data = argv[++i];
        else if (a == "--open" && more) o.open = argv[++i];
        else if (a == "--screenshot" && more) o.screenshot = argv[++i];
        else if (a == "--frames" && more) o.frames = std::atoi(argv[++i]);
        else if (a == "--version") { std::cout << Shell::kVersion << "\n"; return false; }
        else if (a == "--help" || a == "-h") { usage(); return false; }
        else {
            std::cerr << "Unknown or incomplete option: " << a << "\n";
            usage();
            exit_code = 2;
            return false;
        }
    }
    if ((o.headless || !o.screenshot.empty()) && o.frames <= 0) o.frames = 20;
    return true;
}

bool save_picture(SDL_Renderer* r, const std::string& file) {
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(r, &w, &h);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
    if (!s) return false;
    const bool ok = SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_BGR24, s->pixels, s->pitch) == 0 && SDL_SaveBMP(s, file.c_str()) == 0;
    SDL_FreeSurface(s);
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    Options opt;
    int code = 0;
    if (!parse(argc, argv, opt, code)) return code;

    if (opt.headless) SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
#ifdef SDL_HINT_IME_SHOW_UI
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    const int win_w = opt.portrait ? 1032 : 1376, win_h = opt.portrait ? 1376 : 1032;
    Uint32 flags = opt.headless ? static_cast<Uint32>(SDL_WINDOW_HIDDEN) : static_cast<Uint32>(SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (opt.fullscreen && !opt.headless) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    const std::string title = std::string("BriansiPadOS ") + Shell::kVersion;
    SDL_Window* window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, win_w, win_h, flags);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 700, 560);
    SDL_Renderer* renderer = nullptr;
    if (!opt.headless) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Where documents live. A headless run must not touch the person's own files.
    fs::path data = opt.data;
    fs::path temporary;
    if (data.empty() && opt.headless) {
        std::string t = (fs::temp_directory_path() / "bsipados-XXXXXX").string();
        if (!mkdtemp(t.data())) { std::cerr << "Could not make a temporary folder\n"; return 1; }
        data = temporary = t;
    }
    if (data.empty()) {
        if (char* p = SDL_GetPrefPath("BriansSoftware", "BriansiPadOS")) { data = p; SDL_free(p); }
        else data = "briansipados-data";
    }
    fs::path base = ".";
    if (char* p = SDL_GetBasePath()) { base = p; SDL_free(p); }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ui::load_fonts();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    bool saved = true;
    int frames = 0;
    {
        Shell shell(data, {base / "plugins"});
        if (opt.demo) shell.load_demo();
        if (!opt.open.empty() && !shell.open_app(opt.open) && !shell.open_app("org.brianssoftware." + opt.open)) {
            std::cerr << "No app is called " << opt.open << "\n";
        }
        const Uint64 freq = SDL_GetPerformanceFrequency(), start = SDL_GetPerformanceCounter();
        auto seconds = [&] { return static_cast<double>(SDL_GetPerformanceCounter() - start) / static_cast<double>(freq); };
        bool running = true;
        while (running) {
            // Event times are in SDL ticks; ink wants them on the same clock as the frame.
            const double now = seconds();
            const Uint32 tick = SDL_GetTicks();
            auto at_us = [&](Uint32 t) { return static_cast<uint64_t>(std::max(0.0, now - static_cast<double>(static_cast<Sint32>(tick - t)) / 1000.0) * 1e6); };
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                ImGui_ImplSDL2_ProcessEvent(&e);
                switch (e.type) {
                    case SDL_QUIT: running = false; break;
                    case SDL_MOUSEMOTION:
                        shell.pointer_sample(static_cast<float>(e.motion.x), static_cast<float>(e.motion.y), at_us(e.motion.timestamp));
                        break;
                    case SDL_FINGERDOWN:
                    case SDL_FINGERMOTION:
                    case SDL_FINGERUP:
                        // Laptop trackpads also send finger events; only a touch screen counts.
                        if (SDL_GetTouchDeviceType(e.tfinger.touchId) == SDL_TOUCH_DEVICE_DIRECT) {
                            const int phase = e.type == SDL_FINGERDOWN ? 0 : e.type == SDL_FINGERMOTION ? 1 : 2;
                            shell.touch(phase, e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, e.tfinger.pressure, at_us(e.tfinger.timestamp));
                        }
                        break;
                    default: break;
                }
            }
            if (!opt.headless && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
                SDL_Delay(50);
                continue;
            }
            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            PlatformStatus status;
            const SDL_PowerState power = SDL_GetPowerInfo(nullptr, &status.battery_percent);
            status.charging = power == SDL_POWERSTATE_CHARGING;
            shell.frame(io.DisplaySize.x, io.DisplaySize.y, now, status);
            ImGui::Render();
            SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
            SDL_SetRenderDrawColor(renderer, 14, 22, 38, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
            ++frames;
            if (opt.frames > 0 && frames >= opt.frames) {
                running = false;
                if (!opt.screenshot.empty()) saved = save_picture(renderer, opt.screenshot);
            }
            SDL_RenderPresent(renderer);
            if (shell.take_rotate_request()) {
                int w = 0, h = 0;
                SDL_GetWindowSize(window, &w, &h);
                SDL_SetWindowSize(window, h, w);
                SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            }
        }
    }

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (!temporary.empty()) {
        std::error_code ec;
        fs::remove_all(temporary, ec);
    }
    if (!saved) {
        std::cerr << "Could not write " << opt.screenshot << "\n";
        return 1;
    }
    if (opt.headless) std::cout << "BriansiPadOS " << Shell::kVersion << " headless smoke test passed (" << frames << " frames rendered).\n";
    return 0;
}
