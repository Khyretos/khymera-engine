#pragma once
// Parts (tasks 99-101, docs/PARTS.md): the scene layer. A **thing** is a named bag of **parts** (a model, a light, a
// trigger area, a body, some script state, anything a kind describes). Every kind of part describes its fields ONCE
// here (name, type, range, default, tooltip, how it is synced) and the editor's inspector, saving and loading, the
// network sync and the Lua index all read that description. Parts can be added and removed while the game runs, and
// things can be found by the parts they have ("everything that is a door and flammable"). Heavy systems (crowds, cloth,
// physics) keep their own storage; parts are the thin layer on top that says what a thing is.
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace khy::parts {

// The kind of value a part field holds.
enum class FieldType : uint8_t { Bool, Int, Float, String, Vec3, Colour, Enum };
// "bool", "int", "float", "string", "vec3", "colour" or "enum".
const char* fieldTypeName(FieldType t);

using Value = std::variant<bool, int64_t, double, std::string, glm::vec3>;

// One field of a kind of part.
struct FieldDesc {
    std::string name;
    FieldType type = FieldType::Float;
    double min = 0.0, max = 0.0;       // a range when max > min (Int, Float, each of a Vec3, Colour is 0..1); also how Floats are sent
    Value def{ 0.0 };                  // what a new part has
    std::vector<std::string> options;  // Enum: the allowed words (the value is one of them)
    std::string tip;                   // the inspector's tooltip and the API index's line
    std::string unit;                  // "m", "deg" ...
    int syncBits = 0;                  // 0: not sent; Float and Vec3: bits per number (quantised over min..max); Int: bits; Bool, Enum, String: sent whole
    // How the editor shows it (task 99: the inspector is made from the description). Empty label: the name.
    std::string label;                 // "Strength" for intensity
    std::string group;                 // the inspector section it goes under; empty: the kind's own
    double step = 0.0;                 // how much a pixel of dragging changes it; 0: from its range
};

// What a kind of part is.
struct KindDesc {
    std::string name;                  // "light", "zone"
    std::string tip;
    std::vector<FieldDesc> fields;
    bool open = false;                 // any other field may be set (script state): numbers, words, yes/no, vectors
    int find(const std::string& field) const; // -1: none
};

// A part on a thing: the values of its fields (missing ones are the defaults).
struct Part {
    std::string kind;
    std::map<std::string, Value> values;
};

using ThingId = uint32_t;
// A thing: a name and its parts.
struct Thing {
    ThingId id = 0;
    std::string name;
    std::vector<Part> parts;           // in the order they were added
    // Its part of this kind, or null.
    const Part* find(const std::string& kind) const;
    // Its part of this kind, or null (to change it).
    Part* find(const std::string& kind);
};

// The value as text and back, for tooltips, JSON and the console. fromText returns false when it does not fit the field.
std::string valueText(const Value& v);
bool valueFromJson(const FieldDesc& f, const std::string& json, Value& out); // used by tests and tools

// A value made to fit a field: clamped to its range, an Enum word that exists, the type of the field. False: it can't be.
bool fitValue(const FieldDesc& f, const Value& in, Value& out);

// What changed in a store (the network and the editor listen).
enum class Change : uint8_t { ThingAdded, ThingRemoved, PartAdded, PartSet, PartRemoved };

// The kinds there are, and the things that have parts.
class Store {
public:
    // --- kinds
    [[nodiscard]] bool registerKind(KindDesc kind);                  // false: the name is taken or a field is wrong (reason in `why`)
    const KindDesc* kind(const std::string& name) const; // nullptr: no kind of that name
    std::vector<std::string> kindNames() const;        // in the order registered
    std::string lastProblem;                           // why the last call that returned false did

    // --- things
    ThingId create(const std::string& name = {});
    [[nodiscard]] bool createWithId(ThingId id, const std::string& name); // a thing another machine made
    bool destroy(ThingId id);           // its parts go (last first, each told), then the thing; false: no such thing
    const Thing* get(ThingId id) const; // nullptr: no such thing
    ThingId find(const std::string& name) const;       // 0: none
    std::vector<ThingId> ids() const;                                // every thing, smallest id first
    size_t size() const { return m_things.size(); }                  // how many things
    [[nodiscard]] bool rename(ThingId id, const std::string& name); // false: no such thing

    // --- parts. Values are fitted to their fields; a field the kind does not have is refused (an `open` kind takes it).
    bool addPart(ThingId id, const std::string& kind, const std::map<std::string, Value>& values = {});
    bool removePart(ThingId id, const std::string& kind); // false: no such thing or part
    // Sets one field of the thing's part (fitted to the field); false (reason in lastProblem) when it can't.
    bool setField(ThingId id, const std::string& kind, const std::string& field, const Value& value);
    bool hasPart(ThingId id, const std::string& kind) const; // the thing has a part of that kind
    // The value of a field: the part's, else the field's default; empty variant (monostate) is not used: false when there is no such part or field.
    bool getField(ThingId id, const std::string& kind, const std::string& field, Value& out) const;

    // --- queries: everything that has all of these parts, oldest first (the smallest kind's list is walked, so 10,000 things cost microseconds).
    std::vector<ThingId> with(const std::vector<std::string>& kinds) const;
    size_t count(const std::string& kind) const; // how many things have a part of that kind

    // --- saving: every thing and part as JSON (floats at full precision), and back. Replaces what the store has.
    std::string toJson() const;
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr); // false (and why) on bad JSON
    [[nodiscard]] bool load(const std::string& file, std::string* error = nullptr);     // fromJson of a file (no file: true, nothing changes)
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const; // toJson into the file (written beside it, then moved over)
    void clearThings(); // destroys every thing (the kinds stay); ids start at 1 again

    // Told after every change (a module makes the real object: a zone, a light, a model).
    std::function<void(ThingId, const std::string& kind, Change)> onChange;

private:
    friend class Sync;
    void index(ThingId id, const std::string& kind, bool add); // keeps the per-kind id list (sorted) for with() and count()
    std::vector<KindDesc> m_kinds;
    std::map<ThingId, Thing> m_things;
    std::map<std::string, std::vector<ThingId>> m_byKind; // sorted
    ThingId m_next = 1;
};

// The kinds the engine itself describes: transform, model, body, light, zone, state. A game adds its own.
void registerBuiltinKinds(Store& store);

} // namespace khy::parts
