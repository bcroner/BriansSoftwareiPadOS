#include "check.hpp"
#include "calculator_core.hpp"
#include "db_session.hpp"
#include "dock_launcher.hpp"
#include "games.hpp"
#include "gesture_recognizer.hpp"
#include "html_text.hpp"
#include "sketch.hpp"
#include "spreadsheet.hpp"
#include "stage_manager.hpp"
#include "storage.hpp"
#include "stylus_engine.hpp"
#include "terminal_session.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <optional>
#include <string>

using namespace brians::ipados;
namespace fs = std::filesystem;

static fs::path temp_dir() {
    std::string t = (fs::temp_directory_path() / "bsipados-core-XXXXXX").string();
    return mkdtemp(t.data());
}

static void test_stage() {
    StageManager s(1376, 1032);
    const auto a = s.open_window("a", "A", WindowMode::FullScreen);
    const auto b = s.open_window("b", "B", WindowMode::SplitViewRight);
    CHECK(s.find(a)->mode == WindowMode::SplitViewLeft); // full screen moved over
    CHECK(s.split_active());
    CHECK(std::fabs(s.find(a)->x + s.find(a)->width + StageManager::kDividerGap - s.find(b)->x) < 0.01f);
    CHECK_EQ(s.find(b)->x + s.find(b)->width, 1376.0f);

    s.set_split_ratio(0.9f);
    CHECK_EQ(s.split_ratio(), 0.75f);

    const auto c = s.open_window("c", "C", WindowMode::SplitViewRight);
    CHECK(s.find(b)->minimized_to_strip); // evicted, not closed
    CHECK(s.stage_strip_visible());
    CHECK_EQ(s.find(a)->x, StageManager::kStripWidth); // apps make room for the strip
    s.close_window(c);
    CHECK(s.find(a)->mode == WindowMode::FullScreen); // the survivor fills the hole
    CHECK_EQ(s.focused_window()->window_id, a);

    s.focus_window(b); // comes back from the strip and takes the space
    CHECK(!s.find(b)->minimized_to_strip);
    CHECK(s.find(b)->mode == WindowMode::FullScreen);
    CHECK(s.find(a)->minimized_to_strip);

    const auto f1 = s.open_window("f1", "F1");
    const auto f2 = s.open_window("f2", "F2");
    CHECK(s.find(f1)->x != s.find(f2)->x); // cascaded
    const auto slide = s.open_window("sl", "SL", WindowMode::SlideOver);
    s.focus_window(f1);
    auto order = s.draw_order();
    CHECK_EQ(order.front(), b);
    CHECK_EQ(order.back(), slide); // slide over stays above stage windows
    CHECK_EQ(order[order.size() - 2], f1);

    s.move_floating(f1, -5000, -5000);
    CHECK(s.find(f1)->x >= s.content_left() && s.find(f1)->y >= StageManager::kTopBar);
    s.move_floating(f1, 90000, 90000);
    CHECK(s.find(f1)->x + s.find(f1)->width <= 1376.0f);
    s.resize_floating(f1, 1, 1);
    CHECK_EQ(s.find(f1)->width, StageManager::kMinWindowW);

    s.resize_screen(1032, 1376); // rotate
    for (const auto& w : s.windows()) CHECK(w.x + w.width <= 1032.5f);

    const auto before = s.focused_window()->window_id;
    s.cycle_focus(1);
    CHECK(s.focused_window()->window_id != before);
    s.minimize_all();
    CHECK(s.focused_window() == nullptr);
    CHECK(s.draw_order().empty());
    s.focus_window(9999);
    s.close_window(9999);
    CHECK_EQ(s.windows().size(), std::size_t{5});

    for (auto m : {WindowMode::FullScreen, WindowMode::SplitViewLeft, WindowMode::SplitViewRight, WindowMode::SlideOver, WindowMode::StageFloating}) {
        WindowMode back{};
        CHECK(window_mode_from_name(window_mode_name(m), back) && back == m);
    }

    // Any sequence of operations keeps the slot rules.
    std::srand(7);
    StageManager r(1000, 800);
    for (int i = 0; i < 20000; ++i) {
        const auto& ws = r.windows();
        const uint64_t id = ws.empty() ? 0 : ws[static_cast<std::size_t>(std::rand()) % ws.size()].window_id;
        const auto mode = static_cast<WindowMode>(std::rand() % 5);
        switch (std::rand() % 6) {
            case 0: if (ws.size() < 8) r.open_window("x", "X", mode); break;
            case 1: r.close_window(id); break;
            case 2: r.focus_window(id); break;
            case 3: r.minimize_window(id); break;
            default: r.set_window_mode(id, mode); break;
        }
        int count[5] = {};
        int focused = 0;
        for (const auto& w : r.windows()) {
            if (!w.minimized_to_strip) ++count[static_cast<int>(w.mode)];
            focused += w.focused;
        }
        const bool ok = count[0] <= 1 && count[1] <= 1 && count[2] <= 1 && count[3] <= 1 && focused <= 1 && (count[0] == 0 || count[1] + count[2] == 0);
        if (!ok) { CHECK(ok); break; }
    }
}

static void test_stylus() {
    StylusEngine e;
    GestureEvent finger{.source = InputSource::TouchFinger};
    GestureEvent pen{.source = InputSource::ActiveStylus};
    CHECK(e.should_accept_input(finger));
    e.begin_stroke(0, 0, 0.5f, 1.5f, 1'000'000);
    CHECK(!e.should_accept_input(finger));
    CHECK(e.should_accept_input(pen));
    e.append_sample(10, 0, 0.6f, 1.5f, 1'010'000);
    e.append_sample(20, 0, 0.7f, 1.5f, 1'020'000);
    const auto p = e.predict(10'000);
    CHECK(p && p->predicted && std::fabs(p->x - 30) < 0.01f);
    e.end_stroke();
    CHECK(!e.should_accept_input(finger, 1'100'000)); // palm still down just after the pen lifts
    CHECK(e.should_accept_input(finger, 1'500'000));
    e.set_palm_rejection(false);
    CHECK(e.should_accept_input(finger, 1'100'000));
    e.set_stylus_only(true);
    CHECK(!e.should_accept_input(finger, 9'000'000));
    e.set_stylus_only(false);
    e.set_palm_rejection(true);

    e.begin_stroke(0, 100, 0.5f, 1.5f, 2'000'000, 0xFF0000FF, InputSource::TouchFinger);
    CHECK(e.should_accept_input(finger, 2'000'100)); // a finger may finish its own stroke
    e.append_sample(50, 100, 0.5f, 1.5f, 2'100'000);
    e.end_stroke();
    CHECK_EQ(e.stroke_count(), std::size_t{2});

    const std::string saved = e.serialize();
    StylusEngine back;
    CHECK(back.deserialize(saved));
    CHECK_EQ(back.serialize(), saved);
    CHECK(!back.deserialize("BSINK 1\nS 1 3 0 99999999999\n"));
    CHECK(!back.deserialize("junk"));
    CHECK_EQ(back.stroke_count(), std::size_t{2}); // a bad file leaves the ink alone
    CHECK(e.to_svg().find("#ff0000") != std::string::npos);

    CHECK_EQ(e.erase_at(25, 100, 5), 1);
    CHECK_EQ(e.erase_at(500, 500, 5), 0);
    e.end_erase();
    CHECK(e.undo());
    CHECK_EQ(e.stroke_count(), std::size_t{2});
    CHECK(e.redo());
    CHECK_EQ(e.stroke_count(), std::size_t{1});
    e.undo(); e.undo(); e.undo();
    CHECK_EQ(e.stroke_count(), std::size_t{0});
    CHECK(!e.undo());

    InkStroke s;
    const InkPoint light{0, 0, 0.1f, 1.57f, 0, false}, hard{0, 0, 1.0f, 1.57f, 0, false}, flat{0, 0, 1.0f, 0.4f, 0, false};
    CHECK(StylusEngine::width_at(s, light) < StylusEngine::width_at(s, hard));
    CHECK(StylusEngine::width_at(s, hard) < StylusEngine::width_at(s, flat));
}

static void test_gestures() {
    GestureRecognizer g;
    auto swipe = [&](int n, float x0, float y0, float x1, float y1) {
        std::optional<ShellGesture> r;
        for (int i = 0; i < n; ++i) g.finger_down(i, x0 + 0.05f * static_cast<float>(i), y0, 0);
        for (int i = 0; i < n; ++i) g.finger_move(i, x1 + 0.05f * static_cast<float>(i), y1);
        for (int i = 0; i < n; ++i) r = g.finger_up(i, x1 + 0.05f * static_cast<float>(i), y1, 100'000);
        return r;
    };
    CHECK(swipe(1, 0.5f, 0.99f, 0.5f, 0.6f) == ShellGesture::Home);
    CHECK(!swipe(1, 0.5f, 0.5f, 0.5f, 0.2f));
    CHECK(swipe(1, 0.9f, 0.01f, 0.9f, 0.3f) == ShellGesture::ControlCenter);
    CHECK(swipe(1, 0.4f, 0.01f, 0.4f, 0.3f) == ShellGesture::Spotlight);
    CHECK(swipe(4, 0.3f, 0.7f, 0.3f, 0.4f) == ShellGesture::AppSwitcher);
    CHECK(swipe(4, 0.6f, 0.5f, 0.2f, 0.5f) == ShellGesture::NextApp);
    CHECK(swipe(3, 0.2f, 0.5f, 0.6f, 0.5f) == ShellGesture::PreviousApp);
    CHECK(swipe(2, 0.5f, 0.5f, 0.5f, 0.5f) == ShellGesture::Undo);
    CHECK(swipe(3, 0.5f, 0.5f, 0.5f, 0.5f) == ShellGesture::Redo);
    CHECK(!swipe(2, 0.5f, 0.5f, 0.8f, 0.5f));
    CHECK(!g.finger_up(77, 0, 0, 0));
    CHECK_EQ(g.fingers(), 0);
}

static void test_storage(const fs::path& tmp) {
    DeviceStorage d(tmp / "device");
    const auto& docs = d.documents();
    CHECK(docs.write("a/b.txt", "hello"));
    CHECK_EQ(docs.read("a/b.txt").value_or("?"), std::string("hello"));
    std::ofstream(tmp / "secret.txt") << "secret";
    CHECK(!docs.read("../../secret.txt"));
    CHECK(!docs.read((tmp / "secret.txt").string()));
    CHECK(!docs.write("../escape.txt", "x"));
    CHECK(!docs.remove("", true));
    CHECK(!docs.remove("a/..", true));
    CHECK(!docs.remove("a/../..", true));
    std::error_code ec;
    fs::create_symlink(tmp, docs.root() / "link", ec);
    CHECK(!ec && !docs.read("link/secret.txt"));
    fs::remove(docs.root() / "link");
    // A sibling whose name starts with the root's name is still outside.
    fs::create_directories(tmp / "device" / "Documents2");
    std::ofstream(tmp / "device" / "Documents2" / "x") << "x";
    CHECK(!docs.read("../Documents2/x"));

    CHECK(!docs.rename("a/b.txt", "a/b.txt"));
    CHECK(docs.write("c.txt", "c"));
    CHECK(!docs.rename("a/b.txt", "c.txt")); // no silent overwrite
    CHECK_EQ(docs.unique_name("", "c", ".txt"), std::string("c 2.txt"));
    const auto t = d.move_to_trash("c.txt");
    CHECK(t && !docs.exists("c.txt") && d.trash().exists(*t));
    CHECK(docs.write("c.txt", "new"));
    CHECK(d.restore_from_trash(*t));
    CHECK_EQ(docs.read("c.txt").value_or(""), std::string("new"));
    CHECK_EQ(docs.read("c 2.txt").value_or(""), std::string("c"));
    CHECK(!d.move_to_trash(""));
    CHECK(d.container_for("../../evil").parent_path() == d.root() / "Containers");
    const auto list = docs.list("");
    CHECK(list.size() == 3 && list[0].is_dir);

    {
        Settings s(d.library(), "s.conf");
        s.set("k", "a=b\nc");
        s.set_float("f", 0.625f);
        s.set_bool("on", true);
        CHECK(s.save_if_changed());
    }
    Settings s(d.library(), "s.conf");
    CHECK_EQ(s.get("k", ""), std::string("a=b c"));
    CHECK_EQ(s.get_float("f", 0), 0.625f);
    CHECK(s.get_bool("on", false));
    CHECK_EQ(s.get_float("missing", 3.0f), 3.0f);
}

static void test_sheet() {
    Spreadsheet s;
    auto eval = [](const std::string& f) {
        Spreadsheet t;
        t.set(0, 0, f);
        return t.display(0, 0);
    };
    CHECK_EQ(eval("=1+2*3"), std::string("7"));
    CHECK_EQ(eval("=(1+2)*3"), std::string("9"));
    CHECK_EQ(eval("=-2^2"), std::string("-4"));
    CHECK_EQ(eval("=2^3^2"), std::string("512"));
    CHECK_EQ(eval("=2^-1"), std::string("0.5"));
    CHECK_EQ(eval("=10-4-3"), std::string("3"));
    CHECK_EQ(eval("=1/0"), std::string("#DIV/0!"));
    CHECK_EQ(eval("=A1"), std::string("#CYCLE!"));
    CHECK_EQ(eval("=NOPE(1)"), std::string("#NAME?"));
    CHECK_EQ(eval("=1+"), std::string("#SYNTAX!"));
    CHECK_EQ(eval("=2 3"), std::string("#SYNTAX!"));
    CHECK_EQ(eval("=B999"), std::string("#REF!"));
    CHECK_EQ(eval("=SQRT(-1)"), std::string("#NUM!"));
    CHECK_EQ(eval("=IF(1>2,1/0,\"ok\")"), std::string("ok"));
    CHECK_EQ(eval("=ROUND(2.345,2)"), std::string("2.35"));
    CHECK_EQ(eval("nan"), std::string("nan")); // text, not a number
    CHECK_EQ(eval("=" + std::string(5000, '(')), std::string("#SYNTAX!"));
    s.set(0, 0, "2"); s.set(0, 1, "4"); s.set(0, 2, "note"); s.set(0, 3, "=SUM(A1:A3)*B1"); s.set(1, 0, "10");
    CHECK_EQ(s.display(0, 3), std::string("60"));
    s.set(1, 1, "=AVERAGE(A1:A2)");
    CHECK_EQ(s.display(1, 1), std::string("3"));
    s.set(1, 2, "=COUNT(A1:A4)");
    CHECK_EQ(s.display(1, 2), std::string("3"));
    s.set(2, 0, "=C2"); s.set(2, 1, "=C1");
    CHECK_EQ(s.display(2, 0), std::string("#CYCLE!"));
    s.set(3, 0, "say \"hi\", ok");
    Spreadsheet back;
    CHECK(back.from_csv(s.to_csv()));
    CHECK_EQ(back.to_csv(), s.to_csv());
    CHECK_EQ(back.raw(3, 0), std::string("say \"hi\", ok"));
    CHECK(!back.from_csv(std::string(30, ',') + "x")); // too wide: refused, not cut
    CHECK_EQ(back.raw(1, 0), std::string("10"));
    // A long chain of references must finish.
    Spreadsheet chain;
    chain.set(0, 0, "1");
    for (int r = 1; r < Spreadsheet::kRows; ++r) chain.set(0, r, "=A" + std::to_string(r) + "+A" + std::to_string(r));
    CHECK(chain.display(0, 60) == "1.152921505e+18");
}

static void test_sketch() {
    Sketch k;
    CHECK(k.add(SketchKind::Line, {0, 0}, {30, 40}));
    CHECK(k.add(SketchKind::Rect, {0, 0}, {10, 20}));
    CHECK(k.add(SketchKind::Circle, {100, 0}, {105, 0}));
    CHECK(!k.add(SketchKind::Line, {1, 1}, {1, 1}));
    CHECK(!k.add(SketchKind::Rect, {1, 1}, {1, 9}));
    CHECK_EQ(k.entities()[0].length(), 50.0);
    CHECK_EQ(k.entities()[1].area(), 200.0);
    CHECK(std::fabs(k.entities()[2].area() - 78.5398) < 1e-3);
    CHECK_EQ(k.pick({105.2, 0}, 1), 2);
    CHECK_EQ(k.pick({60, 60}, 1), -1);
    CHECK_EQ(k.snap({29.5, 40.3}, 1, 10).y, 40.0);
    CHECK_EQ(k.snap({52, 57}, 1, 10).x, 50.0);
    const std::string dxf = k.to_dxf();
    std::size_t lines = 0;
    for (std::size_t p = dxf.find("\nLINE\n"); p != std::string::npos; p = dxf.find("\nLINE\n", p + 1)) ++lines;
    CHECK_EQ(lines, std::size_t{5});
    CHECK(dxf.find("CIRCLE\n8\n0\n10\n100\n20\n0\n30\n0\n40\n5\n") != std::string::npos);
    CHECK(dxf.ends_with("0\nEOF\n"));
    Sketch back;
    CHECK(back.deserialize(k.serialize()));
    CHECK_EQ(back.serialize(), k.serialize());
    CHECK(!back.deserialize("BSKETCH 1\nQ 1 2 3 4\n"));
    k.move(0, 5, 5, true);
    CHECK_EQ(k.entities()[0].a.x, 5.0);
    CHECK(k.undo());
    CHECK_EQ(k.entities()[0].a.x, 0.0);
    CHECK(k.redo() && !k.redo());
}

static void test_db(const fs::path& tmp) {
    Sandbox box(tmp / "db");
    {
        DbSession db(box, "studio.sql");
        CHECK(db.execute("CREATE TABLE parts (id INT, name TEXT, mass DOUBLE);").ok);
        CHECK(db.execute("INSERT INTO parts VALUES (1, 'bolt, M4', 2.5)").ok);
        CHECK(db.execute("INSERT INTO parts VALUES (2, 'nut', 1.25)").ok);
        CHECK(!db.execute("INSERT INTO parts VALUES (2)").ok);
        CHECK(!db.execute("CREATE TABLE parts (id INT)").ok); // would drop the rows
        CHECK(!db.execute("DROP EVERYTHING").ok);
        CHECK(!db.execute("  ").ok);
        CHECK(!db.execute("INSERT INTO parts VALUES (x, 'a', 1)").ok);
        CHECK(!db.execute("SELECT").ok);
    }
    DbSession db(box, "studio.sql"); // reopened from the journal
    CHECK_EQ(db.replay_errors(), 0);
    CHECK_EQ(db.tables().size(), std::size_t{1});
    const auto r = db.execute("SELECT name, mass FROM parts WHERE mass > 2");
    CHECK(r.ok && r.rows.size() == 1);
    if (r.rows.size() == 1) CHECK_EQ(r.rows[0][0], std::string("bolt, M4"));
}

static void test_terminal(const fs::path& tmp) {
    Sandbox box(tmp / "term");
    std::string opened;
    TerminalSession t(box, {.list_windows = [] { return std::string("1 Files"); },
                            .open_app = [&](const std::string& a) { opened = a; return std::string("ok"); },
                            .close_app = {}, .lookup = {}, .fetch = {}, .version = "test"});
    auto run = [&](const std::string& c) {
        t.run(c);
        return t.lines().empty() ? std::string() : t.lines().back();
    };
    run("mkdir work");
    run("cd work");
    CHECK_EQ(t.prompt(), std::string("/work $ "));
    run("echo 'a > b' > f.txt");
    run("echo two >> f.txt");
    CHECK_EQ(box.read("work/f.txt").value_or(""), std::string("a > b\ntwo\n"));
    CHECK_EQ(run("grep two f.txt"), std::string("two"));
    CHECK(run("wc f.txt").starts_with("2 lines, 4 words"));
    run("cp f.txt g.txt");
    CHECK(run("cp f.txt g.txt").find("exists") != std::string::npos);
    run("mv g.txt /");
    CHECK(box.exists("g.txt"));
    run("cd ../../../..");
    CHECK_EQ(t.prompt(), std::string("/ $ "));
    CHECK(run("cat ../../secret.txt").find("cannot read") != std::string::npos);
    CHECK(run("rm -r /").find("refusing") != std::string::npos);
    CHECK(run("rm work").find("is a folder") != std::string::npos);
    CHECK_EQ(run("calc 2 * (3 + 4)"), std::string("14"));
    CHECK(run("echo 'oops").find("quote") != std::string::npos);
    CHECK(run("sudo reboot").find("unknown command") != std::string::npos);
    CHECK(run("echo x >").find("usage") != std::string::npos);
    run("open BDECAD Tablet");
    CHECK_EQ(opened, std::string("BDECAD Tablet"));
    CHECK_EQ(t.complete("wo").size(), std::size_t{1});
    run("rm -r work");
    CHECK(!box.exists("work"));
    run("clear");
    CHECK(t.lines().empty());
}

static void test_games() {
    BricksGame b;
    const int start = b.bricks_left();
    b.step(1);
    CHECK(b.waiting());
    b.launch();
    for (int i = 0; i < 60 * 600 && !b.over(); ++i) { // a good player clears levels
        b.set_paddle(b.ball_x() + 5.0f * std::sin(static_cast<float>(i) * 0.013f));
        if (b.waiting()) b.launch();
        b.step(1.0f / 60);
        if (!(b.ball_x() >= 0 && b.ball_x() <= BricksGame::kW && b.ball_y() >= 0)) { CHECK(false); break; }
    }
    CHECK(b.level() > 1 && b.score() > start * 10);
    CHECK_EQ(b.lives(), 3);
    b.reset();
    for (int i = 0; i < 60 * 600 && !b.over(); ++i) {
        b.set_paddle(b.ball_x() < 50 ? 92.0f : 8.0f); // always the wrong side
        if (b.waiting()) b.launch();
        b.step(0.1f);
    }
    CHECK(b.over());

    TilesGame t(1);
    t.set_for_test({2, 2, 4, 0, 2, 2, 2, 2, 4, 0, 0, 4, 0, 0, 0, 0});
    CHECK(t.slide(-1, 0));
    CHECK(t.at(0, 0) == 4 && t.at(1, 0) == 4); // 2+2 does not chain into the 4
    CHECK(t.at(0, 1) == 4 && t.at(1, 1) == 4);
    CHECK_EQ(t.at(0, 2), 8);
    CHECK_EQ(t.score(), 20);
    t.set_for_test({2, 4, 2, 4, 4, 2, 4, 2, 2, 4, 2, 4, 4, 2, 4, 2});
    CHECK(t.stuck());
    CHECK(!t.slide(0, 1));
}

static void test_dock_and_html() {
    DockLauncher d;
    CHECK_EQ(d.search_spotlight("t")[0].display_name, std::string("BriansTerminal"));
    CHECK_EQ(d.search_spotlight("cad")[0].display_name, std::string("BDECAD Tablet"));
    CHECK_EQ(d.search_spotlight("games").size(), std::size_t{1});
    CHECK(d.search_spotlight("").empty());
    CHECK(!d.register_app({"org.brianssoftware.notes", "Dup", "", false}));

    const auto h = read_html("<html><head><title>T &amp; U</title><style>p{}</style><script>if(a<b){}</script></head>"
                             "<body><!-- <p>no</p> --><h1>Big</h1><p>One\n  two <a class=x href='/go?a=1&amp;b=2'>link</a>, 3 < 4 &#233;</p><ul><li>x</ul></body>");
    CHECK_EQ(h.title, std::string("T & U"));
    CHECK_EQ(h.runs.size(), std::size_t{5});
    if (h.runs.size() == 5) {
        CHECK(h.runs[0].style == HtmlRun::Heading && h.runs[0].text == "Big");
        CHECK_EQ(h.runs[1].text, std::string("One two"));
        CHECK_EQ(h.runs[2].href, std::string("/go?a=1&b=2"));
        CHECK_EQ(h.runs[3].text, std::string(", 3 < 4 \xC3\xA9"));
        CHECK(h.runs[4].style == HtmlRun::Bullet);
    }
    for (const char* bad : {"<", "<a", "<a href=", "<!--", "<script>", "&", "&#xFFFFFFFFF;", "</"}) read_html(bad);
}

static void test_calculator() {
    auto run = [](const char* keys) {
        CalculatorCore c;
        for (const char* k = keys; *k; ++k) c.press(*k);
        return c.display();
    };
    CHECK_EQ(run("12+7="), std::string("19"));
    CHECK_EQ(run("0.1+0.2="), std::string("0.3"));
    CHECK_EQ(run("2+3*4="), std::string("14"));
    CHECK_EQ(run("9-3-2="), std::string("4"));
    CHECK_EQ(run("5/0="), std::string("Error"));
    CHECK_EQ(run("5/0=7"), std::string("7"));
    CHECK_EQ(run("2+3=="), std::string("8"));
    CHECK_EQ(run("2+*3="), std::string("6"));
    CHECK_EQ(run("200%"), std::string("2"));
    CHECK_EQ(run("5n"), std::string("-5"));
    CHECK_EQ(run("1..5"), std::string("1.5"));
    CHECK_EQ(run("123\b"), std::string("12"));
    CHECK_EQ(run("1+2C"), std::string("0"));
    CHECK_EQ(run("007"), std::string("7"));
}

int main() {
    const fs::path tmp = temp_dir();
    test_stage();
    test_stylus();
    test_gestures();
    test_storage(tmp);
    test_sheet();
    test_sketch();
    test_db(tmp);
    test_terminal(tmp);
    test_games();
    test_dock_and_html();
    test_calculator();
    fs::remove_all(tmp);
    return finish("core_test");
}
