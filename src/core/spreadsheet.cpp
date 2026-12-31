#include "spreadsheet.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>
#include <utility>
#include <string>
#include <map>

namespace brians::ipados {

namespace {

struct Value {
    enum Kind { Empty, Number, Text, Error } kind = Empty;
    double num = 0.0;
    std::string text;
};

struct EvalError { const char* code; };

using Cells = std::map<std::pair<int, int>, std::string>;

bool parse_whole_number(const std::string& s, double& out) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    if (b == e) return false;
    // Plain decimal only: strtod alone would also take "nan", "inf" and hex.
    for (std::size_t i = b; i < e; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i])) && !std::strchr("+-.eE", s[i])) return false;
    }
    const std::string t = s.substr(b, e - b);
    char* end = nullptr;
    out = std::strtod(t.c_str(), &end);
    return end == t.c_str() + t.size() && std::isfinite(out);
}

class Evaluator {
public:
    explicit Evaluator(const Cells& cells) : cells_(cells) {}

    Value cell(int col, int row) {
        const std::pair<int, int> key{row, col};
        if (auto it = memo_.find(key); it != memo_.end()) return it->second;
        const auto it = cells_.find(key);
        Value v;
        if (it == cells_.end()) return v;
        const std::string& raw = it->second;
        if (!raw.empty() && raw[0] == '=') {
            if (busy_.count(key) || busy_.size() > 400) {
                v.kind = Value::Error;
                v.text = "#CYCLE!";
                return v;
            }
            busy_.insert(key);
            try {
                Parser p{*this, raw, 1, 0};
                v = p.comparison();
                p.skip();
                if (p.pos != raw.size()) throw EvalError{"#SYNTAX!"};
                if (v.kind == Value::Empty) v = number(0);
                if (v.kind == Value::Number && !std::isfinite(v.num)) throw EvalError{"#NUM!"};
            } catch (const EvalError& e) {
                v = Value{Value::Error, 0.0, e.code};
            }
            busy_.erase(key);
        } else if (parse_whole_number(raw, v.num)) {
            v.kind = Value::Number;
        } else {
            v.kind = Value::Text;
            v.text = raw;
        }
        memo_[key] = v;
        return v;
    }

    static Value number(double d) { return Value{Value::Number, d, {}}; }

private:
    struct Parser {
        Evaluator& ev;
        const std::string& s;
        std::size_t pos;
        int depth;

        void skip() { while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos; }
        bool eat(char c) {
            skip();
            if (pos < s.size() && s[pos] == c) { ++pos; return true; }
            return false;
        }
        static double num(const Value& v) {
            if (v.kind == Value::Error) throw_error(v.text);
            if (v.kind == Value::Text) throw EvalError{"#VALUE!"};
            return v.kind == Value::Empty ? 0.0 : v.num;
        }
        [[noreturn]] static void throw_error(const std::string& code) {
            for (const char* known : {"#CYCLE!", "#DIV/0!", "#NAME?", "#NUM!", "#REF!", "#SYNTAX!", "#VALUE!"}) {
                if (code == known) throw EvalError{known};
            }
            throw EvalError{"#VALUE!"};
        }

        Value comparison() {
            if (++depth > 64) throw EvalError{"#SYNTAX!"};
            Value a = sum();
            skip();
            std::string op;
            if (pos < s.size() && std::strchr("<>=", s[pos])) {
                op = s[pos++];
                if (pos < s.size() && (s[pos] == '=' || (op == "<" && s[pos] == '>'))) op += s[pos++];
            }
            if (!op.empty()) {
                Value b = sum();
                if (a.kind == Value::Error) throw_error(a.text);
                if (b.kind == Value::Error) throw_error(b.text);
                int c;
                if (a.kind == Value::Text || b.kind == Value::Text) c = a.text.compare(b.text);
                else c = a.num < b.num ? -1 : (a.num > b.num ? 1 : 0);
                const bool r = op == "=" ? c == 0 : op == "<>" ? c != 0 : op == "<" ? c < 0 : op == ">" ? c > 0
                             : op == "<=" ? c <= 0 : op == ">=" ? c >= 0 : throw EvalError{"#SYNTAX!"};
                a = number(r ? 1 : 0);
            }
            --depth;
            return a;
        }
        Value sum() {
            Value a = product();
            for (;;) {
                if (eat('+')) a = number(num(a) + num(product()));
                else if (eat('-')) a = number(num(a) - num(product()));
                else return a;
            }
        }
        Value product() {
            Value a = unary();
            for (;;) {
                if (eat('*')) a = number(num(a) * num(unary()));
                else if (eat('/')) {
                    const double d = num(unary());
                    if (d == 0.0) throw EvalError{"#DIV/0!"};
                    a = number(num(a) / d);
                } else return a;
            }
        }
        Value unary() {
            bool neg = false, any = false;
            for (;;) {
                if (eat('-')) { neg = !neg; any = true; }
                else if (eat('+')) any = true;
                else break;
            }
            Value v = power();
            return any ? number(neg ? -num(v) : num(v)) : v;
        }
        Value power() {
            Value a = primary();
            if (!eat('^')) return a;
            if (++depth > 64) throw EvalError{"#SYNTAX!"};
            const double e = num(unary()); // right associative
            --depth;
            return number(std::pow(num(a), e));
        }
        Value primary() {
            skip();
            if (pos >= s.size()) throw EvalError{"#SYNTAX!"};
            const char c = s[pos];
            if (eat('(')) {
                Value v = comparison();
                if (!eat(')')) throw EvalError{"#SYNTAX!"};
                return v;
            }
            if (c == '"') {
                const auto end = s.find('"', pos + 1);
                if (end == std::string::npos) throw EvalError{"#SYNTAX!"};
                Value v{Value::Text, 0.0, s.substr(pos + 1, end - pos - 1)};
                pos = end + 1;
                return v;
            }
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') {
                std::size_t e = pos;
                while (e < s.size() && (std::isdigit(static_cast<unsigned char>(s[e])) || s[e] == '.')) ++e;
                if (e < s.size() && (s[e] == 'e' || s[e] == 'E')) {
                    std::size_t f = e + 1;
                    if (f < s.size() && (s[f] == '+' || s[f] == '-')) ++f;
                    if (f < s.size() && std::isdigit(static_cast<unsigned char>(s[f]))) {
                        while (f < s.size() && std::isdigit(static_cast<unsigned char>(s[f]))) ++f;
                        e = f;
                    }
                }
                double d = 0;
                if (!parse_whole_number(s.substr(pos, e - pos), d)) throw EvalError{"#SYNTAX!"};
                pos = e;
                return number(d);
            }
            if (std::isalpha(static_cast<unsigned char>(c))) {
                int col = 0, row = 0;
                if (reference(col, row)) return ev.cell(col, row);
                std::string name;
                while (pos < s.size() && std::isalpha(static_cast<unsigned char>(s[pos]))) name += static_cast<char>(std::toupper(static_cast<unsigned char>(s[pos++])));
                if (!eat('(')) throw EvalError{"#NAME?"};
                return call(name);
            }
            throw EvalError{"#SYNTAX!"};
        }
        bool reference(int& col, int& row) {
            std::size_t p = pos;
            if (p + 1 >= s.size() || !std::isalpha(static_cast<unsigned char>(s[p])) || !std::isdigit(static_cast<unsigned char>(s[p + 1]))) return false;
            col = std::toupper(static_cast<unsigned char>(s[p])) - 'A';
            ++p;
            long r = 0;
            while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p]))) r = std::min(100000L, r * 10 + (s[p++] - '0'));
            if (r < 1 || r > Spreadsheet::kRows) throw EvalError{"#REF!"};
            row = static_cast<int>(r - 1);
            pos = p;
            return true;
        }
        Value call(const std::string& name) {
            if (name == "IF") {
                const double cond = num(comparison());
                if (!eat(',')) throw EvalError{"#SYNTAX!"};
                // Both sides are parsed, but an error in the side not taken is ignored.
                Value a = branch();
                Value b = number(0);
                if (eat(',')) b = branch();
                if (!eat(')')) throw EvalError{"#SYNTAX!"};
                Value r = cond != 0.0 ? a : b;
                if (r.kind == Value::Error) throw_error(r.text);
                return r;
            }
            std::vector<double> v;
            if (!eat(')')) {
                do {
                    skip();
                    const std::size_t start = pos;
                    int c0 = 0, r0 = 0, c1 = 0, r1 = 0;
                    if (reference(c0, r0) && eat(':')) {
                        skip();
                        if (!reference(c1, r1)) throw EvalError{"#REF!"};
                        for (int r = std::min(r0, r1); r <= std::max(r0, r1); ++r) {
                            for (int c = std::min(c0, c1); c <= std::max(c0, c1); ++c) {
                                const Value x = ev.cell(c, r);
                                if (x.kind == Value::Error) throw_error(x.text);
                                if (x.kind == Value::Number) v.push_back(x.num);
                            }
                        }
                    } else {
                        pos = start;
                        v.push_back(num(comparison()));
                    }
                } while (eat(','));
                if (!eat(')')) throw EvalError{"#SYNTAX!"};
            }
            double total = 0;
            for (double d : v) total += d;
            if (name == "SUM") return number(total);
            if (name == "COUNT") return number(static_cast<double>(v.size()));
            if (name == "AVERAGE" || name == "AVG") {
                if (v.empty()) throw EvalError{"#DIV/0!"};
                return number(total / static_cast<double>(v.size()));
            }
            if (name == "MIN") return number(v.empty() ? 0 : *std::min_element(v.begin(), v.end()));
            if (name == "MAX") return number(v.empty() ? 0 : *std::max_element(v.begin(), v.end()));
            if (name == "ABS" && v.size() == 1) return number(std::fabs(v[0]));
            if (name == "SQRT" && v.size() == 1) {
                if (v[0] < 0) throw EvalError{"#NUM!"};
                return number(std::sqrt(v[0]));
            }
            if (name == "ROUND" && (v.size() == 1 || v.size() == 2)) {
                const double k = std::pow(10.0, v.size() == 2 ? v[1] : 0.0);
                return number(std::round(v[0] * k) / k);
            }
            for (const char* known : {"ABS", "SQRT", "ROUND"}) if (name == known) throw EvalError{"#VALUE!"};
            throw EvalError{"#NAME?"};
        }
        // Parses one IF branch, turning an evaluation error into an error value.
        Value branch() {
            const std::size_t start = pos;
            const int d = depth;
            try {
                return comparison();
            } catch (const EvalError& e) {
                if (std::string(e.code) == "#SYNTAX!") throw;
                depth = d;
                // Skip to the end of this argument.
                int nest = 0;
                bool quoted = false;
                for (pos = start; pos < s.size(); ++pos) {
                    if (s[pos] == '"') quoted = !quoted;
                    if (quoted) continue;
                    if (s[pos] == '(') ++nest;
                    else if (s[pos] == ')') { if (nest-- == 0) break; }
                    else if (s[pos] == ',' && nest == 0) break;
                }
                return Value{Value::Error, 0.0, e.code};
            }
        }
    };

    const Cells& cells_;
    std::map<std::pair<int, int>, Value> memo_;
    std::set<std::pair<int, int>> busy_;
};

} // namespace

void Spreadsheet::set(int col, int row, const std::string& raw) {
    if (col < 0 || row < 0 || col >= kCols || row >= kRows) return;
    shown_.clear();
    if (raw.empty()) cells_.erase({row, col});
    else cells_[{row, col}] = raw;
}

std::string Spreadsheet::raw(int col, int row) const {
    const auto it = cells_.find({row, col});
    return it == cells_.end() ? std::string() : it->second;
}

const Spreadsheet::Shown& Spreadsheet::shown(int col, int row) const {
    const std::pair<int, int> key{row, col};
    if (const auto it = shown_.find(key); it != shown_.end()) return it->second;
    const Value v = Evaluator(cells_).cell(col, row);
    Shown out{v.text, v.kind == Value::Number};
    if (out.number) {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%.10g", v.num == 0.0 ? 0.0 : v.num);
        out.text = buf;
    }
    return shown_[key] = std::move(out);
}

std::string Spreadsheet::display(int col, int row) const { return shown(col, row).text; }

bool Spreadsheet::is_number(int col, int row) const { return shown(col, row).number; }

std::string Spreadsheet::to_csv() const {
    int max_r = -1, max_c = -1;
    for (const auto& [k, v] : cells_) {
        max_r = std::max(max_r, k.first);
        max_c = std::max(max_c, k.second);
    }
    std::string out;
    for (int r = 0; r <= max_r; ++r) {
        for (int c = 0; c <= max_c; ++c) {
            if (c) out += ',';
            const std::string v = raw(c, r);
            if (v.find_first_of(",\"\r\n") == std::string::npos) { out += v; continue; }
            out += '"';
            for (char ch : v) { if (ch == '"') out += '"'; out += ch; }
            out += '"';
        }
        out += '\n';
    }
    return out;
}

bool Spreadsheet::from_csv(const std::string& csv) {
    Cells loaded;
    std::string cur;
    int c = 0, r = 0;
    bool quoted = false, fits = true;
    auto flush = [&] {
        if (!cur.empty()) {
            if (c < kCols && r < kRows) loaded[{r, c}] = cur;
            else fits = false;
        }
        cur.clear();
    };
    for (std::size_t i = 0; i < csv.size(); ++i) {
        const char ch = csv[i];
        if (quoted) {
            if (ch == '"' && i + 1 < csv.size() && csv[i + 1] == '"') { cur += '"'; ++i; }
            else if (ch == '"') quoted = false;
            else cur += ch;
        } else if (ch == '"' && cur.empty()) quoted = true;
        else if (ch == ',') { flush(); ++c; }
        else if (ch == '\n') { flush(); c = 0; ++r; }
        else if (ch != '\r') cur += ch;
    }
    flush();
    // Refuse a file that does not fit, rather than saving a cut-down copy over it later.
    if (!fits || quoted) return false;
    cells_ = std::move(loaded);
    shown_.clear();
    return true;
}

std::string Spreadsheet::cell_name(int col, int row) {
    return std::string(1, static_cast<char>('A' + col)) + std::to_string(row + 1);
}

} // namespace brians::ipados
