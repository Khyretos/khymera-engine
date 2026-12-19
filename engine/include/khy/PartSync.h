#pragma once
// PartSync (task 100, docs/PARTS.md "Online"): the field descriptions of khy/Parts.h also say what is sent over the
// network and in how many bits, so a thing made of parts is multiplayer with no sync code in the module. A Sync
// remembers what the other side has: encode(store) writes what changed since the last call (everything, the first
// time), decode(bytes, guest) applies it. Floats are quantised over their range with `syncBits`, so the other side has
// a value within range / 2^bits of the real one.
#include "khy/Parts.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy::parts {

// Keeps a store of things in step over the network: what changed, as small messages.
class Sync {
public:
    // What changed in `store` since the last encode, as bytes (empty when nothing did).
    std::vector<uint8_t> encode(const Store& store);
    // Applies bytes to a store with the same kinds registered. False when they are cut short or name an unknown kind.
    [[nodiscard]] static bool decode(const std::vector<uint8_t>& bytes, Store& guest, std::string* error = nullptr);

    // How big the last encode was, and what it was spent on (kind name -> bytes, rounded up per record).
    size_t lastBytes() const { return m_lastBytes; }
    const std::map<std::string, size_t>& bytesByKind() const { return m_byKind; } // as above, by kind
    // Forget what the other side has: the next encode sends everything.
    void reset() { m_known.clear(); }

private:
    std::map<ThingId, Thing> m_known; // what the other side has, with the values as they arrive (quantised)
    size_t m_lastBytes = 0;
    std::map<std::string, size_t> m_byKind;
};

// How many bytes a store takes in one full message, and per thing: for the report.
size_t fullSyncBytes(const Store& store);

} // namespace khy::parts
