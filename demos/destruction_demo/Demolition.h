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

#include <glm/glm.hpp>

#include <cstdint>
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

} // namespace kke_destruct
