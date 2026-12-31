#include "stage_manager.hpp"
#include <algorithm>
#include <vector>
#include <string>

namespace brians::ipados {

namespace {
bool is_space_mode(WindowMode m) {
    return m == WindowMode::FullScreen || m == WindowMode::SplitViewLeft || m == WindowMode::SplitViewRight;
}
int layer(WindowMode m) {
    if (is_space_mode(m)) return 0;
    return m == WindowMode::StageFloating ? 1 : 2;
}
constexpr WindowMode kAllModes[] = {WindowMode::FullScreen, WindowMode::SplitViewLeft, WindowMode::SplitViewRight,
                                    WindowMode::SlideOver, WindowMode::StageFloating};
} // namespace

const char* window_mode_name(WindowMode mode) {
    switch (mode) {
        case WindowMode::FullScreen: return "full";
        case WindowMode::SplitViewLeft: return "split-left";
        case WindowMode::SplitViewRight: return "split-right";
        case WindowMode::SlideOver: return "slide-over";
        case WindowMode::StageFloating: return "stage";
    }
    return "stage";
}

bool window_mode_from_name(const std::string& name, WindowMode& out) {
    for (WindowMode m : kAllModes) {
        if (name == window_mode_name(m)) {
            out = m;
            return true;
        }
    }
    return false;
}

StageManager::StageManager(float screen_w, float screen_h)
    : screen_w_(screen_w), screen_h_(screen_h) {}

const TabletWindow* StageManager::find(uint64_t window_id) const {
    for (const auto& w : windows_) {
        if (w.window_id == window_id) return &w;
    }
    return nullptr;
}

TabletWindow* StageManager::find_mut(uint64_t window_id) {
    return const_cast<TabletWindow*>(find(window_id));
}

const TabletWindow* StageManager::find_app(const std::string& bundle_id) const {
    for (const auto& w : windows_) {
        if (w.app_bundle_id == bundle_id) return &w;
    }
    return nullptr;
}

const TabletWindow* StageManager::focused_window() const {
    for (const auto& w : windows_) {
        if (w.focused && !w.minimized_to_strip) return &w;
    }
    return nullptr;
}

TabletWindow* StageManager::visible_in(WindowMode mode, uint64_t except_id) {
    for (auto& w : windows_) {
        if (w.mode == mode && !w.minimized_to_strip && w.window_id != except_id) return &w;
    }
    return nullptr;
}

int StageManager::top_z() const {
    int z = 0;
    for (const auto& w : windows_) z = std::max(z, w.z_index);
    return z;
}

bool StageManager::stage_strip_visible() const {
    return stage_strip_enabled_ && std::any_of(windows_.begin(), windows_.end(),
                                               [](const TabletWindow& w) { return w.minimized_to_strip; });
}

bool StageManager::split_active() const {
    auto* self = const_cast<StageManager*>(this);
    return self->visible_in(WindowMode::SplitViewLeft, 0) && self->visible_in(WindowMode::SplitViewRight, 0);
}

float StageManager::divider_x() const {
    const float left = content_left();
    return left + (screen_w_ - left) * split_ratio_;
}

std::vector<uint64_t> StageManager::draw_order() const {
    std::vector<const TabletWindow*> vis;
    for (const auto& w : windows_) {
        if (!w.minimized_to_strip) vis.push_back(&w);
    }
    std::sort(vis.begin(), vis.end(), [](const TabletWindow* a, const TabletWindow* b) {
        if (layer(a->mode) != layer(b->mode)) return layer(a->mode) < layer(b->mode);
        return a->z_index < b->z_index;
    });
    std::vector<uint64_t> ids;
    for (const auto* w : vis) ids.push_back(w->window_id);
    return ids;
}

// Makes room for a visible window in its mode's slot.
void StageManager::claim_slot(TabletWindow& win) {
    const uint64_t id = win.window_id;
    auto evict = [&](WindowMode mode) {
        if (TabletWindow* other = visible_in(mode, id)) other->minimized_to_strip = true;
    };
    switch (win.mode) {
        case WindowMode::FullScreen:
            evict(WindowMode::FullScreen);
            evict(WindowMode::SplitViewLeft);
            evict(WindowMode::SplitViewRight);
            break;
        case WindowMode::SplitViewLeft:
        case WindowMode::SplitViewRight: {
            const WindowMode opposite = win.mode == WindowMode::SplitViewLeft ? WindowMode::SplitViewRight
                                                                             : WindowMode::SplitViewLeft;
            evict(win.mode);
            // A full-screen app moves over to share the space.
            if (TabletWindow* full = visible_in(WindowMode::FullScreen, id)) {
                if (visible_in(opposite, id)) full->minimized_to_strip = true;
                else full->mode = opposite;
            }
            break;
        }
        case WindowMode::SlideOver:
            evict(WindowMode::SlideOver);
            break;
        case WindowMode::StageFloating:
            break;
    }
}

// A lone split half would leave a hole, so it takes the whole space.
void StageManager::heal_split() {
    TabletWindow* l = visible_in(WindowMode::SplitViewLeft, 0);
    TabletWindow* r = visible_in(WindowMode::SplitViewRight, 0);
    if (l && !r) l->mode = WindowMode::FullScreen;
    if (r && !l) r->mode = WindowMode::FullScreen;
}

void StageManager::focus_topmost() {
    for (auto& w : windows_) w.focused = false;
    const auto order = draw_order();
    if (!order.empty()) find_mut(order.back())->focused = true;
}

uint64_t StageManager::open_window(const std::string& bundle_id, const std::string& title, WindowMode mode) {
    int floating = 0;
    for (auto& w : windows_) {
        w.focused = false;
        if (w.mode == WindowMode::StageFloating) ++floating;
    }
    const float cascade = static_cast<float>(floating % 6) * 34.0f;
    windows_.push_back(TabletWindow{
        .window_id = next_id_++,
        .app_bundle_id = bundle_id,
        .title = title,
        .mode = mode,
        .x = 180.0f + cascade,
        .y = 64.0f + cascade,
        .width = screen_w_ * 0.60f,
        .height = screen_h_ * 0.66f,
        .z_index = top_z() + 1,
        .focused = true,
        .minimized_to_strip = false
    });
    const uint64_t id = windows_.back().window_id;
    claim_slot(windows_.back());
    // Opening half a split with nothing to pair with is allowed: the caller may
    // be about to open the other half. The layout heals on close or minimize.
    recalculate_layout();
    return id;
}

void StageManager::close_window(uint64_t window_id) {
    const auto before = windows_.size();
    windows_.erase(
        std::remove_if(windows_.begin(), windows_.end(),
                       [window_id](const TabletWindow& w) { return w.window_id == window_id; }),
        windows_.end());
    if (windows_.size() == before) return;
    heal_split();
    focus_topmost();
    recalculate_layout();
}

void StageManager::focus_window(uint64_t window_id) {
    TabletWindow* win = find_mut(window_id);
    if (!win) return;
    if (win->minimized_to_strip) {
        win->minimized_to_strip = false;
        // A half whose partner has gone comes back full screen.
        if (win->mode == WindowMode::SplitViewLeft && !visible_in(WindowMode::SplitViewRight, window_id)) win->mode = WindowMode::FullScreen;
        if (win->mode == WindowMode::SplitViewRight && !visible_in(WindowMode::SplitViewLeft, window_id)) win->mode = WindowMode::FullScreen;
        claim_slot(*win);
    }
    const int z = top_z();
    for (auto& w : windows_) w.focused = false;
    win->focused = true;
    if (win->z_index != z) win->z_index = z + 1;
    recalculate_layout();
}

void StageManager::minimize_window(uint64_t window_id) {
    TabletWindow* win = find_mut(window_id);
    if (!win || win->minimized_to_strip) return;
    win->minimized_to_strip = true;
    heal_split();
    focus_topmost();
    recalculate_layout();
}

void StageManager::minimize_all() {
    for (auto& w : windows_) {
        w.minimized_to_strip = true;
        w.focused = false;
    }
    recalculate_layout();
}

void StageManager::set_window_mode(uint64_t window_id, WindowMode mode) {
    TabletWindow* win = find_mut(window_id);
    if (!win) return;
    if (win->mode != mode && (win->mode == WindowMode::FullScreen || win->mode == WindowMode::SplitViewLeft ||
                              win->mode == WindowMode::SplitViewRight || win->mode == WindowMode::SlideOver) &&
        mode == WindowMode::StageFloating) {
        win->x = content_left() + 60.0f;
        win->y = kTopBar + 40.0f;
        win->width = screen_w_ * 0.60f;
        win->height = screen_h_ * 0.66f;
    }
    win->mode = mode;
    win->minimized_to_strip = false;
    claim_slot(*win);
    heal_split();
    focus_window(window_id);
}

void StageManager::set_split_ratio(float ratio) {
    split_ratio_ = std::clamp(ratio, 0.25f, 0.75f);
    recalculate_layout();
}

void StageManager::toggle_stage_strip(bool enabled) {
    stage_strip_enabled_ = enabled;
    recalculate_layout();
}

void StageManager::resize_screen(float screen_w, float screen_h) {
    if (screen_w == screen_w_ && screen_h == screen_h_) return;
    screen_w_ = screen_w;
    screen_h_ = screen_h;
    recalculate_layout();
}

void StageManager::move_floating(uint64_t window_id, float dx, float dy) {
    TabletWindow* win = find_mut(window_id);
    if (!win || win->mode != WindowMode::StageFloating) return;
    win->x += dx;
    win->y += dy;
    recalculate_layout();
}

void StageManager::resize_floating(uint64_t window_id, float width, float height) {
    TabletWindow* win = find_mut(window_id);
    if (!win || win->mode != WindowMode::StageFloating) return;
    win->width = width;
    win->height = height;
    recalculate_layout();
}

void StageManager::cycle_focus(int direction) {
    if (windows_.empty() || direction == 0) return;
    const auto n = static_cast<int>(windows_.size());
    int cur = -1;
    for (int i = 0; i < n; ++i) {
        if (windows_[static_cast<size_t>(i)].focused) cur = i;
    }
    int next = cur < 0 ? (direction > 0 ? 0 : n - 1) : ((cur + (direction > 0 ? 1 : -1)) % n + n) % n;
    focus_window(windows_[static_cast<size_t>(next)].window_id);
}

void StageManager::recalculate_layout() {
    const float left = content_left();
    const float usable_w = screen_w_ - left;
    const float usable_h = screen_h_ - kTopBar - kDockReserve;
    const float split_x = left + usable_w * split_ratio_;

    for (auto& w : windows_) {
        switch (w.mode) {
            case WindowMode::FullScreen:
                w.x = left;
                w.y = kTopBar;
                w.width = usable_w;
                w.height = usable_h;
                break;
            case WindowMode::SplitViewLeft:
                w.x = left;
                w.y = kTopBar;
                w.width = split_x - left - kDividerGap * 0.5f;
                w.height = usable_h;
                break;
            case WindowMode::SplitViewRight:
                w.x = split_x + kDividerGap * 0.5f;
                w.y = kTopBar;
                w.width = screen_w_ - w.x;
                w.height = usable_h;
                break;
            case WindowMode::SlideOver:
                w.width = std::min(380.0f, usable_w - 24.0f);
                w.height = usable_h - 28.0f;
                w.x = screen_w_ - w.width - 20.0f;
                w.y = kTopBar + 14.0f;
                break;
            case WindowMode::StageFloating: {
                const float max_w = std::max(kMinWindowW, usable_w - 24.0f);
                const float max_h = std::max(kMinWindowH, usable_h - 12.0f);
                w.width = std::clamp(w.width, kMinWindowW, max_w);
                w.height = std::clamp(w.height, kMinWindowH, max_h);
                const float min_x = left + 8.0f;
                const float min_y = kTopBar + 6.0f;
                w.x = std::clamp(w.x, min_x, std::max(min_x, screen_w_ - w.width - 8.0f));
                w.y = std::clamp(w.y, min_y, std::max(min_y, kTopBar + usable_h - w.height));
                break;
            }
        }
    }
}

} // namespace brians::ipados
