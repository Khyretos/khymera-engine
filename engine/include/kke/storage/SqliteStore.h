#pragma once

#include "kke/storage/Store.h"

#include <mutex>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace kke::storage {

// The built-in store: one SQLite file (public domain, https://sqlite.org),
// nothing to install or run. Write-ahead logging, so a crash or a power
// cut loses at most the last moments, never the file; readers don't
// block the writer.
class SqliteStore : public Store {
public:
    SqliteStore() = default;
    ~SqliteStore() override;
    SqliteStore(const SqliteStore&) = delete;
    SqliteStore& operator=(const SqliteStore&) = delete;

    // Makes the file (and its folder) if needed.
    [[nodiscard]] bool open(const std::string& path, std::string* error = nullptr);
    void close();
    const std::string& path() const { return m_path; }

    const char* backendName() const override { return "sqlite"; }
    bool put(const std::string& collection, const std::string& key, const std::string& value) override;
    std::optional<std::string> get(const std::string& collection, const std::string& key) override;
    bool erase(const std::string& collection, const std::string& key) override;
    std::vector<Item> list(const std::string& collection, const std::string& prefix = {}, size_t limit = 1000) override;
    std::optional<int64_t> increment(const std::string& collection, const std::string& key, int64_t delta) override;
    bool transaction(const std::function<bool()>& fn) override;
    bool backup(const std::string& path) override;
    bool canBackup() const override { return true; }

private:
    bool exec(const char* sql);
    bool fail(const char* what);
    std::recursive_mutex m_mutex;
    sqlite3* m_db = nullptr;
    sqlite3_stmt *m_put = nullptr, *m_get = nullptr, *m_erase = nullptr, *m_list = nullptr;
    std::string m_path;
    int m_depth = 0; // nested transactions (savepoints)
};

// Looks over a SQLite file without changing it (a project's database, a save): opens it read-only and returns what is
// wrong, one plain sentence each ("not a database", "integrity: ..."); empty when it is sound. `rows` gets the number of
// entries in the engine's own kv table when the file has one (-1 when it has none).
std::vector<std::string> checkDatabaseFile(const std::string& path, long long* rows = nullptr);
// A syntax error in SQL text, found by SQLite's own parser (task 236: the Code view checks .sql files with nothing
// to install). `at` is the byte where SQLite stopped reading.
struct SqlProblem {
    size_t at = 0;
    std::string message;
};

// The syntax errors of SQL text, statement by statement (at most 50). Names (tables, columns) are not checked: the
// text may be meant for a database this check does not have, so only what SQLite cannot even read is reported.
std::vector<SqlProblem> checkSqlText(std::string_view sql);

} // namespace kke::storage
