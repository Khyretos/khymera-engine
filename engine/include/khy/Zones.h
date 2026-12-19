#pragma once
// Trigger areas (task 98, docs/ZONES.md): a box, sphere or capsule in the world that tells when something goes in,
// stays in and comes out, with no per-frame test in a script. Pure geometry and bookkeeping: whoever owns the things
// (the script runtime: the player, the physics bodies, the crowd's agents) hands the set where they are each frame,
// so no physics library is behind it and the host of an online game decides the same way for everyone.
//
// A thing that moves further than a zone is wide in one frame still counts: the step from where it was to where it is
// is tested as a segment, so it gets its Enter and its Leave in the same update.
#include <glm/vec3.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

// One trigger area: its shape, name, place and size, and which kinds of things it counts.
struct ZoneDesc {
    // The zone's shape.
    enum class Shape : uint8_t { Box, Sphere, Capsule } shape = Shape::Box;
    std::string name;
    glm::vec3 position{ 0.0f }; // the centre
    glm::vec3 size{ 1.0f };     // Box: full width, height and depth (before the turn)
    float radius = 0.5f;        // Sphere, Capsule
    float height = 2.0f;        // Capsule: the whole height, caps included
    float yaw = 0.0f;           // radians about the up axis: Box only (a sphere and an upright capsule look the same turned)
    std::string who;            // which kinds of things count, space separated ("player body"); empty: all of them
    bool enabled = true;        // a disabled zone holds nothing (what a wire's "disable" does); not saved
};

// "box", "sphere" or "capsule".
const char* zoneShapeName(ZoneDesc::Shape s);
// The shape a name means; false for an unknown name.
bool zoneShapeFromName(const std::string& name, ZoneDesc::Shape& out);
// Is `p` in the zone? On the surface counts as in.
bool zoneContains(const ZoneDesc& z, const glm::vec3& p);
// Does the straight step a -> b touch the zone at any point?
bool zoneSweeps(const ZoneDesc& z, const glm::vec3& a, const glm::vec3& b);
// Does the zone's `who` filter let this kind in?
bool zoneAccepts(const ZoneDesc& z, const std::string& kind);
// The zone's corners and the like are not needed by games; the editor draws from these:
glm::vec3 zoneHalfExtents(const ZoneDesc& z); // an axis-aligned box that holds it before the yaw (box: size/2)
float zoneReach(const ZoneDesc& z);           // radius of a sphere around its centre that holds all of it

// What a thing in the world is: its kind ("player", "body", "agent", "model"), its id in that kind, and where it is.
struct ZoneSubject {
    std::string kind;
    uint32_t id = 0;
    glm::vec3 position{ 0.0f };
};
// What happened in one frame: a thing (kind, id) came into a zone, stayed or left.
struct ZoneEvent {
    // Came in, stayed or left.
    enum class Type : uint8_t { Enter, Stay, Leave } type = Type::Enter;
    int zone = 0;
    std::string kind;
    uint32_t id = 0;
};

// The trigger areas of a scene and what is inside each, updated once a frame.
class ZoneSet {
public:
    static constexpr int kMaxZones = 4096;
    // Adds a zone: its id (from 1), or 0 when kMaxZones are in use.
    int add(ZoneDesc desc);
    // Takes a zone away. Things inside it just stop being inside: no Leave.
    bool remove(int zone);
    void clear();
    // Changes a zone's shape and place. Anything inside that is outside the new one gets a Leave at the next update.
    bool set(int zone, ZoneDesc desc);
    const ZoneDesc* get(int zone) const; // nullptr when there is no such zone
    std::vector<int> ids() const; // oldest first
    size_t size() const { return m_zones.size(); }
    int find(const std::string& name) const; // the first zone with that name, or 0

    // One frame: where the things are now. Returns what happened, zones oldest first, then Enter before Stay.
    // A thing that was inside a zone and is not in `subjects` is gone: it gets a Leave (pass the sleeping ones
    // you still have: insideKeys() lists everything inside something).
    std::vector<ZoneEvent> update(std::span<const ZoneSubject> subjects);

    // How many things are inside the zone.
    size_t insideCount(int zone) const;
    // The things inside the zone (kind, id).
    std::vector<std::pair<std::string, uint32_t>> inside(int zone) const;
    // Is this thing inside the zone?
    bool isInside(int zone, const std::string& kind, uint32_t id) const;
    // Everything that is inside at least one zone (kind, id): keep passing these while they exist.
    std::vector<std::pair<std::string, uint32_t>> insideKeys() const;

private:
    // One tracked thing (kind + id): where it was last seen and the zones it is in.
    struct Rec {
        std::string kind;
        uint32_t id = 0;
        glm::vec3 last{ 0.0f };
        std::set<int> in;
    };
    struct Item {
        ZoneDesc desc;
        float reach = 0.0f;
        std::set<uint64_t> in; // the Rec keys inside
    };
    static uint64_t key(const std::string& kind, uint32_t id); // a Rec's key (kind hashed with id)
    std::map<int, Item> m_zones;
    std::unordered_map<uint64_t, Rec> m_recs;
    int m_next = 1;
};

} // namespace khy

namespace khy {

// What the editor changes about zones, saved as zones.json in the game's folder (docs/ZONES.md):
// `added` are zones the editor made (they exist with no script), `changed` are new places and sizes for zones a
// script makes, found by name.
struct ZoneEdits {
    std::vector<ZoneDesc> added;
    std::map<std::string, ZoneDesc> changed;
    // The edits as zones.json text.
    std::string toJson() const;
    // Reads zones.json text; false (and `error`) when it is not valid.
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);
    [[nodiscard]] bool load(const std::string& file, std::string* error = nullptr); // a missing file is no edits
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const;
    // `desc` as the edits say it should be (by name); false when none apply.
    bool apply(ZoneDesc& desc) const;
    bool empty() const { return added.empty() && changed.empty(); } // no zone added or changed
};

} // namespace khy
