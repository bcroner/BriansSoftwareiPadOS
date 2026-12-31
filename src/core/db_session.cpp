#include "db_session.hpp"
#include "sql_engine.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <utility>
#include <vector>
#include <string>
#include <memory>

namespace brians::ipados {

namespace {
std::string cell_text(const briansdb::sql::CellValue& v) {
    char buf[160];
    if (const auto* i = std::get_if<int64_t>(&v)) return std::to_string(*i);
    if (const auto* s = std::get_if<std::string>(&v)) return *s;
    if (const auto* d = std::get_if<double>(&v)) {
        std::snprintf(buf, sizeof(buf), "%.10g", *d);
        return buf;
    }
    const auto& b = std::get<briansdb::sql::BBox3D>(v);
    std::snprintf(buf, sizeof(buf), "BBOX(%g, %g, %g, %g, %g, %g)", b.min_x, b.min_y, b.min_z, b.max_x, b.max_y, b.max_z);
    return buf;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// One line, no surrounding space or trailing semicolon.
std::string normalize(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    const auto b = s.find_first_not_of(' ');
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" ;");
    return e == std::string::npos || e < b ? std::string() : s.substr(b, e - b + 1);
}
} // namespace

DbSession::DbSession(const Sandbox& where, std::string journal_file)
    : where_(where), file_(std::move(journal_file)), engine_(std::make_unique<briansdb::sql::BriansSqlEngine>()) {
    const auto text = where_.read(file_, 256u << 20);
    if (!text) return;
    std::istringstream is(*text);
    std::string line;
    while (std::getline(is, line)) {
        if (!line.empty() && !run(line).ok) ++replay_errors_;
    }
}

DbSession::~DbSession() = default;

DbResult DbSession::run(const std::string& sql) {
    DbResult out;
    try {
        auto r = engine_->execute(sql);
        out.ok = true;
        out.message = r.status_message;
        out.headers = r.headers;
        for (const auto& row : r.rows) {
            std::vector<std::string> cells;
            for (const auto& c : row) cells.push_back(cell_text(c));
            out.rows.push_back(std::move(cells));
        }
        if (upper(sql).starts_with("CREATE TABLE ")) {
            const auto end = sql.find('(');
            std::string name = normalize(sql.substr(13, end - 13));
            if (std::find(tables_.begin(), tables_.end(), name) == tables_.end()) tables_.push_back(name);
        }
    } catch (const std::exception& e) {
        out.message = e.what();
    }
    return out;
}

DbResult DbSession::execute(const std::string& sql_raw) {
    const std::string sql = normalize(sql_raw);
    if (sql.empty()) return {false, "Type a statement first.", {}, {}};
    const std::string up = upper(sql);
    if (up.starts_with("CREATE TABLE ")) {
        // The engine replaces an existing table without asking, which would lose its rows.
        const std::string name = normalize(sql.substr(13, sql.find('(') - 13));
        if (std::find(tables_.begin(), tables_.end(), name) != tables_.end()) return {false, "Table " + name + " already exists.", {}, {}};
    }
    DbResult r = run(sql);
    if (r.ok && !up.starts_with("SELECT ") && !where_.append(file_, sql + "\n")) {
        r.message += " (not saved: could not write " + file_ + ")";
    }
    return r;
}

} // namespace brians::ipados
