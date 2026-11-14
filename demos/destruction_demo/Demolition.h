#pragma once
// The destruction demo's frame building and its demolition charges, apart
// from the module so the tests run the same building and the same charges
// with no window (tests/test_demolition.cpp).
//
//   kke_destruct::FrameBuilding b = kke_destruct::frameBuilding(4, 3, 3.0f, 1, 1.0f, false);
//   uint32_t id = breakables.makeStructure(kke::makeStructure(b.parts, b.materials, b.structureOptions), origin, b.options, colours, "demo");
//   std::vector<kke_destruct::Charge> charges = kke_destruct::implosionCharges(b, origin, 2, 0.15f);
//   // each step after the button: kke_destruct::fireDue(charges, sinceDetonate, breakables, { id }, power, &dust);

#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/ScriptBreakables.h"

#include "kke/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke_destruct {

// Concrete columns and slabs with brick between the outside columns (steel:
// steel columns with girders under the slabs). Every part touches the next
// face to face, so makeStructure bonds them. Laid out round (0, 0, 0), the
// ground floor's column feet at y = 0.
struct FrameBuilding {
    std::vector<kke::StructurePart> parts;
    std::vector<kke::RigidFracture::Material> materials;
    kke::StructureOptions structureOptions;
    kke::RigidBreakables::Options options;
    struct Column {
        glm::vec3 foot{ 0.0f }; // its foot, building space
        int floor = 0;
        bool inner = false;     // not on the outside: the core
    };
    std::vector<Column> columns;
    float storey = 3.25f; // floor to floor, m
};
FrameBuilding frameBuilding(int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel);

struct Charge {
    glm::vec3 at{ 0.0f }; // world
    float delay = 0.0f;   // s after the button
    bool fired = false;
};
// Three cuts up each column of the bottom `floors` storeys, as demolition
// crews do (a column cut once still stands on its stub); the core first,
// the outside `outerDelay` s later, all of it at once: it drops, not tips.
std::vector<Charge> implosionCharges(const FrameBuilding& b, const glm::vec3& origin, int floors, float outerDelay);

// Sets off the charges due `since` s after the button, all in one go (the
// building is one body of hundreds of pieces: rebuilt once, not per
// charge): every joint of the column pieces round each charge is cut, the
// blast throws the bits a little, and what it cut out goes to dust (centres
// to `dust`). Returns the charges that went off.
size_t fireDue(std::vector<Charge>& charges, float since, kke::ScriptBreakables& breakables, const std::vector<uint32_t>& objects, float power,
               std::vector<glm::vec3>* dust = nullptr, std::vector<glm::vec3>* fired = nullptr);

// The highest point of the building's pieces still there (world y): a
// building brought down well ends in a pile about a storey high.
float highestPiece(const kke::RigidBreakables& rb, uint32_t object);

// ---------------------------------------------------------------------
// The jackhammer's street and the wear that crumbles pieces (bullets,
// hammer blows, fragments), shared with tests/test_demolition.cpp so the
// test hammers the same street the same way.

// A stretch of street, 4 x 3 m: asphalt in small pieces on gravel on
// packed soil, the soil held by the ground, the rest only by their
// joints. Laid out round (0, 0, 0), the soil's underside at y = 0.
struct Street {
    kke::RigidFracture fracture;
    kke::RigidBreakables::Options options;
};
// What the street scene sets on its RigidBreakables (task 132c): at most
// this many loose bits (maxDebris; the oldest at rest go), and each loose
// bit asleep once it has been slow this long (restAfter), so the bits in
// the holes stop costing while the breaker works on.
constexpr size_t kStreetDebris = 200;
constexpr float kStreetRestAfter = 1.0f;
Street street();

// J per m^3 a piece of `material` takes before it crumbles (0: never:
// steel, the yard's ground).
float toughness(const std::string& material);

// The piece of a breakable that `body` is, nearest `point`: false for a
// body no breakable owns (the yard, a plate, a crate).
bool pieceAt(const kke::RigidBreakables& rb, kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk);

// Wear on pieces: each hit adds its energy to the piece it landed on;
// past the piece's toughness x its volume (x scale) it crumbles into
// pieces a third its size, cut from its own shape and thrown off the face
// it was hit on (ScriptBreakables::crumble); too small to cut again, it
// goes to dust. What is left over wears the pieces round it (a .50, a
// hammer driven on through).
class Wear {
public:
    explicit Wear(kke::ScriptBreakables& breakables) : m_b(breakables) {}
    float scale = 1.0f; // x how much a piece takes (the panel's "How much a piece takes")
    // The material of breakables made of one (glass panes, planks) and their crumbs.
    std::unordered_map<uint32_t, std::string> objectStuff;
    std::string materialOf(uint32_t object, uint32_t chunk) const;

    struct Broke {
        uint32_t object = 0;
        glm::vec3 centre{ 0.0f }; // world, where it was
        float left = 0.0f;        // J past what it took
        std::string material;
        bool dust = false;        // too small to cut: gone
    };
    // `energy` J into piece `chunk` of `object`, hit at `point` going `dir`
    // on a face facing `normal`. Appends every piece that broke to `broke`.
    void add(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal,
             std::vector<Broke>* broke = nullptr);
    // Crumbles a piece now (a grenade's or a charge's blast): pieces a
    // third its size thrown `push`. The new object's id, 0 if it can't.
    uint32_t crumble(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push);
    float worn(uint32_t object, uint32_t chunk) const;
    void clear() { m_worn.clear(); }

private:
    kke::ScriptBreakables& m_b;
    std::unordered_map<uint64_t, float> m_worn; // (object << 32 | chunk) -> J taken so far
};

// One blow of a breaker's chisel: from `from` along `dir` (down, for a
// road), reaching `reach` m. The chisel sees loose pieces too
// (RigidWorld::raycastWithDebris): a lump that came off still takes the
// next blows, so every stone the chisel sits on breaks. ~25 N s a blow
// (x power), driven ~10 cm in, works the joints under the lump it sits on;
// a lump with most of its joints gone lifts out; the piece under the
// chisel wears 450 J (x power) a blow.
struct Blow {
    bool hit = false;
    glm::vec3 point{ 0.0f }, normal{ 0.0f, 1.0f, 0.0f };
    kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
    uint32_t object = 0, chunk = 0; // 0: not a breakable (the yard)
    std::string material;
    std::vector<Wear::Broke> broke;
};
Blow hammerBlow(kke::RigidWorld& world, kke::ScriptBreakables& breakables, Wear& wear, const glm::vec3& from, const glm::vec3& dir, float reach,
                float power);

} // namespace kke_destruct
