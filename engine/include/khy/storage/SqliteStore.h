#pragma once

#include "khy/storage/Store.h"

#include <mutex>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace khy::storage {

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
    // Closes the file (open() again to reuse the store).
    void close();
    const std::string& path() const { return m_path; } // the file open() was given

    // The backend's name, "sqlite".
    const char* backendName() const override { return "sqlite"; }
    // Inserts the row, or updates its value when the key is there.
    bool put(const std::string& collection, const std::string& key, const std::string& value) override;
    // The row's value, or nullopt.
    std::optional<std::string> get(const std::string& collection, const std::string& key) override;
    // Deletes the row.
    bool erase(const std::string& collection, const std::string& key) override;
    // Keys starting with `prefix`, in key order, at most `limit`.
    std::vector<Item> list(const std::string& collection, const std::string& prefix = {}, size_t limit = 1000) override;
    // Reads, adds and writes in one transaction.
    std::optional<int64_t> increment(const std::string& collection, const std::string& key, int64_t delta) override;
    // BEGIN IMMEDIATE; a nested one is a savepoint.
    bool transaction(const std::function<bool()>& fn) override;
    // VACUUM INTO a temporary file, then renamed over `path`.
    bool backup(const std::string& path) override;
    // Yes: backup() works.
    bool canBackup() const override { return true; }

private:
    // Runs SQL with no parameters; false (lastError set) when it fails.
    bool exec(const char* sql);
    // Sets lastError to `what` and SQLite's message; returns false.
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

} // namespace khy::storage
