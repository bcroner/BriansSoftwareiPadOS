#pragma once
#include <cstdint>
#include <map>
#include <optional>

namespace brians::ipados {

enum class ShellGesture {
    Home,          // one finger up from the bottom edge
    AppSwitcher,   // three or more fingers up
    NextApp,       // three or more fingers left
    PreviousApp,   // three or more fingers right
    ControlCenter, // one finger down from the top right corner
    Spotlight,     // one finger down from the top, elsewhere
    Undo,          // two-finger tap
    Redo           // three-finger tap
};

// Turns raw touch contacts into shell gestures. Coordinates run 0..1 across the screen.
class GestureRecognizer {
public:
    void finger_down(int64_t id, float x, float y, uint64_t t_us);
    void finger_move(int64_t id, float x, float y);
    // Returns a gesture when the last finger lifts and the contact matched one.
    std::optional<ShellGesture> finger_up(int64_t id, float x, float y, uint64_t t_us);
    void cancel();

    [[nodiscard]] int fingers() const { return static_cast<int>(live_.size()); }
    // Two or more fingers mean a gesture, so ink and taps should stand down.
    [[nodiscard]] bool multi_touch() const { return !live_.empty() && max_fingers_ >= 2; }

private:
    struct Contact { float x0, y0, x, y; };
    std::map<int64_t, Contact> live_;
    int max_fingers_ = 0;
    uint64_t start_us_ = 0;
    float sum_dx_ = 0, sum_dy_ = 0, max_travel_ = 0;
    float first_x_ = 0, first_y_ = 0;
    int lifted_ = 0;
};

} // namespace brians::ipados
