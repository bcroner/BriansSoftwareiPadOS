#pragma once
#include <map>
#include <string>
#include <utility>

namespace brians::ipados {

// A small spreadsheet: numbers, text, and formulas that start with '='.
// Operators: + - * / ^ and comparisons. Functions: SUM AVERAGE MIN MAX COUNT ABS
// ROUND SQRT IF. References such as B4, ranges such as A1:C3.
class Spreadsheet {
public:
    static constexpr int kCols = 26;
    static constexpr int kRows = 200;

    void set(int col, int row, const std::string& raw);
    [[nodiscard]] std::string raw(int col, int row) const;
    // What the cell shows: text, a formatted number, or an error such as #DIV/0!
    [[nodiscard]] std::string display(int col, int row) const;
    [[nodiscard]] bool is_number(int col, int row) const;
    [[nodiscard]] bool empty() const { return cells_.empty(); }
    void clear() { cells_.clear(); shown_.clear(); }

    [[nodiscard]] std::string to_csv() const; // keeps formulas
    bool from_csv(const std::string& csv);

    static std::string cell_name(int col, int row);

private:
    struct Shown { std::string text; bool number; };
    const Shown& shown(int col, int row) const;
    std::map<std::pair<int, int>, std::string> cells_; // (row, col)
    mutable std::map<std::pair<int, int>, Shown> shown_; // results, dropped on every change
};

} // namespace brians::ipados
