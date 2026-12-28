#include "stage_manager.hpp"
#include <algorithm>

namespace brians::ipados {

StageManager::StageManager(float screen_w, float screen_h)
    : screen_w_(screen_w), screen_h_(screen_h) {}

uint64_t StageManager::open_window(const std::string& bundle_id, const std::string& title, WindowMode mode) {
    TabletWindow win{
        .window_id = next_id_++,
        .app_bundle_id = bundle_id,
        .title = title,
        .mode = mode,
        .x = 180.0f,
        .y = 64.0f,
        .width = screen_w_ * 0.70f,
        .height = screen_h_ * 0.76f,
        .z_index = static_cast<int>(windows_.size() + 1),
        .focused = true,
        .minimized_to_strip = false
    };

    for (auto& w : windows_) {
        w.focused = false;
    }
    windows_.push_back(std::move(win));
    recalculate_layout();
    return windows_.back().window_id;
}

void StageManager::close_window(uint64_t window_id) {
    windows_.erase(
        std::remove_if(windows_.begin(), windows_.end(),
                       [window_id](const TabletWindow& w) { return w.window_id == window_id; }),
        windows_.end());
}

void StageManager::focus_window(uint64_t window_id) {
    int max_z = 0;
    for (const auto& w : windows_) {
        max_z = std::max(max_z, w.z_index);
    }
    for (auto& w : windows_) {
        if (w.window_id == window_id) {
            w.focused = true;
            w.minimized_to_strip = false;
            w.z_index = max_z + 1;
        } else {
            w.focused = false;
        }
    }
}

void StageManager::set_window_mode(uint64_t window_id, WindowMode mode) {
    for (auto& w : windows_) {
        if (w.window_id == window_id) {
            w.mode = mode;
            w.minimized_to_strip = false;
            break;
        }
    }
    recalculate_layout();
}

void StageManager::set_split_ratio(float ratio) {
    split_ratio_ = std::clamp(ratio, 0.25f, 0.75f);
    recalculate_layout();
}

void StageManager::toggle_stage_strip(bool enabled) {
    stage_strip_enabled_ = enabled;
    recalculate_layout();
}

void StageManager::recalculate_layout() {
    const float dock_reserve = 96.0f;
    const float top_bar = 34.0f;
    const float strip_offset = stage_strip_enabled_ ? 148.0f : 0.0f;
    const float usable_h = screen_h_ - top_bar - dock_reserve;
    const float divider_gap = 8.0f;

    for (auto& w : windows_) {
        switch (w.mode) {
            case WindowMode::FullScreen:
                w.x = 0.0f;
                w.y = top_bar;
                w.width = screen_w_;
                w.height = usable_h;
                break;
            case WindowMode::SplitViewLeft:
                w.x = 0.0f;
                w.y = top_bar;
                w.width = (screen_w_ * split_ratio_) - (divider_gap * 0.5f);
                w.height = usable_h;
                break;
            case WindowMode::SplitViewRight:
                w.x = (screen_w_ * split_ratio_) + (divider_gap * 0.5f);
                w.y = top_bar;
                w.width = (screen_w_ * (1.0f - split_ratio_)) - (divider_gap * 0.5f);
                w.height = usable_h;
                break;
            case WindowMode::SlideOver:
                w.width = 360.0f;
                w.height = usable_h - 28.0f;
                w.x = screen_w_ - w.width - 20.0f;
                w.y = top_bar + 14.0f;
                break;
            case WindowMode::StageFloating:
                w.x = std::max(w.x, strip_offset + 16.0f);
                w.y = std::max(w.y, top_bar + 16.0f);
                break;
        }
    }
}

} // namespace brians::ipados
