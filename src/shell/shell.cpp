#include "shell.hpp"
#include "app.hpp"
#include "imgui_internal.h"
#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <locale>
#include <sstream>
#include <utility>
#include <cctype>
#include <vector>
#include <string>
#include <memory>
#include <filesystem>

namespace brians::ipados {

#ifndef BSIPADOS_VERSION
#define BSIPADOS_VERSION "dev"
#endif
const char* const Shell::kVersion = BSIPADOS_VERSION;

namespace {
constexpr ImGuiWindowFlags kLayer = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;
constexpr double kToastSeconds = 4.0;

std::string clock_text(const char* format) {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[64];
    std::strftime(buf, sizeof(buf), format, &tm);
    return buf;
}

std::string window_name(uint64_t id) { return "###window" + std::to_string(id); }

bool begin_layer(const char* name, ImVec2 pos, ImVec2 size, ImGuiWindowFlags extra = 0) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    return ImGui::Begin(name, nullptr, kLayer | extra);
}

std::string app_for_file(const std::string& path) {
    const std::string e = file_extension(path);
    if (e == ".txt" || e == ".md" || e == ".csv" || e == ".log" || e == ".sql" || e == ".dxf" || e == ".svg") return "org.brianssoftware.officesuite";
    if (e == ".bsink") return "org.brianssoftware.notes";
    if (e == ".bsketch") return "org.brianssoftware.bdecad";
    if (e == ".html" || e == ".htm") return "org.brianssoftware.web";
    return {};
}
} // namespace

Shell::Shell(const std::filesystem::path& data_dir, std::vector<std::filesystem::path> plugin_dirs)
    : storage_(std::make_unique<DeviceStorage>(data_dir)),
      settings_(std::make_unique<Settings>(storage_->library(), "settings.conf")),
      net_(std::make_unique<NetService>()),
      dock_(std::make_unique<DockLauncher>()),
      plugins_(std::make_unique<PluginLoader>()),
      plugin_dirs_(std::move(plugin_dirs)) {
    plugin_dirs_.push_back(storage_->applications_dir());
    build_services();
    scan_plugins();
    for (const auto& a : std::vector<AppEntry>(dock_->apps())) {
        dock_->pin_app(a.bundle_id, settings_->get_bool("dock." + a.bundle_id, a.pinned_to_dock));
    }
    stage_.toggle_stage_strip(settings_->get_bool("stage_strip", true));
    stage_.set_split_ratio(settings_->get_float("split_ratio", 0.5f));
    dark_ = settings_->get_bool("dark", true);
    ui::apply_theme(dark_);
    if (settings_->get_bool("restore_session", true)) restore_session();
}

Shell::~Shell() {
    save_all();
    apps_.clear();
}

void Shell::build_services() {
    svc_.reset(new AppServices{*storage_, *settings_, *net_, *dock_, stage_, *plugins_, {}, {}, {}, {}, {}, {}, {}});
    svc_->version = kVersion;
    svc_->open_app = [this](const std::string& id) { return open_app(id); };
    svc_->close_app = [this](const std::string& id) {
        if (const auto* w = stage_.find_app(id)) to_close_.push_back(w->window_id);
    };
    svc_->open_document = [this](const std::string& p) { return open_document(p); };
    svc_->document_moved = [this](const std::string& from, const std::string& to) {
        for (auto& [id, a] : apps_) a->document_moved(from, to);
    };
    svc_->notify = [this](const std::string& text) {
        notices_.push_back({text, svc_->now});
        if (notices_.size() > 50) notices_.erase(notices_.begin());
    };
    svc_->scan_plugins = [this] { return scan_plugins(); };
    svc_->request_rotate = [this] { rotate_ = true; };
}

int Shell::scan_plugins() {
    int n = 0;
    for (const auto& dir : plugin_dirs_) n += plugins_->scan_directory(dir.string());
    for (const auto& p : plugins_->plugins()) dock_->register_app({p->bundle_id, p->display_name, "Plugin", false});
    return n;
}

App* Shell::app(const std::string& bundle_id) const {
    const auto it = apps_.find(bundle_id);
    return it == apps_.end() ? nullptr : it->second.get();
}

void Shell::ensure_app(const std::string& bundle_id) {
    if (app(bundle_id)) return;
    auto a = make_app(bundle_id, *svc_);
    if (!a) {
        if (const auto* p = plugins_->find(bundle_id)) a = make_plugin_app(*p, *svc_);
    }
    if (a) apps_[bundle_id] = std::move(a);
}

bool Shell::open_app(const std::string& bundle_id, WindowMode mode) {
    const AppEntry* entry = dock_->find(bundle_id);
    if (!entry) return false;
    ensure_app(bundle_id);
    if (!app(bundle_id)) return false;
    if (const auto* w = stage_.find_app(bundle_id)) stage_.focus_window(w->window_id);
    else stage_.open_window(bundle_id, entry->display_name, mode);
    return true;
}

bool Shell::open_document(const std::string& path) {
    const std::string id = app_for_file(path);
    if (id.empty() || !open_app(id)) return false;
    return app(id)->open_document(path);
}

void Shell::close_window(uint64_t id) {
    const auto* w = stage_.find(id);
    if (!w) return;
    const std::string bundle = w->app_bundle_id;
    if (App* a = app(bundle)) a->save();
    stage_.close_window(id);
    apps_.erase(bundle);
}

bool Shell::take_rotate_request() {
    const bool r = rotate_;
    rotate_ = false;
    return r;
}

// ---- session ----

void Shell::save_session() {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    for (const auto& w : stage_.windows()) {
        os << w.app_bundle_id << ' ' << window_mode_name(w.mode) << ' ' << w.x << ' ' << w.y << ' ' << w.width << ' ' << w.height << ' '
           << w.minimized_to_strip << ' ' << w.z_index << '\n';
    }
    if (os.str() == session_seen_) return;
    if (storage_->library().write("session.conf", os.str())) session_seen_ = os.str();
}

void Shell::restore_session() {
    const auto text = storage_->library().read("session.conf");
    if (!text) return;
    struct Saved { std::string id; WindowMode mode; float x, y, w, h; bool min; int z; };
    std::vector<Saved> all;
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream is(line);
        is.imbue(std::locale::classic());
        Saved s{};
        std::string mode;
        if (is >> s.id >> mode >> s.x >> s.y >> s.w >> s.h >> s.min >> s.z && window_mode_from_name(mode, s.mode)) all.push_back(s);
    }
    std::sort(all.begin(), all.end(), [](const Saved& a, const Saved& b) { return a.z < b.z; });
    // Strip windows go in first so they cannot push visible ones out.
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& s : all) {
            if (s.min != (pass == 0) || stage_.find_app(s.id) || !open_app(s.id, s.mode)) continue;
            const uint64_t id = stage_.find_app(s.id)->window_id;
            if (s.mode == WindowMode::StageFloating) {
                stage_.resize_floating(id, s.w, s.h);
                const auto* w = stage_.find(id);
                stage_.move_floating(id, s.x - w->x, s.y - w->y);
            }
            if (s.min) stage_.minimize_window(id);
        }
    }
}

void Shell::save_all() {
    for (auto& [id, a] : apps_) a->save();
    settings_->set_float("split_ratio", stage_.split_ratio());
    settings_->save_if_changed();
    save_session();
}

// ---- input ----

void Shell::pointer_sample(float x, float y, uint64_t t_us) {
    if (svc_->samples.size() < 4096) svc_->samples.push_back({x, y, t_us});
}

void Shell::touch(int phase, int64_t finger, float nx, float ny, float pressure, uint64_t t_us) {
    svc_->touch_pressure = phase == 2 ? 0 : pressure;
    if (phase == 0) gestures_.finger_down(finger, nx, ny, t_us);
    else if (phase == 1) gestures_.finger_move(finger, nx, ny);
    else if (auto g = gestures_.finger_up(finger, nx, ny, t_us)) pending_gestures_.push_back(*g);
}

void Shell::show(Overlay o) {
    overlay_ = overlay_ == o ? Overlay::None : o;
    overlay_opened_ = true;
    spotlight_.clear();
    spotlight_index_ = 0;
}

void Shell::perform(ShellGesture g) {
    const auto* w = stage_.focused_window();
    App* front = w ? app(w->app_bundle_id) : nullptr;
    switch (g) {
        case ShellGesture::Home:
            if (overlay_ != Overlay::None) overlay_ = Overlay::None;
            else stage_.minimize_all();
            break;
        case ShellGesture::AppSwitcher: show(Overlay::Switcher); break;
        case ShellGesture::NextApp: stage_.cycle_focus(1); break;
        case ShellGesture::PreviousApp: stage_.cycle_focus(-1); break;
        case ShellGesture::ControlCenter: show(Overlay::ControlCenter); break;
        case ShellGesture::Spotlight: show(Overlay::Spotlight); break;
        case ShellGesture::Undo: if (front) front->undo(); break;
        case ShellGesture::Redo: if (front) front->redo(); break;
    }
}

void Shell::handle_keys() {
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && overlay_ != Overlay::None) { overlay_ = Overlay::None; return; }
    // Either Ctrl or Cmd: ImGui swaps them on macOS.
    if (!(io.KeyCtrl || io.KeySuper)) return;
    auto hit = [](ImGuiKey k, bool repeat = false) { return ImGui::IsKeyPressed(k, repeat); };
    if (hit(ImGuiKey_K) || hit(ImGuiKey_Space)) show(Overlay::Spotlight);
    if (hit(ImGuiKey_E)) show(Overlay::Switcher);
    if (io.KeyShift && hit(ImGuiKey_H)) perform(ShellGesture::Home);
    if (hit(ImGuiKey_Tab)) stage_.cycle_focus(io.KeyShift ? -1 : 1);
    if (hit(ImGuiKey_R)) rotate_ = true;
    if (hit(ImGuiKey_S)) { save_all(); svc_->notify("Saved"); }
    const auto* w = stage_.focused_window();
    if (!w || overlay_ != Overlay::None) return;
    if (hit(ImGuiKey_W)) to_close_.push_back(w->window_id);
    if (hit(ImGuiKey_LeftArrow)) stage_.set_window_mode(w->window_id, WindowMode::SplitViewLeft);
    else if (hit(ImGuiKey_RightArrow)) stage_.set_window_mode(w->window_id, WindowMode::SplitViewRight);
    else if (hit(ImGuiKey_UpArrow)) stage_.set_window_mode(w->window_id, WindowMode::FullScreen);
    else if (hit(ImGuiKey_DownArrow)) stage_.set_window_mode(w->window_id, WindowMode::StageFloating);
    else if (hit(ImGuiKey_Z, true) && !io.WantTextInput) perform(io.KeyShift ? ShellGesture::Redo : ShellGesture::Undo);
}

// ---- drawing ----

void Shell::frame(float width, float height, double now, const PlatformStatus& status) {
    if (first_frame_) {
        // The shell has its own switcher; turn off ImGui's window list on Ctrl+Tab.
        ImGui::GetCurrentContext()->ConfigNavWindowingKeyNext = 0;
        ImGui::GetCurrentContext()->ConfigNavWindowingKeyPrev = 0;
        first_frame_ = false;
    }
    ui::begin_probe_frame();
    const ImGuiIO& io = ImGui::GetIO();
    svc_->dt = io.DeltaTime;
    svc_->now = now;
    svc_->now_us = static_cast<uint64_t>(now * 1e6);
    svc_->finger = io.MouseSource == ImGuiMouseSource_TouchScreen || settings_->get_bool("simulate_finger", false);
    svc_->multi_touch = gestures_.multi_touch();

    const bool dark = settings_->get_bool("dark", true);
    if (dark != dark_) {
        dark_ = dark;
        ui::apply_theme(dark);
    }
    stage_.resize_screen(width, height);
    handle_keys();
    for (auto g : std::exchange(pending_gestures_, {})) perform(g);

    std::vector<std::string> order{"##Home"};
    for (uint64_t id : stage_.draw_order()) order.push_back(window_name(id));
    for (const char* n : {"##Divider", "##Strip", "##Dock", "##Status"}) order.emplace_back(n);
    if (overlay_ == Overlay::Spotlight) order.emplace_back("##Spotlight");
    if (overlay_ == Overlay::Switcher) order.emplace_back("##Switcher");
    if (overlay_ == Overlay::ControlCenter) order.emplace_back("##Control");
    order.emplace_back("##Toasts");

    draw_home(width, height);
    draw_windows();
    if (stage_.split_active()) draw_divider(height);
    if (stage_.stage_strip_visible()) draw_strip(height);
    draw_dock(width, height);
    draw_status_bar(width, status);
    const bool opened = overlay_opened_;
    if (overlay_ == Overlay::Spotlight) draw_spotlight(width, height);
    else if (overlay_ == Overlay::Switcher) draw_switcher(width, height);
    else if (overlay_ == Overlay::ControlCenter) draw_control_center(width, height);
    if (opened) overlay_opened_ = false;
    draw_toasts(width);
    stack(order);

    for (uint64_t id : std::exchange(to_close_, {})) close_window(id);
    svc_->samples.clear();
    if (now - session_saved_at_ > 5.0) {
        session_saved_at_ = now;
        settings_->set_float("split_ratio", stage_.split_ratio());
        settings_->save_if_changed();
        save_session();
    }
}

// Keeps ImGui's window order equal to the shell's. Runs only when the order
// changes, so open menus and tooltips stay on top. ImGui puts a layer behind all
// others when it first appears, so a new layer counts as a change.
void Shell::stack(const std::vector<std::string>& order) {
    std::vector<ImGuiWindow*> windows;
    std::vector<std::string> present;
    for (const auto& n : order) {
        if (ImGuiWindow* w = ImGui::FindWindowByName(n.c_str())) {
            windows.push_back(w);
            present.push_back(n);
        }
    }
    if (present == stack_seen_) return;
    for (ImGuiWindow* w : windows) ImGui::BringWindowToDisplayFront(w);
    stack_seen_ = std::move(present);
}

void Shell::draw_home(float w, float h) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    begin_layer("##Home", {0, 0}, {w, h}, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (dark_) dl->AddRectFilledMultiColor({0, 0}, {w, h}, IM_COL32(18, 28, 48, 255), IM_COL32(52, 58, 112, 255), IM_COL32(30, 74, 104, 255), IM_COL32(12, 20, 38, 255));
    else dl->AddRectFilledMultiColor({0, 0}, {w, h}, IM_COL32(150, 190, 235, 255), IM_COL32(190, 180, 236, 255), IM_COL32(160, 216, 226, 255), IM_COL32(120, 160, 220, 255));

    if (stage_.draw_order().empty()) {
        const ImU32 fg = IM_COL32_WHITE;
        const float left = stage_.content_left();
        const float cx = left + (w - left) / 2;
        ui::text_at(dl, {cx, h * 0.15f}, 76, fg, clock_text("%H:%M"));
        ui::text_at(dl, {cx, h * 0.15f + 56}, 22, fg, clock_text("%A, %B %e"));
        const float cell_w = 132, cell_h = 124, icon = 68;
        const int cols = std::max(1, std::min(6, static_cast<int>((w - left - 40) / cell_w)));
        const float x0 = cx - cell_w * static_cast<float>(cols) / 2;
        const float y0 = h * 0.32f;
        ImGui::SetCursorPos({left, y0});
        ImGui::BeginChild("grid", {w - left, h - y0 - StageManager::kDockReserve}, 0, ImGuiWindowFlags_NoBackground);
        ImDrawList* gl = ImGui::GetWindowDrawList();
        int i = 0;
        for (const auto& a : dock_->apps()) {
            ImGui::SetCursorPos({x0 - left + cell_w * static_cast<float>(i % cols), cell_h * static_cast<float>(i / cols)});
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton(a.bundle_id.c_str(), {cell_w, cell_h})) open_app(a.bundle_id);
            ui::probe("home:" + a.bundle_id);
            const float s = ImGui::IsItemActive() ? icon - 6 : icon;
            ui::app_icon(gl, {p.x + (cell_w - s) / 2, p.y + 6 + (icon - s) / 2}, s, a.bundle_id, a.display_name);
            ui::text_at(gl, {p.x + cell_w / 2, p.y + icon + 24}, 14.5f, fg, ui::elide(a.display_name, cell_w - 4));
            ++i;
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void Shell::draw_status_bar(float w, const PlatformStatus& st) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::pal().bar);
    begin_layer("##Status", {0, 0}, {w, StageManager::kTopBar});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::string left = clock_text("%H:%M   %a %b %e");
    dl->AddText({16, 9}, ui::pal().text, left.c_str());
    std::string right = net_->ready() ? "Network on" : "Network off";
    if (st.battery_percent >= 0) right += "   " + std::to_string(st.battery_percent) + "%" + (st.charging ? " charging" : "");
    const float rw = ImGui::CalcTextSize(right.c_str()).x;
    dl->AddText({w - rw - 16, 9}, ui::pal().text, right.c_str());
    ImGui::SetCursorPos({w - rw - 32, 0});
    if (ImGui::InvisibleButton("cc", {rw + 32, StageManager::kTopBar})) show(Overlay::ControlCenter);
    ui::probe("status:control");
    // Window switcher handle.
    dl->AddRectFilled({w / 2 - 40, 13}, {w / 2 + 40, 20}, ui::pal().dim, 4);
    ImGui::SetCursorPos({w / 2 - 70, 0});
    if (ImGui::InvisibleButton("sw", {140, StageManager::kTopBar})) show(Overlay::Switcher);
    ui::probe("status:switcher");
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void Shell::draw_strip(float h) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::pal().bar);
    begin_layer("##Strip", {8, StageManager::kTopBar + 8}, {StageManager::kStripWidth - 16, h - StageManager::kTopBar - StageManager::kDockReserve - 16},
                0);
    ui::text_dim("Stage Strip");
    ImGui::BeginChild("list");
    uint64_t picked = 0;
    for (const auto& w : stage_.windows()) {
        if (!w.minimized_to_strip) continue;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float cw = ImGui::GetContentRegionAvail().x;
        if (ImGui::InvisibleButton(w.app_bundle_id.c_str(), {cw, 84})) picked = w.window_id;
        ui::probe("strip:" + w.app_bundle_id);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, {p.x + cw, p.y + 84}, ImGui::IsItemHovered() ? ui::pal().line : ui::pal().field, 10);
        ui::app_icon(dl, {p.x + cw / 2 - 20, p.y + 10}, 40, w.app_bundle_id, w.title);
        ui::text_at(dl, {p.x + cw / 2, p.y + 66}, 13, ui::pal().text, ui::elide(w.title, cw + 10));
    }
    ImGui::EndChild();
    ImGui::End();
    ImGui::PopStyleColor();
    if (picked) stage_.focus_window(picked);
}

void Shell::draw_windows() {
    const auto* f = stage_.focused_window();
    const uint64_t focus = f ? f->window_id : 0;
    for (uint64_t id : stage_.draw_order()) {
        if (id == focus && focus != focus_seen_) ImGui::SetNextWindowFocus();
        draw_window(id);
    }
    focus_seen_ = focus;
}

void Shell::draw_window(uint64_t id) {
    const TabletWindow* found = stage_.find(id);
    if (!found) return; // an earlier window's app closed or moved it
    const TabletWindow w = *found; // apps may change the stage while they draw
    const bool floating = w.mode == WindowMode::StageFloating;
    const bool lifted = floating || w.mode == WindowMode::SlideOver;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, lifted ? 14.0f : 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, lifted ? 1.0f : 0.0f);
    const bool open = begin_layer(window_name(id).c_str(), {w.x, w.y}, {w.width, w.height}, ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(3);
    if (!open) { ImGui::End(); return; }
    if (!w.focused && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) stage_.focus_window(id);

    const float bar = 40;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    dl->AddRectFilled(o, {o.x + w.width, o.y + bar}, ui::pal().panel, lifted ? 14.0f : 0.0f, ImDrawFlags_RoundCornersTop);
    ui::app_icon(dl, {o.x + 12, o.y + 9}, 22, w.app_bundle_id, w.title);
    dl->AddText({o.x + 42, o.y + 11}, w.focused ? ui::pal().text : ui::pal().dim, ui::elide(w.title, w.width - 42 - 150).c_str());

    const std::string tag = ":" + w.app_bundle_id;
    ImGui::SetCursorPos({w.width - 128, 3});
    if (ui::button("layout" + tag, "...", {38, 34}, ui::Tone::Quiet)) ImGui::OpenPopup("layout");
    ImGui::SameLine(0, 2);
    if (ui::button("minimize" + tag, "-", {38, 34}, ui::Tone::Quiet)) stage_.minimize_window(id);
    ImGui::SameLine(0, 2);
    if (ui::button("close" + tag, "x", {38, 34}, ui::Tone::Quiet)) to_close_.push_back(id);
    if (floating || w.mode == WindowMode::SlideOver) {
        ImGui::SetCursorPos({0, 0});
        ImGui::InvisibleButton("drag", {w.width - 132, bar});
        ui::probe("drag" + tag);
        if (ImGui::IsItemActive() && floating) stage_.move_floating(id, ImGui::GetIO().MouseDelta.x, ImGui::GetIO().MouseDelta.y);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) stage_.set_window_mode(id, WindowMode::FullScreen);
    }
    if (ImGui::BeginPopup("layout")) {
        const std::pair<const char*, WindowMode> modes[] = {{"Full Screen", WindowMode::FullScreen}, {"Split Left", WindowMode::SplitViewLeft},
                                                            {"Split Right", WindowMode::SplitViewRight}, {"Slide Over", WindowMode::SlideOver},
                                                            {"Stage Window", WindowMode::StageFloating}};
        for (const auto& [label, mode] : modes) {
            if (ui::button(std::string("mode:") + window_mode_name(mode) + tag, label, {170, 0}, w.mode == mode ? ui::Tone::Selected : ui::Tone::Quiet)) {
                stage_.set_window_mode(id, mode);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    ImGui::SetCursorPos({0, bar});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
    const ImVec2 body{w.width, w.height - bar};
    if (ImGui::BeginChild("body", body, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground)) {
        ImGui::PopStyleVar();
        ensure_app(w.app_bundle_id);
        if (App* a = app(w.app_bundle_id)) a->draw(ImGui::GetContentRegionAvail(), w.focused && overlay_ == Overlay::None);
    } else {
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    if (floating) {
        ImGui::SetCursorPos({w.width - 26, w.height - 26});
        ImGui::BeginChild("grip", {26, 26}, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        ImGui::InvisibleButton("resize", {26, 26});
        ui::probe("resize" + tag);
        if (ImGui::IsItemActive()) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            stage_.resize_floating(id, m.x - w.x + 8, m.y - w.y + 8);
        }
        const ImVec2 c{o.x + w.width, o.y + w.height};
        for (float d : {8.0f, 14.0f}) ImGui::GetWindowDrawList()->AddLine({c.x - d - 4, c.y - 5}, {c.x - 5, c.y - d - 4}, ui::pal().dim, 2);
        ImGui::EndChild();
    }
    ImGui::End();
}

void Shell::draw_divider(float h) {
    const float x = stage_.divider_x();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    const float y = StageManager::kTopBar, dh = h - StageManager::kTopBar - StageManager::kDockReserve;
    begin_layer("##Divider", {x - 9, y}, {18, dh}, ImGuiWindowFlags_NoBackground);
    ImGui::InvisibleButton("divider", {18, dh});
    ui::probe("divider");
    if (ImGui::IsItemActive()) {
        const float left = stage_.content_left();
        stage_.set_split_ratio((ImGui::GetIO().MousePos.x - left) / (stage_.screen_width() - left));
    }
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled({x - 4, y}, {x + 4, y + dh}, IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled({x - 2, y + dh / 2 - 30}, {x + 2, y + dh / 2 + 30}, IM_COL32(190, 196, 210, 255), 2);
    ImGui::End();
    ImGui::PopStyleVar(3);
}

void Shell::draw_dock(float w, float h) {
    auto shown = dock_->dock_apps();
    // Running apps that are not pinned appear after the pinned ones.
    for (const auto& win : stage_.windows()) {
        const auto* e = dock_->find(win.app_bundle_id);
        if (e && !e->pinned_to_dock) shown.push_back(*e);
    }
    const float n = static_cast<float>(shown.size() + 1);
    const float slot = std::min(66.0f, (w - 60) / n);
    const float icon = slot - 14, dw = slot * n + 20, dh = icon + 20;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::pal().bar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 22);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    begin_layer("##Dock", {(w - dw) / 2, h - dh - 12}, {dw, dh}, ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetWindowPos();
    std::string launch;
    float x = 10;
    for (const auto& a : shown) {
        ImGui::SetCursorPos({x, 0});
        if (ImGui::InvisibleButton(a.bundle_id.c_str(), {slot, dh})) launch = a.bundle_id;
        ui::probe("dock:" + a.bundle_id);
        if (ImGui::IsItemHovered() && !svc_->finger) ImGui::SetTooltip("%s", a.display_name.c_str());
        const float s = ImGui::IsItemActive() ? icon - 5 : icon;
        ui::app_icon(dl, {o.x + x + (slot - s) / 2, o.y + 8 + (icon - s) / 2}, s, a.bundle_id, a.display_name);
        if (stage_.find_app(a.bundle_id)) dl->AddCircleFilled({o.x + x + slot / 2, o.y + dh - 6}, 2.5f, ui::pal().text);
        x += slot;
    }
    ImGui::SetCursorPos({x, 0});
    if (ImGui::InvisibleButton("spot", {slot, dh})) show(Overlay::Spotlight);
    ui::probe("dock:spotlight");
    const ImVec2 c{o.x + x + slot / 2 - 2, o.y + dh / 2 - 3};
    dl->AddCircle(c, icon * 0.24f, ui::pal().text, 0, 3);
    dl->AddLine({c.x + icon * 0.18f, c.y + icon * 0.18f}, {c.x + icon * 0.36f, c.y + icon * 0.36f}, ui::pal().text, 4);
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    if (!launch.empty()) open_app(launch);
}

void Shell::draw_spotlight(float w, float h) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(8, 10, 18, 150));
    begin_layer("##Spotlight", {0, 0}, {w, h});
    ImGui::PopStyleColor();
    const float pw = std::min(620.0f, w - 40);
    ImGui::SetCursorPos({(w - pw) / 2, h * 0.18f});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::pal().panel);
    ImGui::BeginChild("panel", {pw, 0}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY);
    if (overlay_opened_) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    if (ui::input("spotlight", spotlight_, "Search apps and documents")) spotlight_index_ = 0;

    struct Hit { std::string label, detail, app, doc; };
    std::vector<Hit> hits;
    if (spotlight_.empty()) {
        for (const auto& a : dock_->dock_apps()) hits.push_back({a.display_name, a.category, a.bundle_id, ""});
    } else {
        for (const auto& a : dock_->search_spotlight(spotlight_)) hits.push_back({a.display_name, a.category, a.bundle_id, ""});
        std::string q = spotlight_;
        for (char& c : q) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::vector<std::string> dirs{""};
        for (std::size_t i = 0; i < dirs.size() && dirs.size() < 200 && hits.size() < 12; ++i) {
            const std::string dir = dirs[i];
            for (const auto& f : storage_->documents().list(dir)) {
                const std::string path = path_join(dir, f.name);
                if (f.is_dir) { dirs.push_back(path); continue; }
                std::string low = f.name;
                for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (low.find(q) != std::string::npos && !app_for_file(path).empty() && hits.size() < 12) hits.push_back({f.name, dir.empty() ? "Documents" : dir, "", path});
            }
        }
    }
    const int count = static_cast<int>(hits.size());
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ++spotlight_index_;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) --spotlight_index_;
    spotlight_index_ = std::clamp(spotlight_index_, 0, std::max(0, count - 1));
    int go = ImGui::IsKeyPressed(ImGuiKey_Enter, false) && count ? spotlight_index_ : -1;
    for (int i = 0; i < count; ++i) {
        const auto& r = hits[static_cast<std::size_t>(i)];
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float cw = ImGui::GetContentRegionAvail().x;
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("hit", {cw, 46})) go = i;
        ImGui::PopID();
        ui::probe("hit:" + std::to_string(i));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const bool sel = i == spotlight_index_;
        if (sel || ImGui::IsItemHovered()) dl->AddRectFilled(p, {p.x + cw, p.y + 46}, sel ? ui::pal().accent : ui::pal().field, 10);
        const std::string id = r.app.empty() ? app_for_file(r.doc) : r.app;
        ui::app_icon(dl, {p.x + 8, p.y + 8}, 30, id, r.label);
        dl->AddText({p.x + 50, p.y + 14}, sel ? ui::pal().accent_text : ui::pal().text, ui::elide(r.label, cw * 0.6f).c_str());
        const std::string d = ui::elide(r.detail, cw * 0.25f);
        dl->AddText({p.x + cw - 12 - ImGui::CalcTextSize(d.c_str()).x, p.y + 14}, sel ? ui::pal().accent_text : ui::pal().dim, d.c_str());
    }
    if (count == 0) ui::text_dim("Nothing matches \"" + spotlight_ + "\".");
    const bool inside = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (go >= 0) {
        const Hit r = hits[static_cast<std::size_t>(go)];
        overlay_ = Overlay::None;
        if (r.app.empty()) open_document(r.doc);
        else open_app(r.app);
    } else if (!inside && !overlay_opened_ && ImGui::IsMouseClicked(0)) {
        overlay_ = Overlay::None;
    }
    ImGui::End();
}

void Shell::draw_switcher(float w, float h) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(8, 10, 18, 190));
    begin_layer("##Switcher", {0, 0}, {w, h});
    ImGui::PopStyleColor();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cw = 230, ch = 190;
    const int n = static_cast<int>(stage_.windows().size());
    const int cols = std::max(1, std::min(n, static_cast<int>((w - 60) / cw)));
    const int rows = n == 0 ? 0 : (n + cols - 1) / cols;
    const float x0 = (w - cw * static_cast<float>(cols)) / 2, y0 = std::max(60.0f, (h - ch * static_cast<float>(rows)) / 2);
    uint64_t pick = 0;
    bool any = false;
    int i = 0;
    for (const auto& win : stage_.windows()) {
        const ImVec2 p{x0 + cw * static_cast<float>(i % cols) + 10, y0 + ch * static_cast<float>(i / cols) + 10};
        ImGui::PushID(i++);
        ImGui::SetNextItemAllowOverlap();
        ImGui::SetCursorPos(p);
        if (ImGui::InvisibleButton("card", {cw - 20, ch - 20})) pick = win.window_id;
        any = any || ImGui::IsItemHovered();
        ui::probe("card:" + win.app_bundle_id);
        dl->AddRectFilled(p, {p.x + cw - 20, p.y + ch - 20}, ui::pal().panel, 16);
        if (win.focused) dl->AddRect(p, {p.x + cw - 20, p.y + ch - 20}, ui::pal().accent, 16, 3);
        ui::app_icon(dl, {p.x + cw / 2 - 42, p.y + 34}, 64, win.app_bundle_id, win.title);
        ui::text_at(dl, {p.x + cw / 2 - 10, p.y + 122}, 16, ui::pal().text, ui::elide(win.title, cw - 40));
        ui::text_at(dl, {p.x + cw / 2 - 10, p.y + 144}, 13, ui::pal().dim, win.minimized_to_strip ? "in the strip" : "open");
        ImGui::SetCursorPos({p.x + cw - 58, p.y + 4});
        if (ui::button("quit:" + win.app_bundle_id, "x", {34, 32}, ui::Tone::Quiet)) { to_close_.push_back(win.window_id); pick = 0; }
        any = any || ImGui::IsItemHovered();
        ImGui::PopID();
    }
    if (n == 0) ui::text_at(dl, {w / 2, h / 2}, 20, IM_COL32_WHITE, "No apps are open");
    if (pick) {
        stage_.focus_window(pick);
        overlay_ = Overlay::None;
    } else if (!any && !overlay_opened_ && ImGui::IsMouseClicked(0)) {
        overlay_ = Overlay::None;
    }
    ImGui::End();
}

void Shell::draw_control_center(float w, float h) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(8, 10, 18, 90));
    begin_layer("##Control", {0, 0}, {w, h});
    ImGui::PopStyleColor();
    ImGui::SetCursorPos({w - 372, StageManager::kTopBar + 8});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::pal().panel);
    ImGui::BeginChild("panel", {360, 0}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY);
    ui::heading("Control Center");
    auto setting = [&](const char* key, const char* label, bool fallback) {
        bool v = settings_->get_bool(key, fallback);
        if (ui::toggle(std::string("cc:") + key, label, &v)) settings_->set_bool(key, v);
        return v;
    };
    setting("dark", "Dark appearance", true);
    const bool strip = setting("stage_strip", "Stage Strip", true);
    if (strip != stage_.stage_strip_enabled()) stage_.toggle_stage_strip(strip);
    setting("palm_rejection", "Palm rejection", true);
    setting("stylus_only", "Draw with the pen only", false);
    if (ui::button("cc:rotate", "Rotate screen", {-1, 0})) rotate_ = true;
    ImGui::Separator();
    ui::heading("Notifications", 17);
    if (notices_.empty()) ui::text_dim("None");
    ImGui::BeginChild("notices", {0, notices_.empty() ? 1.0f : std::min(240.0f, 26.0f * static_cast<float>(notices_.size()) + 10)});
    for (auto it = notices_.rbegin(); it != notices_.rend(); ++it) ImGui::TextWrapped("%s", it->text.c_str());
    ImGui::EndChild();
    if (!notices_.empty() && ui::button("cc:clear", "Clear", {-1, 0})) notices_.clear();
    const bool inside = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (!inside && !overlay_opened_ && ImGui::IsMouseClicked(0)) overlay_ = Overlay::None;
    ImGui::End();
}

void Shell::draw_toasts(float w) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    begin_layer("##Toasts", {w / 2 - 230, StageManager::kTopBar + 6}, {460, 190}, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float y = StageManager::kTopBar + 10;
    int shown = 0;
    for (auto it = notices_.rbegin(); it != notices_.rend() && shown < 3; ++it) {
        const double age = svc_->now - it->at;
        if (age > kToastSeconds) break;
        const std::string t = ui::elide(it->text, 400);
        const float tw = ImGui::CalcTextSize(t.c_str()).x;
        dl->AddRectFilled({w / 2 - tw / 2 - 20, y}, {w / 2 + tw / 2 + 20, y + 40}, ui::pal().accent, 20);
        dl->AddText({w / 2 - tw / 2, y + 12}, ui::pal().accent_text, t.c_str());
        y += 48;
        ++shown;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace brians::ipados
