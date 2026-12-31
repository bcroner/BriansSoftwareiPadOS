#include "stylus_engine.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>
#include <utility>
#include <optional>
#include <vector>
#include <string>

namespace brians::ipados {

namespace {
constexpr std::size_t kUndoLimit = 60;

float segment_distance(float px, float py, const InkPoint& a, const InkPoint& b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len2 = dx * dx + dy * dy;
    float t = len2 > 0.0f ? ((px - a.x) * dx + (py - a.y) * dy) / len2 : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    return std::hypot(px - (a.x + t * dx), py - (a.y + t * dy));
}
} // namespace

bool StylusEngine::should_accept_input(const GestureEvent& ev, uint64_t now_us) const {
    if (ev.source != InputSource::TouchFinger) return true;
    if (stylus_only_) return false;
    if (!palm_rejection_) return true;
    if (active_) return stroke_source_ == InputSource::TouchFinger; // a finger may finish its own stroke
    if (now_us != 0 && last_stylus_us_ != 0 && now_us >= last_stylus_us_ && now_us - last_stylus_us_ < kPalmHoldUs) return false;
    return true;
}

void StylusEngine::checkpoint() {
    undo_.push_back(completed_strokes_);
    if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
    redo_.clear();
    ++revision_;
}

void StylusEngine::begin_stroke(float x, float y, float pressure, float altitude, uint64_t ts_us, uint32_t rgba, InputSource source) {
    if (active_) end_stroke();
    active_ = true;
    stroke_source_ = source;
    current_stroke_ = InkStroke{
        .stroke_id = next_stroke_id_++,
        .rgba_color = rgba,
        .base_width = base_width_,
        .tool = tool_,
        .points = {}
    };
    append_sample(x, y, pressure, altitude, ts_us);
}

void StylusEngine::append_sample(float x, float y, float pressure, float altitude, uint64_t ts_us) {
    if (!active_) return;
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    if (stroke_source_ == InputSource::ActiveStylus) last_stylus_us_ = ts_us;
    pressure = std::clamp(pressure, 0.0f, 1.0f);
    if (!current_stroke_.points.empty()) {
        const InkPoint& last = current_stroke_.points.back();
        // A pen held still adds no information; drop repeats so strokes stay small.
        if (std::hypot(x - last.x, y - last.y) < 0.35f) return;
    }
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
    active_ = false;
    if (current_stroke_.points.empty()) return;
    checkpoint();
    completed_strokes_.push_back(std::move(current_stroke_));
    current_stroke_ = {};
}

void StylusEngine::cancel_stroke() {
    active_ = false;
    current_stroke_ = {};
}

void StylusEngine::clear_strokes() {
    cancel_stroke();
    if (completed_strokes_.empty()) return;
    checkpoint();
    completed_strokes_.clear();
}

int StylusEngine::erase_at(float x, float y, float radius) {
    auto hit = [&](const InkStroke& s) {
        const float reach = radius + s.base_width * 0.5f;
        if (s.points.size() == 1) return std::hypot(x - s.points[0].x, y - s.points[0].y) <= reach;
        for (std::size_t i = 1; i < s.points.size(); ++i) {
            if (segment_distance(x, y, s.points[i - 1], s.points[i]) <= reach) return true;
        }
        return false;
    };
    const auto n = std::count_if(completed_strokes_.begin(), completed_strokes_.end(), hit);
    if (n == 0) return 0;
    if (!erasing_) {
        checkpoint();
        erasing_ = true;
    }
    completed_strokes_.erase(std::remove_if(completed_strokes_.begin(), completed_strokes_.end(), hit), completed_strokes_.end());
    ++revision_;
    return static_cast<int>(n);
}

bool StylusEngine::undo() {
    if (undo_.empty()) return false;
    cancel_stroke();
    erasing_ = false;
    redo_.push_back(std::move(completed_strokes_));
    completed_strokes_ = std::move(undo_.back());
    undo_.pop_back();
    ++revision_;
    return true;
}

bool StylusEngine::redo() {
    if (redo_.empty()) return false;
    cancel_stroke();
    undo_.push_back(std::move(completed_strokes_));
    completed_strokes_ = std::move(redo_.back());
    redo_.pop_back();
    ++revision_;
    return true;
}

std::optional<InkPoint> StylusEngine::predict(uint64_t horizon_us) const {
    const auto& p = current_stroke_.points;
    if (!active_ || p.size() < 3) return std::nullopt;
    const InkPoint& a = p[p.size() - 3];
    const InkPoint& b = p.back();
    if (b.timestamp_us <= a.timestamp_us) return std::nullopt;
    const float k = static_cast<float>(horizon_us) / static_cast<float>(b.timestamp_us - a.timestamp_us);
    float dx = (b.x - a.x) * k, dy = (b.y - a.y) * k;
    // Never lead the tip by more than 24 px: overshoot looks worse than lag.
    const float len = std::hypot(dx, dy);
    if (len > 24.0f) {
        dx *= 24.0f / len;
        dy *= 24.0f / len;
    }
    InkPoint out = b;
    out.x += dx;
    out.y += dy;
    out.timestamp_us += horizon_us;
    out.predicted = true;
    return out;
}

float StylusEngine::width_at(const InkStroke& stroke, const InkPoint& point) {
    if (stroke.tool == InkTool::Highlighter) return stroke.base_width * 5.0f;
    const float upright = std::clamp(point.tilt_altitude / 1.5708f, 0.0f, 1.0f);
    const float shading = 1.0f + (1.0f - upright) * 1.6f;
    return stroke.base_width * (0.35f + point.pressure * 1.1f) * shading;
}

std::string StylusEngine::serialize() const {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << "BSINK 1\n";
    for (const auto& s : completed_strokes_) {
        os << "S " << s.rgba_color << ' ' << s.base_width << ' ' << (s.tool == InkTool::Highlighter ? 1 : 0) << ' ' << s.points.size() << '\n';
        for (const auto& p : s.points) {
            os << p.x << ' ' << p.y << ' ' << p.pressure << ' ' << p.tilt_altitude << ' ' << p.timestamp_us << '\n';
        }
    }
    return os.str();
}

bool StylusEngine::deserialize(const std::string& text) {
    std::istringstream is(text);
    is.imbue(std::locale::classic());
    std::string magic;
    int version = 0;
    if (!(is >> magic >> version) || magic != "BSINK" || version != 1) return false;
    std::vector<InkStroke> loaded;
    std::string tag;
    while (is >> tag) {
        InkStroke s;
        int tool = 0;
        std::size_t n = 0;
        if (tag != "S" || !(is >> s.rgba_color >> s.base_width >> tool >> n)) return false;
        // Each point needs at least 10 characters, so a larger count is a damaged file.
        if (n > text.size() / 10 + 1 || !(s.base_width > 0.0f && s.base_width < 200.0f)) return false;
        s.tool = tool == 1 ? InkTool::Highlighter : InkTool::Pen;
        for (std::size_t i = 0; i < n; ++i) {
            InkPoint p{};
            if (!(is >> p.x >> p.y >> p.pressure >> p.tilt_altitude >> p.timestamp_us)) return false;
            s.points.push_back(p);
        }
        s.stroke_id = loaded.size() + 1;
        loaded.push_back(std::move(s));
    }
    cancel_stroke();
    completed_strokes_ = std::move(loaded);
    next_stroke_id_ = completed_strokes_.size() + 1;
    undo_.clear();
    redo_.clear();
    ++revision_;
    return true;
}

std::string StylusEngine::to_svg() const {
    float x0 = 0, y0 = 0, x1 = 100, y1 = 100;
    bool first = true;
    for (const auto& s : completed_strokes_) {
        for (const auto& p : s.points) {
            const float r = width_at(s, p);
            if (first) { x0 = p.x - r; y0 = p.y - r; x1 = p.x + r; y1 = p.y + r; first = false; }
            x0 = std::min(x0, p.x - r); y0 = std::min(y0, p.y - r);
            x1 = std::max(x1, p.x + r); y1 = std::max(y1, p.y + r);
        }
    }
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"" << x0 << ' ' << y0 << ' ' << (x1 - x0) << ' ' << (y1 - y0) << "\">\n";
    for (const auto& s : completed_strokes_) {
        char color[8];
        std::snprintf(color, sizeof(color), "#%06x", static_cast<unsigned>(s.rgba_color >> 8));
        os << "<g stroke=\"" << color << "\" stroke-linecap=\"round\" fill=\"none\"";
        if (s.tool == InkTool::Highlighter) {
            os << " opacity=\"0.35\" stroke-width=\"" << s.base_width * 5.0f << "\"><path d=\"";
            for (std::size_t i = 0; i < s.points.size(); ++i) os << (i ? 'L' : 'M') << s.points[i].x << ' ' << s.points[i].y;
            if (s.points.size() == 1) os << "h0.01";
            os << "\"/></g>\n";
            continue;
        }
        os << ">\n";
        if (s.points.size() == 1) {
            const auto& p = s.points[0];
            os << "<path stroke-width=\"" << width_at(s, p) << "\" d=\"M" << p.x << ' ' << p.y << "h0.01\"/>\n";
        }
        for (std::size_t i = 1; i < s.points.size(); ++i) {
            const auto& a = s.points[i - 1];
            const auto& b = s.points[i];
            os << "<path stroke-width=\"" << width_at(s, b) << "\" d=\"M" << a.x << ' ' << a.y << 'L' << b.x << ' ' << b.y << "\"/>\n";
        }
        os << "</g>\n";
    }
    os << "</svg>\n";
    return os.str();
}

} // namespace brians::ipados
