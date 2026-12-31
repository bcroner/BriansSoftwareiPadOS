#include "gesture_recognizer.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace brians::ipados {

namespace {
constexpr float kEdge = 0.035f;
constexpr float kSwipe = 0.10f;
constexpr float kTapSlop = 0.02f;
constexpr uint64_t kTapUs = 300'000;
} // namespace

void GestureRecognizer::cancel() {
    live_.clear();
    max_fingers_ = 0;
    lifted_ = 0;
    sum_dx_ = sum_dy_ = max_travel_ = 0;
}

void GestureRecognizer::finger_down(int64_t id, float x, float y, uint64_t t_us) {
    if (live_.empty()) {
        cancel();
        start_us_ = t_us;
        first_x_ = x;
        first_y_ = y;
    }
    live_[id] = Contact{x, y, x, y};
    max_fingers_ = std::max(max_fingers_, fingers());
}

void GestureRecognizer::finger_move(int64_t id, float x, float y) {
    auto it = live_.find(id);
    if (it == live_.end()) return;
    it->second.x = x;
    it->second.y = y;
    max_travel_ = std::max(max_travel_, std::hypot(x - it->second.x0, y - it->second.y0));
}

std::optional<ShellGesture> GestureRecognizer::finger_up(int64_t id, float x, float y, uint64_t t_us) {
    auto it = live_.find(id);
    if (it == live_.end()) return std::nullopt;
    finger_move(id, x, y);
    sum_dx_ += it->second.x - it->second.x0;
    sum_dy_ += it->second.y - it->second.y0;
    ++lifted_;
    live_.erase(it);
    if (!live_.empty()) return std::nullopt;

    const int n = max_fingers_;
    const float dx = sum_dx_ / static_cast<float>(lifted_);
    const float dy = sum_dy_ / static_cast<float>(lifted_);
    const bool tap = max_travel_ < kTapSlop && t_us - start_us_ < kTapUs;
    const float fx = first_x_, fy = first_y_;
    cancel();

    if (n == 1) {
        if (fy > 1.0f - kEdge && dy < -kSwipe && std::fabs(dy) > std::fabs(dx)) return ShellGesture::Home;
        if (fy < kEdge && dy > kSwipe && dy > std::fabs(dx)) return fx > 0.75f ? ShellGesture::ControlCenter : ShellGesture::Spotlight;
        return std::nullopt;
    }
    if (n == 2) return tap ? std::optional(ShellGesture::Undo) : std::nullopt;
    if (tap) return n == 3 ? std::optional(ShellGesture::Redo) : std::nullopt;
    if (dy < -kSwipe && std::fabs(dy) > std::fabs(dx)) return ShellGesture::AppSwitcher;
    if (std::fabs(dx) > kSwipe && std::fabs(dx) > std::fabs(dy)) return dx < 0 ? ShellGesture::NextApp : ShellGesture::PreviousApp;
    return std::nullopt;
}

} // namespace brians::ipados
