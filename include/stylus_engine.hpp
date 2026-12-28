#pragma once
#include "ipados_core.hpp"
#include <cstddef>
#include <vector>

namespace brians::ipados {

struct InkPoint {
    float x;
    float y;
    float pressure;
    float tilt_altitude;
    uint64_t timestamp_us;
    bool predicted;
};

struct InkStroke {
    uint64_t stroke_id;
    uint32_t rgba_color;
    float base_width;
    std::vector<InkPoint> points;
};

class StylusEngine {
public:
    void set_palm_rejection(bool enabled) { palm_rejection_ = enabled; }
    [[nodiscard]] bool should_accept_input(const GestureEvent& ev) const;

    void begin_stroke(float x, float y, float pressure, float altitude, uint64_t ts_us);
    void append_sample(float x, float y, float pressure, float altitude, uint64_t ts_us);
    void end_stroke();

    [[nodiscard]] std::size_t stroke_count() const { return completed_strokes_.size(); }

private:
    bool palm_rejection_ = true;
    bool active_ = false;
    uint64_t next_stroke_id_ = 1;
    InkStroke current_stroke_{};
    std::vector<InkStroke> completed_strokes_;
};

} // namespace brians::ipados
