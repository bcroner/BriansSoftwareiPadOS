// Runs the whole shell with no window and uses it the way a person would: tapping,
// dragging and typing on widgets found by name.
#include "check.hpp"
#include "app.hpp"
#include "shell.hpp"
#include "imgui_impl_null.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <thread>
#include <utility>
#include <unistd.h>
#include <vector>
#include <string>
#include <memory>

using namespace brians::ipados;
namespace fs = std::filesystem;

static const std::string P = "org.brianssoftware.";

class Driver {
public:
    Driver(const fs::path& data, std::vector<fs::path> plugins) {
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().DisplaySize = {1376, 1032};
        ImGui::GetIO().ConfigInputTrickleEventQueue = true;
        ui::load_fonts();
        ImGui_ImplNull_Init();
        shell = std::make_unique<Shell>(data, std::move(plugins));
        step(3);
    }
    ~Driver() {
        shell.reset();
        ImGui_ImplNull_Shutdown();
        ImGui::DestroyContext();
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            ImGui_ImplNull_NewFrame();
            ImGui::GetIO().DisplaySize = {width, height};
            ImGui::GetIO().DeltaTime = 1.0f / 60;
            ImGui::NewFrame();
            now += 1.0 / 60;
            shell->frame(width, height, now, {80, false});
            ImGui::Render();
            ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
        }
    }
    bool has(const std::string& id) const { return ui::probes().count(id) != 0; }
    ImVec2 at(const std::string& id, float fx = 0.5f, float fy = 0.5f) {
        const auto it = ui::probes().find(id);
        if (it == ui::probes().end()) {
            ++g_failed;
            std::cerr << "not on screen: " << id << "\n";
            return {-1, -1};
        }
        const auto& r = it->second;
        return {r.min.x + (r.max.x - r.min.x) * fx, r.min.y + (r.max.y - r.min.y) * fy};
    }
    void click(ImVec2 p) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(p.x, p.y);
        step(2);
        io.AddMouseButtonEvent(0, true);
        step(2);
        io.AddMouseButtonEvent(0, false);
        step(3);
    }
    void tap(const std::string& id) { click(at(id)); }
    void drag(ImVec2 a, ImVec2 b, int moves = 12) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(a.x, a.y);
        step(2);
        io.AddMouseButtonEvent(0, true);
        step(2);
        for (int i = 1; i <= moves; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(moves);
            io.AddMousePosEvent(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
            step();
        }
        io.AddMouseButtonEvent(0, false);
        step(3);
    }
    void type(const std::string& s) {
        ImGui::GetIO().AddInputCharactersUTF8(s.c_str());
        step(static_cast<int>(s.size()) + 2);
    }
    void key(ImGuiKey k, ImGuiKey mod = ImGuiKey_None) {
        auto& io = ImGui::GetIO();
        if (mod != ImGuiKey_None) io.AddKeyEvent(mod, true);
        io.AddKeyEvent(k, true);
        step(2);
        io.AddKeyEvent(k, false);
        if (mod != ImGuiKey_None) io.AddKeyEvent(mod, false);
        step(2);
    }
    void swipe(int fingers, float x0, float y0, float x1, float y1) {
        for (int i = 0; i < fingers; ++i) shell->touch(0, i, x0 + 0.03f * static_cast<float>(i), y0, 0.5f, 1000);
        step();
        for (int i = 0; i < fingers; ++i) shell->touch(1, i, x1 + 0.03f * static_cast<float>(i), y1, 0.5f, 50000);
        for (int i = 0; i < fingers; ++i) shell->touch(2, i, x1 + 0.03f * static_cast<float>(i), y1, 0.5f, 90000);
        step(2);
    }
    const TabletWindow* win(const std::string& name) { return shell->stage().find_app(P + name); }
    const Sandbox& docs() { return shell->services().storage.documents(); }
    std::unique_ptr<Shell> shell;
    double now = 0;
    float width = 1376, height = 1032;
};

static void test_shell(Driver& d) {
    CHECK(d.has("home:" + P + "notes")); // home screen first
    d.tap("home:" + P + "files");
    CHECK(d.win("files") && d.win("files")->focused);
    d.tap("dock:" + P + "notes");
    CHECK_EQ(d.shell->stage().windows().size(), std::size_t{2});
    d.tap("dock:" + P + "notes"); // tapping again must not open a copy
    CHECK_EQ(d.shell->stage().windows().size(), std::size_t{2});

    d.tap("layout:" + P + "notes");
    d.tap("mode:split-left:" + P + "notes");
    CHECK(d.win("notes")->mode == WindowMode::FullScreen); // half with no partner fills the screen
    d.tap("layout:" + P + "files"); // the floating window stays reachable
    d.tap("mode:split-right:" + P + "files");
    CHECK(d.shell->stage().split_active());
    d.drag(d.at("divider"), {1376 * 0.3f, 400});
    CHECK(std::fabs(d.shell->stage().split_ratio() - 0.3f) < 0.02f);

    d.tap("minimize:" + P + "files");
    CHECK(d.has("strip:" + P + "files"));
    CHECK(d.win("notes")->mode == WindowMode::FullScreen);
    d.tap("strip:" + P + "files");
    CHECK(d.win("files")->focused && !d.win("files")->minimized_to_strip);

    d.tap("layout:" + P + "files");
    d.tap("mode:stage:" + P + "files");
    const float x = d.win("files")->x, w = d.win("files")->width;
    const ImVec2 bar = d.at("drag:" + P + "files", 0.3f);
    d.drag(bar, {bar.x + 120, bar.y + 40});
    CHECK(std::fabs(d.win("files")->x - x - 120) < 3);
    const ImVec2 grip = d.at("resize:" + P + "files");
    d.drag(grip, {grip.x - 150, grip.y - 60});
    CHECK(std::fabs(d.win("files")->width - (w - 150)) < 14);

    d.key(ImGuiKey_K, ImGuiMod_Ctrl);
    CHECK(d.has("spotlight"));
    d.type("term");
    d.key(ImGuiKey_Enter);
    CHECK(d.win("terminal") && d.win("terminal")->focused);
    CHECK(!d.has("spotlight"));

    d.swipe(4, 0.3f, 0.8f, 0.3f, 0.5f);
    CHECK(d.has("card:" + P + "terminal"));
    d.tap("quit:" + P + "terminal");
    CHECK(!d.win("terminal"));
    d.tap("card:" + P + "files");
    CHECK(d.win("files")->focused && !d.has("card:" + P + "files"));

    d.swipe(1, 0.5f, 0.99f, 0.5f, 0.6f); // home
    CHECK(d.shell->stage().draw_order().empty());
    CHECK(d.has("home:" + P + "notes"));
    d.swipe(1, 0.95f, 0.01f, 0.95f, 0.4f);
    CHECK(d.has("cc:dark"));
    const ImU32 before = ui::pal().window;
    d.tap("cc:dark");
    CHECK(ui::pal().window != before);
    d.tap("cc:dark");
    d.tap("cc:rotate");
    CHECK(d.shell->take_rotate_request());
    std::swap(d.width, d.height);
    d.click({200, 900}); // a tap outside closes it
    CHECK(!d.has("cc:dark"));
    CHECK_EQ(d.shell->stage().screen_width(), 1032.0f);
    std::swap(d.width, d.height);
    d.step(2);
}

static void test_notes(Driver& d) {
    d.shell->open_app(P + "notes");
    d.shell->stage().set_window_mode(d.win("notes")->window_id, WindowMode::FullScreen);
    d.step(3);
    const ImVec2 a = d.at("notes:canvas", 0.3f, 0.5f), b = d.at("notes:canvas", 0.6f, 0.6f);
    d.drag(a, b);
    d.drag({a.x, a.y + 100}, {b.x, b.y + 100});
    d.step(90); // saves itself after a pause
    const auto saved = d.docs().read("Notes/Note.bsink");
    CHECK(saved.has_value());
    auto strokes = [&] {
        d.step(90);
        const std::string t = d.docs().read("Notes/Note.bsink").value_or("");
        int n = 0;
        for (std::size_t p = t.find("\nS "); p != std::string::npos; p = t.find("\nS ", p + 1)) ++n;
        return n;
    };
    CHECK_EQ(strokes(), 2);
    d.key(ImGuiKey_Z, ImGuiMod_Ctrl);
    CHECK_EQ(strokes(), 1);
    d.swipe(3, 0.5f, 0.5f, 0.5f, 0.5f); // three-finger tap: redo
    CHECK_EQ(strokes(), 2);
    d.tap("notes:eraser");
    d.drag({(a.x + b.x) / 2, a.y - 40}, {(a.x + b.x) / 2, b.y + 20});
    CHECK_EQ(strokes(), 1);
    d.tap("notes:pen");
    d.tap("notes:export");
    CHECK(d.docs().read("Notes/Note.svg").value_or("").starts_with("<svg"));

    // Pen only: a finger leaves no ink.
    auto& set = d.shell->services().settings;
    set.set_bool("stylus_only", true);
    set.set_bool("simulate_finger", true);
    d.drag(a, b);
    CHECK_EQ(strokes(), 1);
    set.set_bool("stylus_only", false);
    set.set_bool("simulate_finger", false);
}

static void test_office(Driver& d) {
    d.tap("dock:" + P + "officesuite");
    d.click(d.at("office:text"));
    d.type("Hello tablet world");
    d.step(90);
    CHECK_EQ(d.docs().read("Office/Document.txt").value_or(""), std::string("Hello tablet world"));
    d.tap("write:new");
    d.click(d.at("office:text"));
    d.type("Second");
    d.step(90);
    CHECK_EQ(d.docs().read("Office/Document 2.txt").value_or(""), std::string("Second"));
    CHECK_EQ(d.docs().read("Office/Document.txt").value_or(""), std::string("Hello tablet world")); // the first is untouched
    d.tap("write:name");
    d.key(ImGuiKey_A, ImGuiMod_Ctrl);
    d.type("Renamed");
    d.key(ImGuiKey_Enter);
    CHECK(d.docs().exists("Office/Renamed.txt") && !d.docs().exists("Office/Document 2.txt"));

    d.tap("office:sheet");
    d.tap("cell:A1");
    d.type("20");
    d.key(ImGuiKey_Enter); // moves to A2
    d.type("22");
    d.key(ImGuiKey_Enter);
    d.type("=SUM(A1:A2)");
    d.tap("cell:C3"); // clicking away also keeps the entry
    d.type("x,y");
    d.key(ImGuiKey_Enter);
    d.step(90);
    CHECK_EQ(d.docs().read("Office/Sheet.csv").value_or(""), std::string("20,,\n22,,\n=SUM(A1:A2),,\"x,y\"\n"));
}

static void test_cad(Driver& d) {
    d.tap("dock:" + P + "bdecad");
    d.tap("cad:Rectangle");
    const ImVec2 a = d.at("cad:canvas", 0.3f, 0.3f), b = d.at("cad:canvas", 0.6f, 0.6f);
    d.drag(a, b);
    d.tap("cad:Circle");
    d.drag(d.at("cad:canvas", 0.75f, 0.3f), d.at("cad:canvas", 0.85f, 0.3f));
    d.step(90);
    std::string s = d.docs().read("Sketches/Sketch.bsketch").value_or("");
    CHECK(s.find("\nR ") != std::string::npos && s.find("\nC ") != std::string::npos);
    d.tap("cad:dxf");
    CHECK(d.docs().read("Sketches/Sketch.dxf").value_or("").find("CIRCLE") != std::string::npos);
    d.tap("cad:Select");
    d.click({a.x, (a.y + b.y) / 2}); // the rectangle's left side
    CHECK(d.has("cad:delete"));
    d.tap("cad:delete");
    d.step(90);
    s = d.docs().read("Sketches/Sketch.bsketch").value_or("");
    CHECK(s.find("\nR ") == std::string::npos && s.find("\nC ") != std::string::npos);
    d.tap("cad:undo");
    d.step(90);
    CHECK(d.docs().read("Sketches/Sketch.bsketch").value_or("").find("\nR ") != std::string::npos);
}

static void test_files(Driver& d) {
    d.tap("dock:" + P + "files");
    d.tap("files:docs");
    d.tap("files:new-folder");
    d.key(ImGuiKey_A, ImGuiMod_Ctrl);
    d.type("Work");
    d.key(ImGuiKey_Enter);
    CHECK(d.docs().is_dir("Work"));
    d.docs().write("draft.txt", "from files");
    d.step(2);
    d.tap("files:row:draft.txt");
    d.tap("files:copy");
    CHECK(d.docs().exists("draft copy.txt"));
    d.tap("files:open");
    CHECK(d.win("officesuite")->focused);
    // Renaming a file that is open keeps the app on the renamed file.
    d.tap("dock:" + P + "files");
    d.tap("files:row:draft.txt");
    d.tap("files:rename");
    d.key(ImGuiKey_A, ImGuiMod_Ctrl);
    d.type("final.txt");
    d.key(ImGuiKey_Enter);
    CHECK(d.docs().exists("final.txt"));
    d.tap("dock:" + P + "officesuite");
    d.click(d.at("office:text", 0.5f, 0.8f));
    d.type("!");
    d.step(90);
    CHECK_EQ(d.docs().read("final.txt").value_or(""), std::string("from files!"));
    CHECK(!d.docs().exists("draft.txt"));
    // Trashing it while open must not bring it back.
    d.tap("dock:" + P + "files");
    d.tap("files:row:final.txt");
    d.tap("files:trash");
    d.step(90);
    CHECK(!d.docs().exists("final.txt"));
    d.tap("files:trash-view");
    d.tap("files:row:final.txt");
    d.tap("files:restore");
    CHECK(d.docs().exists("final.txt"));
    d.tap("files:docs");
}

static void test_terminal(Driver& d) {
    d.tap("dock:" + P + "terminal");
    d.step(3);
    d.type("echo typed > t.txt");
    d.key(ImGuiKey_Enter);
    CHECK_EQ(d.docs().read("t.txt").value_or(""), std::string("typed\n"));
    d.type("open games");
    d.key(ImGuiKey_Enter);
    CHECK(d.win("gameengine") != nullptr);
}

static void test_others(Driver& d) {
    d.shell->open_app(P + "briansdb");
    d.step(3);
    d.tap("db:sample");
    CHECK(d.docs().read("BriansDB/studio.sql").value_or("").find("INSERT INTO parts") != std::string::npos);
    CHECK(d.has("db:table:parts"));

    d.shell->open_app(P + "gameengine");
    d.step(3);
    d.click(d.at("games:field"));
    d.step(300);
    d.tap("games:tiles");
    const ImVec2 m = d.at("games:board");
    for (int i = 0; i < 12; ++i) d.drag(m, {m.x + (i % 2 ? 90.0f : -90.0f), m.y + (i % 3 ? 0.0f : 200.0f)}, 3);
    CHECK(d.shell->services().settings.get_float("best.tiles", 0) > 0);

    d.shell->open_app(P + "settings");
    d.step(3);
    d.tap("set:dark");
    d.tap("set:dark");

    d.shell->open_app(P + "web");
    d.step(3);
    d.docs().write("page.html", "<title>Local</title><h1>Hi</h1><p>Body <a href=x>link</a> " + std::string(3000, 'w') + "</p>");
    CHECK(d.shell->open_document("page.html"));
    d.step(5);
    CHECK(!d.shell->open_document("nothing.xyz"));
}

static void test_plugins(Driver& d) {
    CHECK_EQ(d.shell->services().plugins.plugins().size(), std::size_t{2});
    for (const auto& e : d.shell->services().plugins.errors()) std::cerr << e << "\n";
    CHECK(d.shell->open_app(P + "calculator.bsapp"));
    d.step(3);
    for (const char* k : {"7", "*", "6", "="}) d.tap(std::string("plugin:") + k);
    d.type("+8");
    d.key(ImGuiKey_Enter);
    CHECK(d.shell->open_app("com.example.iosstyle"));
    d.step(5);
    CHECK(d.shell->app("com.example.iosstyle") != nullptr);
    d.tap("close:com.example.iosstyle");
    CHECK(d.shell->app("com.example.iosstyle") == nullptr);
}

int main(int argc, char** argv) {
    std::string t = (fs::temp_directory_path() / "bsipados-ui-XXXXXX").string();
    const fs::path tmp = mkdtemp(t.data());
    std::vector<fs::path> plugins;
    for (int i = 1; i < argc; ++i) plugins.emplace_back(argv[i]);
    std::vector<TabletWindow> before;
    {
        Driver d(tmp, plugins);
        test_shell(d);
        test_notes(d);
        test_office(d);
        test_cad(d);
        test_files(d);
        test_terminal(d);
        test_others(d);
        if (argc > 2) test_plugins(d);
        d.width = 720; d.height = 580; // the smallest window allowed
        d.step(5);
        for (const auto& a : std::vector<AppEntry>(d.shell->services().dock.apps())) {
            d.shell->open_app(a.bundle_id);
            for (auto m : {WindowMode::SlideOver, WindowMode::StageFloating, WindowMode::FullScreen}) {
                d.shell->stage().set_window_mode(d.shell->stage().find_app(a.bundle_id)->window_id, m);
                d.step(3);
            }
        }
        d.width = 1376; d.height = 1032;
        d.step(5);
        before = d.shell->stage().windows();
    }
    { // everything is where it was after a restart
        Driver d(tmp, plugins);
        CHECK_EQ(d.shell->stage().windows().size(), before.size());
        for (const auto& w : before) {
            const auto* now = d.shell->stage().find_app(w.app_bundle_id);
            CHECK(now && now->mode == w.mode && now->minimized_to_strip == w.minimized_to_strip);
        }
        d.step(5);
    }
    { // damaged saved files must not stop the shell from starting
        std::ofstream(tmp / "Library" / "session.conf") << "garbage\norg.x full 1 2 3 4 0 1\n" << P << "notes stage nan inf 1 1 0 1\n";
        std::ofstream(tmp / "Library" / "settings.conf") << "===\nsplit_ratio=abc\nnotes.last=../../etc/passwd\n";
        Driver d(tmp, plugins);
        d.step(5);
        CHECK(d.win("notes") == nullptr || std::isfinite(d.win("notes")->x));
    }
    fs::remove_all(tmp);
    return finish("ui_test");
}
