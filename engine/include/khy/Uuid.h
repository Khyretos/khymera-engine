#pragma once

// Uuid: the id every asset and every placed thing carries (task 234, docs/UUIDS.md).
//
// A name or a path changes when someone renames or moves a file; an id never
// does. Scripts, saved levels and the editor name a thing by its id, so a
// renamed crate or a moved texture is still found. Written as the usual 36
// characters, lower case: "3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f".
//
//   Uuid::make()                 random (version 4), unique across machines
//   Uuid::derive(parent, "x")    the same id every time for the same parent and name
//                                (generated things: a wall of a generated house)
//   Uuid::parse(text)            nullopt unless it is exactly the 36-character form
//
// Random ids come from the operating system's random source, never from the
// game's seeded generator: a replay with the same seed must not give two
// different things the same id.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace khy {

// A 128-bit id: two halves, with text conversion and parsing (see above).
struct Uuid {
    uint64_t hi = 0;
    uint64_t lo = 0;

    // The all-zero id: "no id yet".
    bool isNil() const { return hi == 0 && lo == 0; }
    // A new random id (version 4).
    static Uuid make();
    // The id this name gets under this parent: same inputs, same id, on every machine (version 8, custom).
    static Uuid derive(const Uuid& parent, std::string_view name);
    // "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx" (lower case).
    std::string str() const;
    // Reads the 36-character form (either case); nullopt for anything else, including the nil id.
    [[nodiscard]] static std::optional<Uuid> parse(std::string_view text);
    // True when `text` is a UUID in the 36-character form.
    static bool looks(std::string_view text);

    friend bool operator==(const Uuid& a, const Uuid& b) { return a.hi == b.hi && a.lo == b.lo; }
    friend bool operator!=(const Uuid& a, const Uuid& b) { return !(a == b); }
    friend bool operator<(const Uuid& a, const Uuid& b) { return a.hi != b.hi ? a.hi < b.hi : a.lo < b.lo; }
};

} // namespace khy
