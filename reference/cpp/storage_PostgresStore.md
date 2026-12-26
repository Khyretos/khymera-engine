# khy/storage/PostgresStore.h

A store in a PostgreSQL database (PostgreSQL licence, free): for a studio or community running many servers on one big shared database, with its own backups and tools. Client: libpq.

- `class PostgresStore : public Store`: One table, khy_kv (collection, key, value), made on first use. Transactions are real database transactions (nested ones are savepoints); counters lock their row, so servers can share them.
- `[[nodiscard]] bool open(const std::string& url, std::string* error = nullptr)`: Connects to the database at the URL; false (with a reason) on failure.
- `void close()`: Disconnects.
