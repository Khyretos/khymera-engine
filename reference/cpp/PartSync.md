# khy/PartSync.h

PartSync (task 100, docs/PARTS.md "Online"): the field descriptions of khy/Parts.h also say what is sent over the network and in how many bits, so a thing made of parts is multiplayer with no sync code in the module. A Sync remembers what the other side has: encode(store) writes what changed since the last call (everything, the first time), decode(bytes, guest) applies it. Floats are quantised over their range with `syncBits`, so the other side has a value within range / 2^bits of the real one.

- `class Sync`: Keeps a store of things in step over the network: what changed, as small messages.
- `std::vector<uint8_t> encode(const Store& store)`: What changed in `store` since the last encode, as bytes (empty when nothing did).
- `[[nodiscard]] static bool decode(const std::vector<uint8_t>& bytes, Store& guest, std::string* error = nullptr)`: Applies bytes to a store with the same kinds registered. False when they are cut short or name an unknown kind.
- `size_t lastBytes() const`: How big the last encode was, and what it was spent on (kind name -> bytes, rounded up per record).
- `const std::map<std::string, size_t>& bytesByKind() const`: as above, by kind
- `void reset()`: Forget what the other side has: the next encode sends everything.
- `size_t fullSyncBytes(const Store& store)`: How many bytes a store takes in one full message, and per thing: for the report.
