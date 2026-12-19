#pragma once

#include "khy/storage/Store.h"

#include <mutex>

struct pg_conn;

namespace khy::storage {

// A store in a PostgreSQL database (PostgreSQL licence, free): for a
// studio or community running many servers on one big shared database,
// with its own backups and tools. Client: libpq.
//
//   postgres://user:password@host[:port]/database[?sslmode=require]
//
// One table, khy_kv (collection, key, value), made on first use.
// Transactions are real database transactions (nested ones are
// savepoints); counters lock their row, so servers can share them.
class PostgresStore : public Store {
public:
    PostgresStore() = default;
    ~PostgresStore() override;
    PostgresStore(const PostgresStore&) = delete;
    PostgresStore& operator=(const PostgresStore&) = delete;

    // Connects to the database at the URL; false (with a reason) on failure.
    [[nodiscard]] bool open(const std::string& url, std::string* error = nullptr);
    // Disconnects.
    void close();

    // The backend's name, "postgres".
    const char* backendName() const override { return "postgres"; }
    // Inserts the row, or updates its value when the key is there.
    bool put(const std::string& collection, const std::string& key, const std::string& value) override;
    // The row's value, or nullopt.
    std::optional<std::string> get(const std::string& collection, const std::string& key) override;
    // Deletes the row.
    bool erase(const std::string& collection, const std::string& key) override;
    // Keys starting with `prefix`, in key order, at most `limit`.
    std::vector<Item> list(const std::string& collection, const std::string& prefix = {}, size_t limit = 1000) override;
    // Makes the row if needed and locks it (FOR UPDATE), so servers sharing a counter queue up.
    std::optional<int64_t> increment(const std::string& collection, const std::string& key, int64_t delta) override;
    // BEGIN; a nested one is a savepoint.
    bool transaction(const std::function<bool()>& fn) override;

private:
    struct Result;
    // Runs `sql` with binary parameters; null on failure (lastError set).
    std::unique_ptr<Result> run(const char* sql, const std::vector<std::string>& params, bool binaryResult = true);
    // Runs SQL with no parameters; false (lastError set) when it fails.
    bool exec(const std::string& sql);

    std::recursive_mutex m_mutex;
    pg_conn* m_conn = nullptr;
    int m_depth = 0;
};

} // namespace khy::storage
