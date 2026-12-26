# khy/storage/SqliteStore.h

The built-in store: one SQLite file (public domain, https://sqlite.org), nothing to install or run. Write-ahead logging, so a crash or a power cut loses at most the last moments, never the file; readers don't block the writer.

- `class SqliteStore : public Store`: The built-in store: one SQLite file (public domain, https://sqlite.org), nothing to install or run. Write-ahead logging, so a crash or a power cut loses at most the last moments, never the file; readers don't block the writer.
- `[[nodiscard]] bool open(const std::string& path, std::string* error = nullptr)`: Makes the file (and its folder) if needed.
- `void close()`: Closes the file (open() again to reuse the store).
- `const std::string& path() const`: the file open() was given
- `std::vector<std::string> checkDatabaseFile(const std::string& path, long long* rows = nullptr)`: Looks over a SQLite file without changing it (a project's database, a save): opens it read-only and returns what is wrong, one plain sentence each ("not a database", "integrity: ..."); empty when it is sound. `rows` gets the number of entries in the engine's own kv table when the file has one (-1 when it has none).
- `struct SqlProblem`: A syntax error in SQL text, found by SQLite's own parser (task 236: the Code view checks .sql files with nothing to install). `at` is the byte where SQLite stopped reading.
- `std::vector<SqlProblem> checkSqlText(std::string_view sql)`: The syntax errors of SQL text, statement by statement (at most 50). Names (tables, columns) are not checked: the text may be meant for a database this check does not have, so only what SQLite cannot even read is reported.
