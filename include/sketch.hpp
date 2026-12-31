#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace brians::ipados {

struct SketchPoint { double x = 0, y = 0; };

enum class SketchKind { Line, Rect, Circle };

// Line: a to b. Rect: opposite corners. Circle: center a, b on the rim. Millimetres, y up.
struct SketchEntity {
    SketchKind kind = SketchKind::Line;
    SketchPoint a, b;
    [[nodiscard]] double length() const; // line length, rectangle perimeter, circle circumference
    [[nodiscard]] double area() const;   // 0 for a line
    [[nodiscard]] double distance_to(SketchPoint p) const; // to the drawn outline
    [[nodiscard]] std::vector<SketchPoint> snap_points() const;
};

// 2D drafting model behind BDECAD Tablet.
class Sketch {
public:
    bool add(SketchKind kind, SketchPoint a, SketchPoint b); // refuses zero-size shapes
    bool remove(std::size_t index);
    bool move(std::size_t index, double dx, double dy, bool new_undo_step);
    void clear();
    bool undo();
    bool redo();
    [[nodiscard]] int pick(SketchPoint p, double tolerance) const; // -1 when nothing is near
    // Nearest entity snap point within tolerance, otherwise the grid (0 = no grid).
    [[nodiscard]] SketchPoint snap(SketchPoint p, double tolerance, double grid) const;
    [[nodiscard]] const std::vector<SketchEntity>& entities() const { return entities_; }
    [[nodiscard]] unsigned long revision() const { return revision_; }

    [[nodiscard]] std::string to_dxf() const; // AutoCAD R12 ASCII, millimetres
    [[nodiscard]] std::string serialize() const;
    bool deserialize(const std::string& text);

private:
    void checkpoint();
    std::vector<SketchEntity> entities_;
    std::vector<std::vector<SketchEntity>> undo_, redo_;
    unsigned long revision_ = 0;
};

} // namespace brians::ipados
