#pragma once
// Projectiles: bullets that fly, drop, hit, push, go through or bounce off.
//
// A bullet is too small and fast for the physics step (it would pass
// through a wall between two steps), so like most games we fly it
// ourselves: each step it moves along its velocity (gravity and air drag
// on it) and a ray along that move finds what it hits first in the
// khy::RigidWorld. Then, by what the hit body is made of (its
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
// breakable (khy::RigidBreakables::strike) or dent a plate (khy::Dents).
//
//   khy::Projectiles shots(world);
//   shots.onHit = [&](const khy::Projectiles::Hit& h) { decals.place(...); breakables.strike(...); };
//   shots.fire(muzzle, aim * 380.0f, khy::Projectiles::pistol());
//   // each step, after world.step():
//   shots.step(dt);
//
// A second physics world (FEMFX's soft and breakable objects, task 188):
// set otherCast and otherPush, and a bullet also stops in what that world
// holds, whichever is nearer along its flight, and hands it its momentum
// there (Hit::other, Hit::otherBody). Kees 2026-11-15: "a bullet also
// throws a physical object towards ... where it's shooting at".
#include "khy/Capabilities.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

struct MaterialInfo;

// How a material takes bullets. resistance: energy it soaks per metre the
// bullet goes through (J/m): a 9 mm pistol bullet (~500 J) gets through
// ~12 cm of soft wood, ~3 cm of brick, not through 1 cm of steel.
//
// Sheets (a container's steel, a car door, a cardboard box): set limitSpeed and the bullet goes through by the
// Recht-Ipson rule instead (Recht and Ipson 1963, "Ballistic Perforation Dynamics", J. Appl. Mech. 30(3) 384-390,
// https://doi.org/10.1115/1.3636566; the form v_r = a (v^p - v_bl^p)^(1/p) as Sun 2022 states it, eq. 3.7,
// https://arxiv.org/abs/2207.11314): through only faster than the limit speed v_bl, and out at
// v_r = a (v^p - v_bl^p)^(1/p), where a = m / (m + the plug it punches out) and p = 2 as in the paper. v_bl grows
// with how much wall is in the way per bullet width (limitSpeed x path / diameter), so a slanted hit, which has
// more wall to cross, loses more, and a small slow pellet never gets through. Tested against Jolt in the physics
// research (docs: research/impact-physics.md 8.3): 9 mm through a 2 mm container wall at 289 m/s, an airsoft BB stops.
struct ProjectileMaterial {
    float resistance = 15000.0f;     // J/m
    float ricochetBelow = 0.0f;      // degrees off the surface under which it bounces (0 = never)
    float bounce = 0.4f;             // share of the speed kept by a ricochet
    float maxThickness = 0.5f;       // m: thicker than this counts as solid (the far side isn't looked for)
    // m: a sheet this thick, however thick its collision is (a physics plate a few cm thick for a 2 mm steel wall),
    // and when the mesh has no inner face (most game art is one-sided: a ray back from beyond finds no far side).
    // 0 = as thick as the ray back measures, and no far side means solid. A slanted hit crosses thickness / cos(angle).
    float sheet = 0.0f;
    // m/s: the Recht-Ipson limit speed for a wall as thick as the bullet is wide (steel about 700). 0 = the
    // energy rule above (resistance).
    float limitSpeed = 0.0f;
    float density = 7850.0f;         // kg/m3: what the plug a bullet punches out weighs (limitSpeed only)
    float exponent = 2.0f;           // p (limitSpeed only): 2 in the paper, fits of real plates give 2 to 2.5
};

// Bullets that fly, drop, hit, push, go through or bounce.
class Projectiles {
public:
    // A kind of bullet: its mass, drag, damage and what it does on a hit.
    struct Type {
        float mass = 0.008f;         // kg
        float drag = 0.002f;         // 1/m: speed lost per metre per (m/s) (a = -drag v |v|)
        float minSpeed = 30.0f;      // m/s: slower than this it just drops (removed)
        float life = 4.0f;           // s
        int maxHits = 6;             // walls it may go through or bounce off
        float diameter = 0.009f;     // m: how wide it is (ProjectileMaterial::limitSpeed)
        // Task 187: an arrow (or a bolt): it goes through only with the energy it brings ACROSS the surface, glances off
        // a hard one (ProjectileMaterial::ricochetBelow > 0) it can't cut and sticks in a soft one (Hit::depth). The
        // energy rule (resistance) always, never the sheet's limitSpeed.
        bool arrow = false;
        float resistanceScale = 1.0f; // x ProjectileMaterial::resistance (a broad arrow head cuts, 0.25)
    };
    static Type pistol() { return Type{}; }                                             // ~9 mm, fired at ~380 m/s
    static Type rifle() { return Type{ 0.0095f, 0.0012f, 40.0f, 4.0f, 8, 0.00762f }; }  // ~7.62 mm, fired at ~850 m/s
    static Type pellet() { return Type{ 0.0035f, 0.006f, 20.0f, 2.0f, 2, 0.0084f }; }   // a shotgun pellet (00 buck)
    // A 30 g war arrow, shot at 45-70 m/s by a bow: drag 0.0024 /m (0.5 x air 1.2 x Cd 2 x 5e-5 m^2 / 0.03 kg: a fletched
    // shaft loses about a tenth of 70 m/s over 40 m), drops 3 m over 40 m; a 1.5 mm steel helmet (steelSheet) stops it
    // below about 55 m/s straight on, and below about 30 degrees off its surface at any speed.
    static Type arrow() { return Type{ 0.03f, 0.0024f, 2.0f, 10.0f, 3, 0.01f, true, 0.25f }; }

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
        float depth = 0.0f;          // m it went in, when it stuck (arrows: Type::arrow)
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

    explicit Projectiles(RigidWorld& world); // bullets fly and hit in `world`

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
    static ProjectileMaterial brick() { return { 15000.0f, 8.0f, 0.3f, 0.5f }; } // ricochets below 8 degrees
    static ProjectileMaterial concrete() { return { 25000.0f, 10.0f, 0.3f, 0.6f }; } // harder than brick
    static ProjectileMaterial steel() { return { 120000.0f, 30.0f, 0.5f, 0.1f }; } // the hardest here; glances off below 30 degrees
    static ProjectileMaterial glass() { return { 1500.0f, 0.0f, 0.2f, 0.05f }; } // easy to go through
    static ProjectileMaterial flesh() { return { 2500.0f, 0.0f, 0.2f, 0.6f }; } // a body
    // How a shared material takes bullets (khy/MaterialLibrary.h: bullet_resistance, bullet_limit, ricochet,
    // shell as the sheet, density for the plug), so a game tunes them with materials.define. An unknown id: brick().
    static ProjectileMaterial fromMaterial(const std::string& id);
    // The same from a material already found (an object's own, khy::MaterialTuning).
    static ProjectileMaterial fromMaterial(const MaterialInfo& m);
    // Sheets by the Recht-Ipson rule (limitSpeed): a 2 mm steel container wall, 1 mm aluminium, 5 mm cardboard,
    // 6 mm plastic. Tunable per game: they are only numbers.
    static ProjectileMaterial steelSheet() { return { 120000.0f, 30.0f, 0.5f, 0.1f, 0.002f, 700.0f, 7850.0f, 2.0f }; }
    static ProjectileMaterial aluminiumSheet() { return { 60000.0f, 20.0f, 0.5f, 0.1f, 0.001f, 450.0f, 2700.0f, 2.0f }; } // 1 mm
    static ProjectileMaterial cardboard() { return { 300.0f, 0.0f, 0.2f, 0.1f, 0.005f, 6.0f, 120.0f, 2.0f }; } // 5 mm
    static ProjectileMaterial plastic() { return { 2000.0f, 0.0f, 0.3f, 0.1f, 0.006f, 40.0f, 950.0f, 2.0f }; } // 6 mm

private:
    RigidWorld& m_world;
    std::vector<Shot> m_shots;
    uint32_t m_nextId = 1;
};

} // namespace khy
