#pragma once
#include "ipados_core.hpp"
#include <cstddef>
#include <optional>
#include <string>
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

enum class InkTool { Pen, Highlighter };

struct InkStroke {
    uint64_t stroke_id = 0;
    uint32_t rgba_color = 0x1E293BFF;
    float base_width = 3.0f;
    InkTool tool = InkTool::Pen;
    std::vector<InkPoint> points;
};

class StylusEngine {
public:
    // A resting palm often lifts a moment after the pen does.
    static constexpr uint64_t kPalmHoldUs = 400'000;

    void set_palm_rejection(bool enabled) { palm_rejection_ = enabled; }
    [[nodiscard]] bool palm_rejection() const { return palm_rejection_; }
    void set_stylus_only(bool enabled) { stylus_only_ = enabled; }
    [[nodiscard]] bool stylus_only() const { return stylus_only_; }
    [[nodiscard]] bool is_drawing() const { return active_; }
    // now_us = 0 skips the after-lift hold and checks only the live stroke.
    [[nodiscard]] bool should_accept_input(const GestureEvent& ev, uint64_t now_us = 0) const;

    void set_tool(InkTool tool, float base_width) { tool_ = tool; base_width_ = base_width; }
    void begin_stroke(float x, float y, float pressure, float altitude, uint64_t ts_us, uint32_t rgba = 0x1E293BFF,
                      InputSource source = InputSource::ActiveStylus);
    void append_sample(float x, float y, float pressure, float altitude, uint64_t ts_us);
    void end_stroke();
    void cancel_stroke();
    void clear_strokes();
    // Removes whole strokes that pass within radius. A drag of the eraser is one undo step.
    int erase_at(float x, float y, float radius);
    void end_erase() { erasing_ = false; }

    bool undo();
    bool redo();
    [[nodiscard]] bool can_undo() const { return !undo_.empty(); }
    [[nodiscard]] bool can_redo() const { return !redo_.empty(); }

    // Where the tip will be after horizon_us, from the last few samples. Display only; never stored.
    [[nodiscard]] std::optional<InkPoint> predict(uint64_t horizon_us) const;
    // Drawn width at a point: grows with pressure, and widens as the pen is laid over.
    [[nodiscard]] static float width_at(const InkStroke& stroke, const InkPoint& point);

    [[nodiscard]] std::string serialize() const;
    bool deserialize(const std::string& text);
    [[nodiscard]] std::string to_svg() const;
    // Bumped on every change to the finished ink, so callers know when to save.
    [[nodiscard]] uint64_t revision() const { return revision_; }

    [[nodiscard]] const InkStroke& current_stroke() const { return current_stroke_; }
    [[nodiscard]] const std::vector<InkStroke>& strokes() const { return completed_strokes_; }
    [[nodiscard]] std::size_t stroke_count() const { return completed_strokes_.size(); }

private:
    void checkpoint();

    bool palm_rejection_ = true;
    bool stylus_only_ = false;
    bool active_ = false;
    bool erasing_ = false;
    InkTool tool_ = InkTool::Pen;
    float base_width_ = 3.0f;
    uint64_t next_stroke_id_ = 1;
    uint64_t last_stylus_us_ = 0;
    InputSource stroke_source_ = InputSource::ActiveStylus;
    uint64_t revision_ = 0;
    InkStroke current_stroke_{};
    std::vector<InkStroke> completed_strokes_;
    std::vector<std::vector<InkStroke>> undo_;
    std::vector<std::vector<InkStroke>> redo_;
};

} // namespace brians::ipados
