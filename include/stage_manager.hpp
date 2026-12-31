#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace brians::ipados {

enum class WindowMode {
    FullScreen,
    SplitViewLeft,
    SplitViewRight,
    SlideOver,
    StageFloating
};

const char* window_mode_name(WindowMode mode);
bool window_mode_from_name(const std::string& name, WindowMode& out);

struct TabletWindow {
    uint64_t window_id;
    std::string app_bundle_id;
    std::string title;
    WindowMode mode;
    float x, y, width, height;
    int z_index;
    bool focused;
    bool minimized_to_strip;
};

// Owns window placement and stacking. Rules:
//  - Full Screen and Split View share one "space": at most one window per slot.
//    A window that loses its slot goes to the Stage Strip; it is never closed.
//  - At most one Slide Over panel. Any number of floating Stage windows.
//  - When one half of a Split View leaves, the other half becomes Full Screen.
class StageManager {
public:
    static constexpr float kTopBar = 34.0f;
    static constexpr float kDockReserve = 96.0f;
    static constexpr float kStripWidth = 148.0f;
    static constexpr float kDividerGap = 8.0f;
    static constexpr float kMinWindowW = 320.0f;
    static constexpr float kMinWindowH = 240.0f;

    explicit StageManager(float screen_w, float screen_h);

    uint64_t open_window(const std::string& bundle_id, const std::string& title, WindowMode mode = WindowMode::StageFloating);
    void close_window(uint64_t window_id);
    void focus_window(uint64_t window_id);
    void minimize_window(uint64_t window_id);
    void minimize_all();
    void set_window_mode(uint64_t window_id, WindowMode mode);
    void set_split_ratio(float ratio);
    void toggle_stage_strip(bool enabled);
    void resize_screen(float screen_w, float screen_h);
    void move_floating(uint64_t window_id, float dx, float dy);
    void resize_floating(uint64_t window_id, float width, float height);
    void cycle_focus(int direction);
    void recalculate_layout();

    [[nodiscard]] float split_ratio() const { return split_ratio_; }
    [[nodiscard]] float screen_width() const { return screen_w_; }
    [[nodiscard]] float screen_height() const { return screen_h_; }
    [[nodiscard]] const std::vector<TabletWindow>& windows() const { return windows_; }
    [[nodiscard]] const TabletWindow* find(uint64_t window_id) const;
    [[nodiscard]] const TabletWindow* find_app(const std::string& bundle_id) const;
    [[nodiscard]] const TabletWindow* focused_window() const;
    // Visible windows from back to front.
    [[nodiscard]] std::vector<uint64_t> draw_order() const;
    [[nodiscard]] bool stage_strip_enabled() const { return stage_strip_enabled_; }
    [[nodiscard]] bool stage_strip_visible() const;
    [[nodiscard]] bool split_active() const;
    // Left edge of the area apps may use (moves right when the strip shows).
    [[nodiscard]] float content_left() const { return stage_strip_visible() ? kStripWidth : 0.0f; }
    [[nodiscard]] float divider_x() const;

private:
    TabletWindow* find_mut(uint64_t window_id);
    TabletWindow* visible_in(WindowMode mode, uint64_t except_id);
    void claim_slot(TabletWindow& win);
    void heal_split();
    void focus_topmost();
    int top_z() const;

    float screen_w_;
    float screen_h_;
    float split_ratio_ = 0.50f;
    bool stage_strip_enabled_ = true;
    uint64_t next_id_ = 1;
    std::vector<TabletWindow> windows_;
};

} // namespace brians::ipados
