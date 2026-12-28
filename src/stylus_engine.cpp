#include "stylus_engine.hpp"
#include <utility>

namespace brians::ipados {

bool StylusEngine::should_accept_input(const GestureEvent& ev) const {
    if (ev.source == InputSource::ActiveStylus) {
        return true;
    }
    if (palm_rejection_ && active_ && ev.source == InputSource::TouchFinger) {
        return false;
    }
    return true;
}

void StylusEngine::begin_stroke(float x, float y, float pressure, float altitude, uint64_t ts_us, uint32_t rgba) {
    active_ = true;
    current_stroke_ = InkStroke{
        .stroke_id = next_stroke_id_++,
        .rgba_color = rgba,
        .base_width = 3.0f,
        .points = {}
    };
    append_sample(x, y, pressure, altitude, ts_us);
}

void StylusEngine::append_sample(float x, float y, float pressure, float altitude, uint64_t ts_us) {
    if (!active_) return;
    current_stroke_.points.push_back(InkPoint{
        .x = x,
        .y = y,
        .pressure = pressure,
        .tilt_altitude = altitude,
        .timestamp_us = ts_us,
        .predicted = false
    });
}

void StylusEngine::end_stroke() {
    if (!active_) return;
    completed_strokes_.push_back(std::move(current_stroke_));
    active_ = false;
}

void StylusEngine::clear_strokes() {
    completed_strokes_.clear();
    current_stroke_.points.clear();
    active_ = false;
}

} // namespace brians::ipados
