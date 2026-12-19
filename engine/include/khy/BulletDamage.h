#pragma once
// What a bullet (or a hammer blow, or a fragment) does to a rigid
// breakable, shared by every game and demo (Kees 2026-11-15: "we had the
// whole destruction demo built out and none of it is reflected here ...
// improvements for all, not just one demo"). Grew up in the destruction
// demo (task 132); now the showcase's guns, the destruction demo's guns and
// any game's use the same rules:
//
//   khy::PieceWear wear(breakables);             // once, next to a ScriptBreakables
//   khy::BulletHit hit = khy::bulletIntoBreakable(breakables, wear, rayHit.body, rayHit.point, dir, rayHit.normal,
//                                                 khy::Projectiles::rifle().mass, 850.0f);
//   if (hit.piece) { ... chips of hit.material ... }
//
// Two things happen where a bullet lands on a piece of a breakable:
//  1. its momentum works the joints round the spot (RigidBreakables::strike):
//     a few shots chip a brick loose, a burst cuts through planks;
//  2. the piece it hit wears (PieceWear): past its material's toughness x
//     its volume it crumbles into pieces a third its size, thrown off the
//     face it was hit on; too small to cut again, it goes to dust.
//
// Pure engine logic on khy::ScriptBreakables (Jolt); tests in
// tests/test_demolition.cpp and tests/test_bullet_damage.cpp.

#include "khy/RigidBreakables.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

class ScriptBreakables;

// J per m^3 a piece of `material` takes before it crumbles (0: never:
// steel, iron, the ground). Brick 5.5e5, concrete/asphalt 8e5, stone 9e5,
// wood 3e5, glass 1.5e5, ice 1.2e5, gravel 3e5.
float pieceToughness(const std::string& material);

// The piece of a breakable that `body` is, nearest `point`: false for a
// body no breakable owns (the ground, a plate, a crate).
bool breakablePieceAt(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk);

// Wear on pieces: each hit adds its energy to the piece it landed on;
// past the piece's toughness x its volume (x scale) it crumbles into
// pieces a third its size, cut from its own shape and thrown off the face
// it was hit on (ScriptBreakables::crumble); too small to cut again, it
// goes to dust. What is left over wears the pieces round it (a .50, a
// hammer driven on through).
class PieceWear {
public:
    explicit PieceWear(ScriptBreakables& breakables) : m_b(breakables) {} // breakables must outlive this
    float scale = 1.0f; // x how much a piece takes
    // The material of breakables made of one (glass panes, planks) and their crumbs.
    std::unordered_map<uint32_t, std::string> objectStuff;
    // The material of a piece.
    std::string materialOf(uint32_t object, uint32_t chunk) const;

    // A piece that broke and where.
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
    float worn(uint32_t object, uint32_t chunk) const; // J taken so far by a piece that hasn't broken (0 if none)
    void clear() { m_worn.clear(); } // forgets all wear

private:
    ScriptBreakables& m_b;
    std::unordered_map<uint64_t, float> m_worn; // (object << 32 | chunk) -> J taken so far
};

// What one bullet did to a breakable.
struct BulletHit {
    bool piece = false;          // it landed on a piece of a breakable
    uint32_t object = 0, chunk = 0;
    std::string material;        // what that piece is made of ("stone" when unknown)
    size_t jointsCut = 0;        // joints the strike broke
    std::vector<PieceWear::Broke> broke; // pieces that crumbled
};

// Tuning shared by every gun (the destruction demo's values, task 132).
struct BulletDamage {
    float jointShare = 0.35f;  // x the bullet's momentum that works the joints
    float strikeRadius = 0.2f; // m round the spot whose joints feel it
    float damage = 1.0f;       // x both (a panel's "damage")
};

// A bullet of `mass` kg at `speed` m/s landing at `point` on `body`, going
// `dir` (unit), on a face facing `normal`: the joints round the spot take
// its momentum and the piece wears its energy (0.5 m v^2). Nothing
// happens for a body no breakable owns (piece false). `strike` false: the
// joints are left alone (the caller strikes later, after the physics step,
// as the destruction demo does for bullets in flight).
BulletHit bulletIntoBreakable(ScriptBreakables& breakables, PieceWear& wear, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& dir,
                              const glm::vec3& normal, float mass, float speed, const BulletDamage& tuning = {}, bool strike = true);

} // namespace khy
