#include "sketch.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>
#include <vector>
#include <string>

namespace brians::ipados {

namespace {
constexpr double kPi = 3.14159265358979323846;

double dist(SketchPoint p, SketchPoint q) { return std::hypot(p.x - q.x, p.y - q.y); }

double seg_dist(SketchPoint p, SketchPoint a, SketchPoint b) {
    const double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    const double t = l2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.0, 1.0) : 0.0;
    return dist(p, {a.x + t * dx, a.y + t * dy});
}
std::vector<SketchPoint> corners(const SketchEntity& e) {
    return {e.a, {e.b.x, e.a.y}, e.b, {e.a.x, e.b.y}};
}
} // namespace

double SketchEntity::length() const {
    switch (kind) {
        case SketchKind::Line: return dist(a, b);
        case SketchKind::Rect: return 2 * (std::fabs(b.x - a.x) + std::fabs(b.y - a.y));
        case SketchKind::Circle: return 2 * kPi * dist(a, b);
    }
    return 0;
}

double SketchEntity::area() const {
    if (kind == SketchKind::Rect) return std::fabs((b.x - a.x) * (b.y - a.y));
    if (kind == SketchKind::Circle) return kPi * dist(a, b) * dist(a, b);
    return 0;
}

double SketchEntity::distance_to(SketchPoint p) const {
    if (kind == SketchKind::Line) return seg_dist(p, a, b);
    if (kind == SketchKind::Circle) return std::fabs(dist(p, a) - dist(a, b));
    const auto c = corners(*this);
    double d = seg_dist(p, c[3], c[0]);
    for (int i = 0; i < 3; ++i) d = std::min(d, seg_dist(p, c[static_cast<size_t>(i)], c[static_cast<size_t>(i) + 1]));
    return d;
}

std::vector<SketchPoint> SketchEntity::snap_points() const {
    const SketchPoint mid{(a.x + b.x) / 2, (a.y + b.y) / 2};
    if (kind == SketchKind::Line) return {a, b, mid};
    if (kind == SketchKind::Rect) {
        auto c = corners(*this);
        c.push_back(mid);
        return c;
    }
    const double r = dist(a, b);
    return {a, {a.x + r, a.y}, {a.x - r, a.y}, {a.x, a.y + r}, {a.x, a.y - r}};
}

void Sketch::checkpoint() {
    undo_.push_back(entities_);
    if (undo_.size() > 100) undo_.erase(undo_.begin());
    redo_.clear();
    ++revision_;
}

bool Sketch::add(SketchKind kind, SketchPoint a, SketchPoint b) {
    for (double v : {a.x, a.y, b.x, b.y}) if (!std::isfinite(v)) return false;
    if (dist(a, b) < 1e-9) return false;
    if (kind == SketchKind::Rect && (std::fabs(a.x - b.x) < 1e-9 || std::fabs(a.y - b.y) < 1e-9)) return false;
    checkpoint();
    entities_.push_back({kind, a, b});
    return true;
}

bool Sketch::remove(std::size_t index) {
    if (index >= entities_.size()) return false;
    checkpoint();
    entities_.erase(entities_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool Sketch::move(std::size_t index, double dx, double dy, bool new_undo_step) {
    if (index >= entities_.size()) return false;
    if (new_undo_step) checkpoint();
    else ++revision_;
    auto& e = entities_[index];
    e.a.x += dx; e.b.x += dx;
    e.a.y += dy; e.b.y += dy;
    return true;
}

void Sketch::clear() {
    if (entities_.empty()) return;
    checkpoint();
    entities_.clear();
}

bool Sketch::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(std::move(entities_));
    entities_ = std::move(undo_.back());
    undo_.pop_back();
    ++revision_;
    return true;
}

bool Sketch::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(std::move(entities_));
    entities_ = std::move(redo_.back());
    redo_.pop_back();
    ++revision_;
    return true;
}

int Sketch::pick(SketchPoint p, double tolerance) const {
    int best = -1;
    double best_d = tolerance;
    for (std::size_t i = 0; i < entities_.size(); ++i) {
        const double d = entities_[i].distance_to(p);
        if (d <= best_d) { best_d = d; best = static_cast<int>(i); }
    }
    return best;
}

SketchPoint Sketch::snap(SketchPoint p, double tolerance, double grid) const {
    SketchPoint best = p;
    double best_d = tolerance;
    bool found = false;
    for (const auto& e : entities_) {
        for (const auto& q : e.snap_points()) {
            if (dist(p, q) <= best_d) { best_d = dist(p, q); best = q; found = true; }
        }
    }
    if (found || grid <= 0) return best;
    return {std::round(p.x / grid) * grid, std::round(p.y / grid) * grid};
}

std::string Sketch::to_dxf() const {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::setprecision(12);
    os << "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n";
    auto line = [&](SketchPoint p, SketchPoint q) {
        os << "0\nLINE\n8\n0\n10\n" << p.x << "\n20\n" << p.y << "\n30\n0\n11\n" << q.x << "\n21\n" << q.y << "\n31\n0\n";
    };
    for (const auto& e : entities_) {
        if (e.kind == SketchKind::Line) line(e.a, e.b);
        else if (e.kind == SketchKind::Circle) os << "0\nCIRCLE\n8\n0\n10\n" << e.a.x << "\n20\n" << e.a.y << "\n30\n0\n40\n" << dist(e.a, e.b) << "\n";
        else {
            const auto c = corners(e);
            for (std::size_t i = 0; i < 4; ++i) line(c[i], c[(i + 1) % 4]);
        }
    }
    os << "0\nENDSEC\n0\nEOF\n";
    return os.str();
}

std::string Sketch::serialize() const {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::setprecision(17) << "BSKETCH 1\n";
    for (const auto& e : entities_) {
        os << "LRC"[static_cast<int>(e.kind)] << ' ' << e.a.x << ' ' << e.a.y << ' ' << e.b.x << ' ' << e.b.y << '\n';
    }
    return os.str();
}

bool Sketch::deserialize(const std::string& text) {
    std::istringstream is(text);
    is.imbue(std::locale::classic());
    std::string magic;
    int version = 0;
    if (!(is >> magic >> version) || magic != "BSKETCH" || version != 1) return false;
    std::vector<SketchEntity> loaded;
    char k = 0;
    while (is >> k) {
        SketchEntity e;
        if (k == 'L') e.kind = SketchKind::Line;
        else if (k == 'R') e.kind = SketchKind::Rect;
        else if (k == 'C') e.kind = SketchKind::Circle;
        else return false;
        if (!(is >> e.a.x >> e.a.y >> e.b.x >> e.b.y)) return false;
        loaded.push_back(e);
    }
    entities_ = std::move(loaded);
    undo_.clear();
    redo_.clear();
    ++revision_;
    return true;
}

} // namespace brians::ipados
