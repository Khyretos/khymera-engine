#pragma once

#include "kke/Wires.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace kke {

// Prefabs (task 158-5, docs/EDITOR.md "Prefabs"): a model plus named parts
// that belong to it: the light in a lantern, where a torch's fire starts,
// the hand socket on a sword's grip, a crackle sound, a candle on a table.
// One file per prefab (<game>/prefabs/<name>.prefab.json), placed with
// prefab.spawn in Lua or from the editor's Assets; every copy follows the
// file, and the parts move with their model. The file is plain data: at
// spawn time each part becomes the light, emitter, sound or model it names,
// so a prefab costs what its parts cost and nothing more.

namespace prefab {

// What a part of a prefab is: a light, a sound and so on.
enum class PartKind : uint8_t {
    Light,  // a point light: colour, intensity, range, shadows
    Effect, // a particle effect by name (fx.names()), started at spawn
    Sound,  // a sound event of the sound library, looping
    Model,  // another model (pack asset or game path), moving with this one
    Socket, // a named place and turn to hold or attach things (a hand on a grip)
    Origin, // a named point where something starts (fire, muzzle flash, a spell)
    Prefab, // another prefab placed inside this one (a scene in a scene): a guard with his sword, a crate stack
    Count,
};

const char* kindName(PartKind kind);                     // "light", "effect", ...
bool kindFromName(const std::string& name, PartKind& out); // false: not a kind

// One part of a prefab: its name, kind and place.
struct Part {
    std::string name; // unique in its prefab ("flame", "grip"); Lua finds parts by it
    PartKind kind = PartKind::Origin;
    glm::vec3 position{ 0.0f };      // metres, in the model's own space
    glm::vec3 rotationDegrees{ 0.0f }; // pitch (x), yaw (y), roll (z): turned by yaw, then pitch, then roll
    // Light
    glm::vec3 color{ 1.0f, 0.72f, 0.42f };
    float intensity = 2.0f;
    float range = 6.0f;
    bool shadows = false;
    // Effect, Sound, Model, Prefab: what it is (an effect name, a sound event, a model asset, a prefab's name)
    std::string asset;
    float scale = 1.0f;  // Effect: size; Model, Prefab: uniform scale
    float volume = 1.0f; // Sound

    glm::mat4 local() const; // its place and turn in the model's space
};

// A prefab: a model and the named parts that belong to it.
struct Prefab {
    std::string name;  // the file's name without .prefab.json
    std::string model; // what models.load takes: "POLYGON_Dungeon/SM_Wep_Torch_01" or "models/lantern.glb"
    std::string about; // a line for people: what it is, what its parts are for
    std::vector<Part> parts;
    // Wires inside the copy (docs/WIRES.md): "from" and "to" are part names or "self" (the copy); any other name is a
    // thing of the scene (a door). Each copy gets its own: part things are called "<copy>.<part>".
    std::vector<Wire> wires;

    int find(const std::string& partName) const; // -1: none
    std::string uniqueName(const std::string& base) const; // base, base2, base3... not used yet
};

// JSON in and out. A part with an unknown kind, or a file without a model,
// is refused with the reason; unknown keys are kept out quietly so newer
// files still load. Writing sorts nothing: parts stay in the author's order.
bool fromJson(const std::string& text, Prefab& out, std::string* error = nullptr);
std::string toJson(const Prefab& prefab);

// Where a part is in the world, for a copy standing at `instance`.
inline glm::mat4 partWorld(const glm::mat4& instance, const Part& part) { return instance * part.local(); }

// The prefabs of one folder, read on first use and again when a file changes.
class Library {
public:
    void setFolder(const std::filesystem::path& folder);
    const std::filesystem::path& folder() const { return m_folder; }
    // Re-reads changed, new and deleted files (cheap: one directory listing).
    // True when anything changed since the last call.
    bool refresh();
    const Prefab* get(const std::string& name) const;
    std::vector<std::string> names() const;
    const std::map<std::string, std::string>& problems() const { return m_problems; } // file -> why it did not load
    // Writes the prefab to <folder>/<name>.prefab.json (making the folder) and keeps it.
    bool save(const Prefab& prefab, std::string* error = nullptr);
    std::filesystem::path fileOf(const std::string& name) const { return m_folder / (name + ".prefab.json"); }
    // Changed in memory (the editor): the copies follow at once, Save writes it.
    void put(const Prefab& prefab) { m_prefabs[prefab.name] = prefab; }

private:
    std::filesystem::path m_folder;
    std::map<std::string, Prefab> m_prefabs;
    std::map<std::string, std::filesystem::file_time_type> m_times;
    std::map<std::string, std::string> m_problems;
};

} // namespace prefab
} // namespace kke
