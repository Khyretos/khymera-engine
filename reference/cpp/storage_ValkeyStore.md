# khy/storage/ValkeyStore.h

A store on a Valkey server (BSD, https://valkey.io; Redis speaks the same protocol): fast shared state for several game servers, e.g. who is online where, match queues, counters. Client: hiredis (BSD).

- `class ValkeyStore : public Store`: Layout: each collection is a hash (khy:v:<collection>, key -> value) plus a sorted set of its keys (khy:k:<collection>) for listing in key order. A transaction's writes are held back and sent as one MULTI/EXEC when it succeeds, so they land together or not at all; reads inside it see its own writes. It does not lock what it read against other servers (use a counter, which is atomic on the server, for that).
- `[[nodiscard]] bool open(const std::string& url, std::string* error = nullptr)`: Connects to the server at the URL; false (with a reason) on failure.
- `void close()`: Disconnects.
