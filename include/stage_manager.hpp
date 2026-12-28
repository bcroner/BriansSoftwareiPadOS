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

class StageManager {
public:
    explicit StageManager(float screen_w, float screen_h);

    uint64_t open_window(const std::string& bundle_id, const std::string& title, WindowMode mode = WindowMode::StageFloating);
    void close_window(uint64_t window_id);
    void focus_window(uint64_t window_id);
    void set_window_mode(uint64_t window_id, WindowMode mode);
    void set_split_ratio(float ratio);
    void toggle_stage_strip(bool enabled);
    void recalculate_layout();

    [[nodiscard]] float split_ratio() const { return split_ratio_; }
    [[nodiscard]] std::vector<TabletWindow>& windows_mut() { return windows_; }
    [[nodiscard]] const std::vector<TabletWindow>& windows() const { return windows_; }
    [[nodiscard]] bool stage_strip_visible() const { return stage_strip_enabled_; }

private:
    float screen_w_;
    float screen_h_;
    float split_ratio_ = 0.50f;
    bool stage_strip_enabled_ = true;
    uint64_t next_id_ = 1;
    std::vector<TabletWindow> windows_;
};

} // namespace brians::ipados
