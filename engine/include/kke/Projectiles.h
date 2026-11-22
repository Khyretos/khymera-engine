#pragma once
// Projectiles: bullets that fly, drop, hit, push, go through or bounce off.
//
// A bullet is too small and fast for the physics step (it would pass
// through a wall between two steps), so like most games we fly it
// ourselves: each step it moves along its velocity (gravity and air drag
// on it) and a ray along that move finds what it hits first in the
// kke::RigidWorld. Then, by what the hit body is made of (its
// BodyDesc::material, see ProjectileMaterial):
//  - it pushes the body (its momentum change, at the hit point: a light
//    crate jumps, a wall doesn't notice);
//  - it goes through if it has the energy for the thickness there (a ray
//    back from beyond finds the far side), slower and a little off line;
//  - it bounces off a hard surface hit at a shallow angle (a ricochet off
//    steel), losing most of its speed;
//  - otherwise it stops in it.
// Every hit is reported (onHit): where, how hard (energy), going in or
// coming out, so a game can mark the wall, knock chips off it, damage a
// breakable (kke::RigidBreakables::strike) or dent a plate (kke::Dents).
//
//   kke::Projectiles shots(world);
//   shots.onHit = [&](const kke::Projectiles::Hit& h) { decals.place(...); breakables.strike(...); };
//   shots.fire(muzzle, aim * 380.0f, kke::Projectiles::pistol());
//   // each step, after world.step():
//   shots.step(dt);
//
// A second physics world (FEMFX's soft and breakable objects, task 188):
// set otherCast and otherPush, and a bullet also stops in what that world
// holds, whichever is nearer along its flight, and hands it its momentum
// there (Hit::other, Hit::otherBody). Kees 2026-11-15: "a bullet also
// throws a physical object towards ... where it's shooting at".
#include "kke/Capabilities.h"
#include "kke/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace kke {

// How a material takes bullets. resistance: energy it soaks per metre the
// bullet goes through (J/m): a 9 mm pistol bullet (~500 J) gets through
// ~12 cm of soft wood, ~3 cm of brick, not through 1 cm of steel.
struct ProjectileMaterial {
    float resistance = 15000.0f;     // J/m
    float ricochetBelow = 0.0f;      // degrees off the surface under which it bounces (0 = never)
    float bounce = 0.4f;             // share of the speed kept by a ricochet
    float maxThickness = 0.5f;       // m: thicker than this counts as solid (the far side isn't looked for)
};

// Bullets that fly, drop, hit, push, go through or bounce.
class Projectiles {
// A kind of bullet: its mass, drag, damage and what it does on a hit.
public:
    struct Type {
        float mass = 0.008f;         // kg
        float drag = 0.002f;         // 1/m: speed lost per metre per (m/s) (a = -drag v |v|)
        float minSpeed = 30.0f;      // m/s: slower than this it just drops (removed)
        float life = 4.0f;           // s
        int maxHits = 6;             // walls it may go through or bounce off
    };
    static Type pistol() { return Type{}; }                                             // ~9 mm, fired at ~380 m/s
    static Type rifle() { return Type{ 0.0095f, 0.0012f, 40.0f, 4.0f, 8 }; }            // ~7.62 mm, fired at ~850 m/s
    static Type pellet() { return Type{ 0.0035f, 0.006f, 20.0f, 2.0f, 2 }; }            // a shotgun pellet

    // A hit: which shot, what body, where and how.
    struct Hit {
        uint32_t shot = 0;
        RigidWorld::BodyId body = RigidWorld::kNoBody;
        uint32_t material = 0;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}; // normal: out of the surface
        glm::vec3 velocity{0.0f};    // the bullet's, arriving
        glm::vec3 from{0.0f};        // where this stretch of its flight started (a tracer runs from here to point)
        float energy = 0.0f;         // J arriving
        float mass = 0.0f;           // kg, the bullet's (its momentum: mass * |velocity|)
        bool exit = false;           // coming out of the far side (point, normal are there)
        bool through = false;        // went through (on the entry hit)
        bool ricochet = false;
        bool stopped = false;        // stuck in it
        bool other = false;          // in the other world (otherCast): body is kNoBody, otherBody names it
        uint64_t otherBody = 0;
    };
    // One shot in flight: its id, position and velocity.
    struct Shot {
        uint32_t id = 0;
        glm::vec3 position{0.0f}, velocity{0.0f}, previous{0.0f};
        Type type;
        float age = 0.0f;
        int hits = 0;
        RigidWorld::BodyId ignore = RigidWorld::kNoBody; // the shooter
    };

    explicit Projectiles(RigidWorld& world);

    // The material of a body (by its BodyDesc::material id); default: brick-like.
    std::function<ProjectileMaterial(uint32_t material)> materialOf;
    // Or by where it hit (a breakable of several materials: the piece there); wins over materialOf.
    std::function<ProjectileMaterial(const RigidWorld::RayHit& hit)> materialAt;
    std::function<void(const Hit&)> onHit;
    float pushScale = 1.0f; // x the momentum handed to what is hit (games often exaggerate it)
    // Bullets hit loose rubble too (RigidWorld::raycastWithDebris): off,
    // they fly through it as characters walk through it.
    bool hitsDebris = false;
    // Bodies bullets fly through (true = pass): e.g. a game's purely
    // cosmetic chips and spent cases. Empty = none.
    std::function<bool(RigidWorld::BodyId)> passes;
    // The other world: its nearest hit from `from` along `dir` within
    // `reach` m (IPhysicsWorld::physicsRaycast does). Empty = none.
    std::function<IPhysicsWorld::Hit(const glm::vec3& from, const glm::vec3& dir, float reach)> otherCast;
    // Its push: the bullet's momentum (N s, times pushScale) at the point.
    std::function<void(const IPhysicsWorld::Hit& hit, const glm::vec3& impulse)> otherPush;

    // Fires a shot; returns its id.
    uint32_t fire(const glm::vec3& origin, const glm::vec3& velocity, const Type& type, RigidWorld::BodyId ignore = RigidWorld::kNoBody);
    // Moves all shots forward by dt seconds.
    void step(float dt);
    // Removes all shots.
    void clear() { m_shots.clear(); }
    // The shots in flight.
    const std::vector<Shot>& shots() const { return m_shots; }
    // How many shots were fired.
    size_t fired() const { return m_nextId - 1; }

    // Materials for the usual things (ids are the game's: pass them on as BodyDesc::material).
    static ProjectileMaterial wood() { return { 4000.0f, 0.0f, 0.3f, 0.5f }; }
    static ProjectileMaterial brick() { return { 15000.0f, 8.0f, 0.3f, 0.5f }; }
    static ProjectileMaterial concrete() { return { 25000.0f, 10.0f, 0.3f, 0.6f }; }
    static ProjectileMaterial steel() { return { 120000.0f, 30.0f, 0.5f, 0.1f }; }
    static ProjectileMaterial glass() { return { 1500.0f, 0.0f, 0.2f, 0.05f }; }
    static ProjectileMaterial flesh() { return { 2500.0f, 0.0f, 0.2f, 0.6f }; }

private:
    RigidWorld& m_world;
    std::vector<Shot> m_shots;
    uint32_t m_nextId = 1;
};

} // namespace kke
