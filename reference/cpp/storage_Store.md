# khy/storage/Store.h

Where a game or a server keeps what outlives a session (docs/STORAGE.md): player progress, inventories, world saves, scores, bans. One small interface, several places behind it:

- `class Store`: Data is collections of keyed values: `collection` names a kind of thing ("players", "inventory.kees", "world"), `key` one of them, `value` any bytes (JSON, a packed save). Counters are values too (increment). Every call reports failure (false / nullopt, and lastError()); none throws. A Store is safe to use from several threads.
- `struct Item`: One key and its value, as list() gives them.
- `virtual const char* backendName() const = 0`: The name of the backend.
- `virtual bool put(const std::string& collection, const std::string& key, const std::string& value) = 0`: Saves a value under a key in a collection; false on failure.
- `[[nodiscard]] virtual std::optional<std::string> get(const std::string& collection, const std::string& key) = 0`: nullopt: not there (lastError() empty) or it couldn't be read (lastError() says why).
- `virtual bool erase(const std::string& collection, const std::string& key) = 0`: Removes the key's value; true when it is gone (also when it wasn't there).
- `virtual std::vector<Item> list(const std::string& collection, const std::string& prefix = {}, size_t limit = 1000) = 0`: Keys starting with `prefix`, in key order, at most `limit`.
- `[[nodiscard]] virtual std::optional<int64_t> increment(const std::string& collection, const std::string& key, int64_t delta) = 0`: Adds `delta` to a counter (a missing one is 0) and returns the new value; nullopt if the value there isn't a number.
- `virtual bool transaction(const std::function<bool()>& fn) = 0`: All of `fn`'s writes happen, or none do (fn returned false, or a write failed). Other threads' calls wait until it's done.
- `virtual bool backup(const std::string& path)`: A copy of everything, as one SQLite file at `path` (replaced when it's there; written to a temporary name first, so a copy that fails halfway never replaces a good one). SQLite and memory stores can; a Valkey or PostgreSQL server is backed up with its own tools (RDB snapshots, pg_dump), and this says so in lastError().
- `virtual bool canBackup() const`: whether backup() works for this backend
- `bool setAside(const std::string& collection, const std::string& key, const std::string& value)`: Sets aside a value that could not be used (damaged, or from another version) before something new is saved under its key: the same key in "<collection>.bad". False when that failed: then the value must stay where it is.
- `std::string lastError() const`: The last failure's reason ("" after a success), for this store.
- `std::function<void(const std::string& message)> onNotice`: Messages from the database that aren't failures (a PostgreSQL NOTICE or WARNING), for the owner's log. Unset: written to stderr.
- `static bool validCollection(const std::string& c)`: Collections: 1-64 of a-z 0-9 _ - . ; keys: 1-256 bytes; values: up to 16 MiB.
- `static bool validKey(const std::string& k)`: 1-256 bytes, any bytes
- `std::unique_ptr<Store> openStore(const std::string& url, std::string* error = nullptr)`: Opens the store `url` names (see above). Null, with `error`, when it can't: a bad url, a backend this build doesn't have, a file or server it can't reach.
