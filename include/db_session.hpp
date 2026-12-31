#pragma once
#include "storage.hpp"
#include <memory>
#include <string>
#include <vector>

namespace briansdb::sql { class BriansSqlEngine; }

namespace brians::ipados {

struct DbResult {
    bool ok = false;
    std::string message;
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

// Runs the BriansDB SQL engine and keeps its tables between launches. The engine
// lives in memory, so every statement that changes data is also written to a
// journal in Documents (one per line), which is replayed on open.
class DbSession {
public:
    DbSession(const Sandbox& where, std::string journal_file);
    ~DbSession();
    DbResult execute(const std::string& sql);
    [[nodiscard]] std::vector<std::string> tables() const { return tables_; }
    [[nodiscard]] int replay_errors() const { return replay_errors_; }

private:
    DbResult run(const std::string& sql);
    const Sandbox& where_;
    std::string file_;
    std::unique_ptr<briansdb::sql::BriansSqlEngine> engine_;
    std::vector<std::string> tables_;
    int replay_errors_ = 0;
};

} // namespace brians::ipados
