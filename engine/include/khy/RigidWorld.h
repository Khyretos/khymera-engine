#pragma once
// Credit: uses Jolt Physics as a library (https://github.com/jrouwe/JoltPhysics, MIT), which Horizon Forbidden West and Godot 4 use too.

#include "khy/Cloth.h"
#include "khy/Hair.h"
#include "khy/Vehicle.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <string>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace khy {

class PhysicsBackend;
class BenchRecorder;
class ClothGpu;
struct RagdollDesc;
struct RagdollDrive;

// Rigid bodies, world collision and the character controller, on Jolt
// Physics (MIT; Horizon Forbidden West, Godot 4). Plain C++, no GPU, so
// unit tests and tools/physics_lab can drive it directly;
// RigidBodyModule is the engine module around it.
//
// Why a second physics engine: FEMFX (PhysicsModule) simulates deformable,
// breakable objects and costs ~0.15-0.2 ms per awake body per step on one
// core; a level's static collision, hundreds of rocks and debris pieces,
// and the players themselves need a rigid-body engine that costs a few
// microseconds per body (docs/SCALING.md). FEMFX stays for the hero objects.
class RigidWorld {
public:
    using BodyId = uint32_t;
    using CharacterId = uint32_t;
    static constexpr BodyId kNoBody = 0xffffffffu;
    // A HeightField sample that is not there (Jolt's cNoCollisionValue):
    // every triangle touching it is taken away, a hole (khy::Terrain::hole).
    static constexpr float kHeightHole = 3.40282347e+38f; // FLT_MAX

    // The physics backend is the one file set in engine/src/backends/<library>/ (docs/BACKENDS.md).
    // Core, every backend: bodies and their shapes, raycasts and boxes, contacts, step. Optional, asked with
    // supports(): ragdolls, joints, characters, cloth, hair, vehicles. A game that needs one checks first.
    enum class Feature : uint8_t { Ragdolls, Joints, Characters, Cloth, Hair, Vehicles };
    // True when this backend has that optional feature.
    bool supports(Feature feature) const;

    // How a body moves: fixed in place, driven by code, or pushed by physics.
    enum class Motion : uint8_t { Static, Kinematic, Dynamic };
    // The shapes a body can have.
    // DistanceMap: a moving body that touches on its real faces, holes and hollows kept, with no hand-made collision
    // shapes (khy/DistanceMap.h): `points` and `indices` are a closed mesh. Against another DistanceMap body, boxes,
    // balls and convex hulls it is exact to its faces; against every other shape it answers as its convex hull.
    // Static or Kinematic it is a plain Mesh. For shapes with dents or holes (a ring, a cup, a chair); a crate or a
    // plank is already exact as a ConvexHull and cheaper that way. No `scale` (the body is not made).
    // Automatic: "physics on" with nothing to choose. `points` and `indices` are the model; the engine picks, once,
    // when the shape is built: standing still its exact faces (Mesh); moving and filling at least 90% of its wrap
    // (a crate, a barrel) its ConvexHull, which is then the model itself; moving with dents or holes and closed, a
    // DistanceMap; moving and not closed its ConvexHull, because inside and outside are not defined there
    // (research/contact-theory.md, sections 13 to 16).
    enum class Shape : uint8_t { Box, Sphere, Capsule, ConvexHull, Mesh, HeightField, Compound, DistanceMap, Automatic };

    // Everything needed to make a body: shape and size, motion, material, start position and speed.
    struct BodyDesc {
        Shape shape = Shape::Box;
        glm::vec3 halfExtents{0.5f};         // Box
        float radius = 0.5f;                 // Sphere, Capsule
        float halfHeight = 0.5f;             // Capsule: half the cylinder part (along Y)
        std::vector<glm::vec3> points;       // ConvexHull points / Mesh vertices (body space)
        std::vector<uint32_t> indices;       // Mesh triangles (Static/Kinematic; Dynamic only with exactMoving)
        // Mesh + Dynamic: keep the exact triangles while it moves (mass and inertia from its hull) instead of the hull.
        // Measured in tests/test_collision_shapes.cpp: it costs more per contact, and two moving meshes never touch each
        // other (Jolt has no mesh-against-mesh test), so keep it for experiments; Compound pieces are the way to move a
        // hollow thing (docs/PHYSICS.md, "Why collision shapes aren't the render mesh").
        bool exactMoving = false;
        // Compound: one convex hull per part (body space), glued into one
        // body: a breakable's pieces while they still hold together
        // (khy::RigidBreakables). Mass and inertia from all of them. At most 4096.
        std::vector<std::vector<glm::vec3>> parts;
        // A Compound's primitive parts, with or instead of `parts`: boxes, balls and capsules each placed in body space,
        // cheaper to touch than the same shape as a hull (no support-point walk; the Kontact bench G806 and the shape cook
        // khy/ShapeCook.h give a model's collision as boxes). Not with partRefs.
        struct Primitive {
            Shape shape = Shape::Box;          // Box, Sphere or Capsule
            glm::vec3 centre{0.0f};            // in body space
            glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3 halfExtents{0.5f};       // Box
            float radius = 0.5f;               // Sphere, Capsule
            float halfHeight = 0.5f;           // Capsule: half the cylinder part, along its own y
        };
        std::vector<Primitive> primitives;
        // Compound, instead of parts: each part's points by pointer (kept alive by the caller during add()) and a key
        // that names that part's hull for good (a breakable's piece never changes shape). The hulls are then found
        // again by key, not by hashing and comparing their points, and the points aren't copied or kept (CB soak
        // 2026-11-26: a house of 1 300 pieces of ~1 200 points each was copied, hashed and compared on every hit,
        // 4.7 ms, and every piece's points were kept for good). Keys must differ between any two different hulls.
        std::vector<const std::vector<glm::vec3>*> partRefs;
        std::vector<uint64_t> partKeys;
        // ConvexHull: a key that names this hull for good, the same keys as partKeys (G468). A key seen before (as a
        // compound's part or a hull) gives its hull at once, nothing built: a breakable's piece flying off on its own
        // takes the hull it already had in the whole. With a key the points may come as partRefs[0] instead of points
        // (not copied). 0 = no key: the hull is built from points, as before.
        uint64_t hullKey = 0;
        float hullRadius = 0.01f;            // ConvexHull / Compound: rounding of the hulls' corners (m)
        int mapCells = 32;                   // DistanceMap: cells along the map's side (8..128); 32 = 128 KB per model
        // DistanceMap: extra points on faces wider than this (m), so a big flat face still feels a corner pressed
        // into its middle. 0 = the mesh's own corners only (enough when its faces are small).
        float mapPointSpacing = 0.0f;
        // HeightField (Static only; khy::Terrain): heightSamples^2 heights, row-major
        // (z * heightSamples + x), sample (x, z) at position + (x * heightSpacing, h, z * heightSpacing).
        // Each cell splits on the diagonal (x, z)-(x+1, z+1), as Terrain::heightAt does.
        // kHeightHole samples make holes.
        std::vector<float> heights;
        uint32_t heightSamples = 0;
        float heightSpacing = 1.0f;
        Motion motion = Motion::Dynamic;
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 velocity{0.0f}, angularVelocity{0.0f};
        float density = 1000.0f;             // kg/m^3 (mass from the shape's volume)
        float mass = 0.0f;                   // kg; > 0 overrides density (inertia still from the shape)
        float friction = 0.6f, restitution = 0.1f;
        // Gravity times this for this body alone (1 = the world's; Jolt's gravity factor, Unity's Rigidbody gravity scale):
        // rubble that falls a little faster than real reads heavy at a game's camera distance (KD, Kees 2026-12-05:
        // "feel less floaty").
        float gravity = 1.0f;
        // How fast spinning dies out by itself, per second (0.05 = 5% a second, Jolt's own; Godot's angular_damp, Unity's
        // angularDamping). Below 0 = automatic: 0.05, and 2 for a moving Shape::Sphere. A true ball has no rolling
        // resistance and rolls on for ever on a flat floor (balls in a game's yard still crept at 0.05 to 0.18 m/s after
        // 19 s on Kees's PC, 30 Nov 2026). A rolling ball slows at 2/7 of its spin loss (the rest of its motion is not
        // spin), so at 2 a ball kicked at 3 m/s rolls about 5 m and lies still within 8 s. Set 0 to 0.05 for a ball that
        // should keep rolling (a marble run).
        float spinLoss = -1.0f;
        uint32_t material = 0;               // game-defined id, reported in contacts (sounds, effects)
        bool clothOnly = false;              // seen only by cloth: a moving mannequin's arms, a cape's body proxy
        bool debris = false;                 // falling rubble (not Static): lands on the level, bodies and other debris (unless
                                             // Settings::crumbsTouchCrumbs is off), but
                                             // characters pass through it and rays and overlap queries don't see it
        // Mesh / ConvexHull / DistanceMap / Automatic only: a name for these points (a model, "farm/SM_Fence_01"). The first body with a key
        // builds its shape; later bodies with the same key reuse it and ignore their own points, so a prop placed
        // 60 times costs one build (docs/OPTIMIZATION.md #48). The points must then be in the model's own space,
        // placed by position, rotation and scale. Empty = a shape of its own, as before.
        std::string shareKey;
        glm::vec3 scale{1.0f};               // any shape: scaled after it is built (negative = mirrored; Mesh only)
        // Collision layers (a game's names for up to 32 bits, game.json "collisionLayers"; docs/PHYSICS.md "Collision layers"):
        // two bodies touch only when each is on a layer the other collides with. The defaults (on layer 1, collides
        // with all) touch everything, as bodies always did.
        uint32_t layers = 1u;
        uint32_t collidesWith = ~0u;
    };
    // True when two bodies with these layers touch (BodyDesc::layers, collidesWith).
    static bool layersTouch(uint32_t layersA, uint32_t withA, uint32_t layersB, uint32_t withB) {
        return (layersA & withB) != 0 && (layersB & withA) != 0;
    }

    // The world's settings: threads, body limit, gravity and the step rate.
    struct Settings {
        // The physics backend by name (khy/PhysicsBackend.h); empty: KHY_PHYSICS, else the build's default.
        std::string backend;
        int threads = -1;                    // worker threads; -1 = cores - 1 (at least 1), 0 = none
        uint32_t maxBodies = 65536;          // also the room for touches: as many contacts and four times as many pairs (web: a quarter)
        glm::vec3 gravity{0.0f, -9.81f, 0.0f};
        float contactReportSpeed = 0.5f;     // m/s: slower impacts aren't reported
        // Collision steps per 1/60 s of step(). 0 = one, as always. 2 keeps fast bodies from sinking centimetres into
        // thin things between two steps (a pile of 1 000 rings came to rest with 2 and did not with 1), for about
        // one and a half times the cost.
        int stepsPerFrame = 0;
        // How far (m) two touching bodies may move against each other before their touch is found again; until then
        // the remembered touch is used. Jolt's own is 0.001 with 2 degrees of turning; 0.005 (with 10 degrees) made
        // piles of DistanceMap bodies 2 to 3 times cheaper and calmer. The turning allowed grows with it.
        float contactMemory = 0.001f;
        // How deep (m) two bodies may sit in each other before they are pushed apart. Jolt's own is 0.02: cheap and
        // calm, and in a pile half of the touching pairs then end more than 5 mm inside each other. 0.001 with
        // stepsPerFrame 2 ended a pile of 1 000 with no pair deeper than 7 mm; tighter without the second step and
        // the pile does not come to rest (research/contact-theory.md, section 14).
        float overlapAllowed = 0.02f;
        // The fastest (m/s) two bodies that sit in each other are pushed apart (face on face; a single touch point, a
        // ball's, a quarter of it). Jolt moves them apart, it doesn't speed them up, but by up to 4 cm a touch point a push
        // round: with 6 push rounds (KD) a prop jammed into a wall could be moved tens of cm in one step, through thin
        // walls, so things placed snugly inside a house shot out of it (Kees 19 Dec) [theory]. A cap lets an overlap come
        // apart over a few frames (3 m/s: 5 cm a frame at 60 fps). 0 = Jolt's own (no cap). KHY_PUSH_OUT_SPEED=<m/s>
        // overrides; game.json "physics": {"pushOutSpeed": 3}. Off by default (r4): a world-wide cap changed how rubble
        // settles (a chisel's dug street stayed more awake: gate 687481d56, 123 vs under 120), so a game turns it on.
        float pushOutSpeed = 0.0f;
        // A touch that starts this deep (m) while the two barely move (a thing placed or spawned inside another, not
        // a fast hit) is kept for takeDeepOverlaps, so a tool can say which two overlap. 0 = none kept.
        float overlapReportDepth = 0.03f;
        // Rounds the solver takes each step. Speed rounds settle who pushes whom (Jolt: 10); push rounds move
        // overlapping bodies apart (Jolt: 2). A piece jammed between heavy neighbours is pushed into one while being
        // pushed out of another: more push rounds let that settle (KD wreck on the PC, 2026-12-01: 6 push rounds,
        // no pair over 50 mm any more, same cost). 0 = Jolt's own. A game sets it in game.json "physics".
        int solverSpeedRounds = 0;
        int solverPushRounds = 0;
        // A character that has stood still for half a second no longer leans on or pushes sleeping bodies (they
        // stay asleep under and around it); walking, jumping or landing wakes them as always. true = as before:
        // a standing character keeps everything it touches awake (a player standing in rubble: the whole heap).
        bool standingCharactersWakeSleepers = false;
        // The still part of a heap rests early. Bodies that touch fall asleep only all together, so a heap of 600 is
        // solved in full until its last piece lies still, though after 3 s nine in ten already do. With this on, a
        // loose body that has been still for half a second is held still while its neighbours move on: it is no
        // longer solved, and what lies on it lies on it as on the floor. It is let go at once when something that
        // touches it moves faster than 15 cm/s there, when something fast is about to reach it, when a thing that
        // touched it leaves or is removed, when a character walks into it or lands on it, and by every call that
        // moves it. Once nothing awake has touched it for a second it is an ordinary sleeping body again. A body
        // with a joint is never held. Off by default: a trial (research/contact-theory.md, section 43).
        // KHY_STILL_PARTS_REST=0/1 overrides it.
        bool stillPartsRest = false;
        // Whether rubble (debris bodies: crumbs, and single pieces thrown fast until they land) touches other rubble.
        // Off: crumbs pass through crumbs, so a heap of them costs no pairs among themselves; they still land on the
        // floor and on solid pieces as before. On by default (G470); games turn it off in
        // game.json "physics": {"crumbsTouchCrumbs": false} (Game settings > Breaking). KHY_CRUMBS_TOUCH_CRUMBS=0/1 wins.
        bool crumbsTouchCrumbs = true;
        float stillPartsRestAfter = 0.5f; // s a body is still before it is held
        // A body pressed into another deeper than overlapAllowed plus this is not held yet: it is still being pushed
        // out, and held now the overlap would stay. Smaller: fewer overlaps left, less saved (pile of 600 exact
        // shapes, pairs over 2 mm / ms a step: off 64 / 15.3; 0.3 mm 66 / 5.5; 1 mm 86 / 4.3; no limit 115 / 3.8).
        float stillPartsRestPressedIn = 0.001f;
        // DistanceMap bodies (khy/DistanceMap.h). mapOnePlane: the touching points of one pair become one flat patch
        // with one shared direction. Off (the default): every point is its own contact with its own direction. One
        // plane was the first rule and is cheaper for the solver, but two spots that push different ways (a cup's rim
        // on another rim) get a direction that is right for neither, and thin walls hook through each other: of 100
        // throws at 8 m/s 2 ended hooked with it and none without (research/contact-theory.md, section 21).
        // mapGapRule: before two bodies touch only their nearest point counts.
        bool mapOnePlane = false;
        bool mapGapRule = true;
        // Cloth lies on a DistanceMap body's real faces, so a sheet sinks into a bowl and through a ring; cheaper
        // than the hull and than a static mesh (research/contact-theory.md, sections 40 and 40b). false: on its
        // hull, as before 2026-12-01.
        bool mapClothOnFaces = true;
        // While Full cloth is being kept from going through cloth, each
        // physics step is cut in this many so the protection runs between
        // the cloth solver's sub-steps (docs/CLOTH.md). 1 = never: cheaper,
        // but layers pressed together by a solid work through each other.
        int clothSubsteps = 6;
        // Between those sub-steps, look only near where the last passes
        // pushed or undid something (and the patches next to it): a
        // flapping cape or a heap has that in well under 1% of its
        // vertices, and the whole cloth is still searched after every step,
        // so nothing that crosses is left crossed. false = search all of it
        // between sub-steps too (docs/CLOTH.md, "Sub-steps where it matters").
        // KHY_CLOTH_FOCUS=0/1 overrides it.
        bool clothSubstepFocus = true;
        // Fewer sub-steps than clothSubsteps once all the cloth lies still
        // (a quarter second with nothing undone and nothing moving more
        // than half the thinnest cloth's thickness between two passes): 3
        // is the count to try, 2 lets a shirt's armpit cross again. Cloth
        // falling, landing or blown about keeps all the sub-steps, and the
        // first crossing at this count ends it until the cloth has slept
        // or half a minute has passed. 0 (the default) or more than half
        // of clothSubsteps = always clothSubsteps: it saves about a tenth
        // on a bed and is a trade (docs/CLOTH.md, "Fewer sub-steps at
        // rest"). KHY_CLOTH_REST_SUBSTEPS overrides it.
        int clothRestSubsteps = 0;
        // TRIAL, off (task 134): as drawn (clothPositions), Full cloth laid
        // onto what it lies on. Simulated, a vertex keeps its thickness off
        // a solid or another layer, which shows as a gap between sheets
        // drawn with no thickness (the bed: 16, 13 and 7 mm). On, the drawn
        // layers lie 1.5 mm apart and the simulation is the same, but the
        // drawn layers cross each other where they fold (a bed: 522 edges),
        // so it stays off until the cloth round that fixes that
        // (docs/CLOTH.md). KHY_CLOTH_REST_DRAWN=0/1 overrides it.
        bool clothRestDrawn = false;
    };

    // What a ray found: whether it hit, which body, where, the surface's direction and the distance.
    struct RayHit {
        bool hit = false;
        BodyId body = kNoBody;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
        float distance = 0.0f;
        uint32_t material = 0;               // BodyDesc::material of the body hit (audio occlusion)
        bool backFace = false;               // the ray met the surface from behind (normal is turned to face the ray anyway)
    };

    // A new contact between two bodies (or a body and a character's
    // push): for impact sounds, particles, damage.
    struct Contact {
        BodyId a = kNoBody, b = kNoBody;
        glm::vec3 point{0.0f}, normal{0.0f};
        float speed = 0.0f;                  // approach speed along the normal, m/s
        uint32_t materialA = 0, materialB = 0;
    };

    // Two bodies found sitting in each other deeper than Settings::overlapReportDepth when their touch began, while
    // barely moving against each other: placed or spawned overlapping (takeDeepOverlaps).
    struct DeepOverlap {
        // The two bodies.
        BodyId a = kNoBody, b = kNoBody;
        // Where, on a.
        glm::vec3 point{0.0f};
        // How deep, m.
        float depth = 0.0f;
    };

    // What a character controller is made of: size, slope and step limits, speed, start position.
    struct CharacterDesc {
        float radius = 0.3f;
        float height = 1.8f;                 // total, feet to head
        float maxSlopeDegrees = 50.0f;       // steeper = a wall
        float stepUp = 0.35f;                // stairs
        float mass = 70.0f;
        float pushStrength = 400.0f;         // N: how hard it can push dynamic bodies
        // Loose bodies up to this mass (kg) the legs walk into are kicked along the walk (rubble that
        // reacts to the feet); heavier ones are stepped onto or climbed. 0: never kicked.
        float kickMass = 25.0f;
        // Walking up a slope (or the round bottom riding a step's edge) keeps the walking speed across
        // the ground instead of losing the part the slope turns upward, like Godot's floor_constant_speed.
        // Without it a run up stairs stalls to half speed after every step and surges on the tread.
        bool constantFloorSpeed = true;
        glm::vec3 position{0.0f};            // feet
        // Task 181b: solid to the other characters that say so too (players in co-op: two
        // bodies never pass through each other, and one that starts inside another is pushed
        // out). Off by default: crowds and replayed inputs keep stepping on their own.
        bool solidToCharacters = false;
        // G540: Jolt's enhanced internal edge removal. Walking over loose rubble or the seams between concrete slabs
        // the capsule hits the inner edges between touching shapes as if they were walls (a frame at a third of its
        // speed, then stepped up and shot on). On, those ghost contacts are dropped. Costs a little per contact.
        bool smoothEdges = false;
        // G540 (Kees 13 Dec: "big pieces are stepped over or on, smaller pieces can be kicked away"): loose pieces at
        // most passMass kg and passHeight m high don't hold the capsule back. It walks through them, so it neither
        // stops nor steps up onto them, and the feet kick them away (passKick; kickLoosePieces is then not used).
        // Heavier or higher ones stay solid: stepped onto or over. 0: off (every piece is solid).
        float passMass = 0.0f;
        float passHeight = 0.16f;
        // How hard the feet kick the pieces walked through (r3, Kees 13 Dec: kicked pieces "look a lot more fun and
        // interactive"): 1 = as kickMass's kick (along the walk and to the side, a little lift, a tumble); 0 = only pushed
        // aside along the ground. The walk never stops for them either way.
        float passKick = 1.0f;
        // Cloth and hair feel the character's capsule (walking into a curtain pushes it aside). False for a
        // character that wears cloth of its own: the capsule is wider than the body and squeezes a shirt off it
        // within seconds; give its body to the cloth as clothOnly bodies instead (docs/KONTACT.md).
        bool clothFeelsIt = true;
    };
    // What a character is asked to do this step: the speed to move at, whether to jump, to crouch.
    struct CharacterInput {
        glm::vec3 move{0.0f};                // desired horizontal velocity, m/s (y ignored)
        // Jump on the next physics step. A jump set between two steps is
        // kept until a step takes it, even if the caller sets a new input
        // without it in the meantime (a 144 Hz frame often has no 60 Hz
        // step: the jump would be lost while the jump animation plays).
        bool jump = false;
        float jumpSpeed = 5.0f;
        // Jump even when the controller isn't standing on ground this
        // step: the caller has already decided a jump is allowed (coyote
        // time just after running off an edge, a kerb it snaps down to).
        // The fall so far is replaced by the jump, not added to it.
        bool jumpInAir = false;
        // In the air, how fast the horizontal velocity blends toward `move`
        // (per second). The default steers a little; a very large value
        // hands air control to the caller, who then sends the exact
        // horizontal velocity it wants (khy::Locomotion does).
        float airSteer = 10.0f;
        // In the air, gravity times this (1 = the world's): a jump that falls faster than it rises
        // feels weighty (khy::Locomotion::Settings::fallGravity). On the ground it does nothing.
        float gravityScale = 1.0f;
    };

    RigidWorld();
    // A world with these settings (gravity, cloth substeps, character tuning); the default constructor uses Settings{}.
    explicit RigidWorld(const Settings& settings);
    ~RigidWorld();
    RigidWorld(const RigidWorld&) = delete;
    RigidWorld& operator=(const RigidWorld&) = delete;

    // Makes a body and returns its id.
    BodyId add(const BodyDesc& desc);
    // Takes a body out of the world.
    void remove(BodyId body);
    // The same, without waking what lay on it: for a body replaced by its pieces in the same place (a breakable that
    // splits, whose new bodies wake whatever they touch) or a resting crumb trimmed to keep a debris budget. remove() wakes the slab over the body's top so nothing is
    // left asleep in mid-air; doing that at every split kept a hammered street far more awake (Demolition test).
    void removeWithoutWaking(BodyId body);
    // Takes a body out of the world but keeps it (in = false), or puts it back (true): nothing hits it while it is
    // out, and exists() says false. False when there is nothing to change.
    bool setInWorld(BodyId body, bool in);
    // Many at once (a level taken down): one pass in the physics engine instead of one per body.
    // Unknown ids and repeats are skipped.
    void remove(std::span<const BodyId> bodies);
    // How many bodies are in the world now, static ones included (characters and cloth not counted).
    size_t bodyCount() const;
    // Settings::overlapAllowed while the world runs: how deep (m, 0 to 0.05) two bodies may sit in each other before
    // they are pushed apart. 0.001 keeps a pile or a broken wall's rubble within a few millimetres; the default 0.02
    // is cheaper and calmer (research/contact-theory.md, sections 14 and 31d). Takes effect from the next step.
    void setOverlapAllowed(float metres);
    // How far bodies may sink into each other before they are pushed apart, in metres.
    float overlapAllowed() const;
    // Settings::pushOutSpeed while the world runs: the fastest (m/s) bodies sitting in each other are pushed apart
    // (0 = Jolt's own, no cap). Takes effect from the next step.
    void setPushOutSpeed(float metresPerSecond);
    // The cap on how fast overlapping bodies are pushed apart, m/s (0: none).
    float pushOutSpeed() const;
    // Deep start overlaps (DeepOverlap) found since the last call, at most 256, each pair once while it touches.
    std::vector<DeepOverlap> takeDeepOverlaps();
    // Settings::crumbsTouchCrumbs while the world runs: whether rubble touches rubble. Pairs already touching keep
    // touching until they part; new pairs follow it from the next step.
    void setCrumbsTouchCrumbs(bool touch);
    // Whether rubble touches rubble now (KHY_CRUMBS_TOUCH_CRUMBS wins over what was set).
    bool crumbsTouchCrumbs() const;
    // Settings::solverSpeedRounds and solverPushRounds while the world runs: the rounds the solver takes each step
    // (speed 2 to 64, push 1 to 32; Jolt's own are 10 and 2; 0 leaves that one as it is). Six push rounds freed the
    // pieces jammed 50 to 95 mm into each other in a wreck at no measurable cost (research/contact-theory.md,
    // section 38n). Takes effect from the next step.
    void setSolverRounds(int speed, int push);
    // How many speed rounds the solver takes a step.
    int solverSpeedRounds() const;
    // Settings::stepsPerFrame while the world runs (1 to 8; 0 = one). Thin hollow things thrown at 20 m/s and more (a cup
    // into a cup) passed through about 1 throw in 100 with 2 steps, none with 4 (research/contact-theory.md section 59);
    // each step costs about as much as the first. Takes effect from the next step.
    void setStepsPerFrame(int steps);
    // How many physics steps a frame takes (0: by the frame time).
    int stepsPerFrame() const;
    // How many push (position) rounds the solver takes a step.
    int solverPushRounds() const;
    // A look inside the touch test of an exact shape (a Shape::DistanceMap body, or a Shape::Automatic one that chose
    // it): what each of its surface points does right now against the exact shapes near it. For pictures and for
    // tuning; a game has no use for it. The points come in the shape's own order, so the list keeps its meaning from
    // frame to frame. false: the body has no exact shape (`out` is left empty).
    struct TouchViewPoint {
        // What the solver did with the point this step.
        enum class State : uint8_t {
            Skipped, // never asked: its whole group was too far
            Read,    // asked, too far to matter
            Near,    // within reach, but does not count (not touching and not closing in)
            Touch,   // counts: handed to the solver
        };
        glm::vec3 at{0.0f};  // world
        glm::vec3 out{0.0f}; // Near and Touch: the way out of the other body there
        float gap = 0.0f;    // m to the other body's faces (negative: inside); Skipped: 0
        State state = State::Skipped;
    };
    // The points the last step asked about for `body` against exact shapes, into `out` (TouchViewPoint).
    bool touchView(BodyId body, std::vector<TouchViewPoint>& out) const;
    // Presses a ball-shaped dent into a body with an exact shape (Shape::DistanceMap, or Automatic that chose it):
    // what a hit leaves in metal. In place, one comparison per map cell near the ball (tens of millionths of a
    // second; baking the shape again is a tenth of a second and more), and the body's surface points in the ball
    // move to the dent's floor. Exact-shape bodies, boxes and cloth feel the dent; other shapes still meet the
    // body's wrap. `centre` world, m. False: not such a body, its shape is shared with another body (give it no
    // shareKey), or the ball does not reach it. Call it between steps. It and what touches it wake.
    bool dent(BodyId body, const glm::vec3& centre, float radius);
    // How many bodies are held still now (Settings::stillPartsRest); 0 with the setting off.
    size_t heldBodyCount() const;
    // Shapes kept for BodyDesc::shareKey; they live as long as the world (a reloaded scene reuses them).
    size_t sharedShapeCount() const;
    size_t partHullCount() const;     // compound parts' hulls kept for reuse (a breakable rebuilt after a break builds no new ones)
    // Convex hulls built since the world was made (any shape that needs one, any thread): a break that reuses its pieces' hulls
    // builds none (G468).
    size_t hullBuildCount() const;
    // Builds the hulls of these parts that are not known yet (by key, BodyDesc::hullKey/partKeys), on worker threads,
    // and keeps them: a later add() of a body or compound with those keys builds nothing. Same radius and density as
    // the bodies will ask for. Returns how many were built. Main thread (the parts' points only read).
    size_t prepareHulls(const std::vector<const std::vector<glm::vec3>*>& parts, const std::vector<uint64_t>& keys, float hullRadius, float density);
    // True when add(desc) would reuse a shape (desc.shareKey already built): the caller can skip gathering its points.
    bool hasSharedShape(const BodyDesc& desc) const;
    void forgetSharedShapes(); // bodies keep theirs; only the next add of a key builds anew
    // Shapes built off the main thread (ENG-F64, docs/SCENES.md "Streaming"): the slow part of adding a static mesh (its triangle tree) or
    // a hull is making the shape. buildShape(desc) makes the shape of a BodyDesc with a shareKey and a Mesh or ConvexHull shape (desc.points and
    // desc.indices filled, nothing else read) WITHOUT touching the world: call it from any thread, several at once. Null when the desc is not
    // one of those or the backend cannot. adoptShape(desc, shape) (the main thread) files that shape under desc.shareKey, so the next add()
    // with the key reuses it and builds nothing; false when the key is already known (the shape is dropped) or the shape is not this backend's.
    std::shared_ptr<const void> buildShape(const BodyDesc& desc) const;
    // Files a shape from buildShape() under desc.shareKey (main thread); see above.
    bool adoptShape(const BodyDesc& desc, const std::shared_ptr<const void>& shape);
    // After adding many static bodies (a scene load): rebuilds the broad phase tree in one go
    // instead of letting it settle over the next steps. Jolt's advice for level loads.
    void optimizeBroadPhase();
    // A hash of every moving body's place, turn and speed, bit for bit, in
    // body order (replay state checks, Module::stateHash). Two worlds that
    // ran the same steps from the same start give the same number.
    uint64_t stateHash() const;
    // The level's collision as triangles, world space, wound counter-clockwise
    // seen from outside: every Static body's shape (boxes, meshes, hulls,
    // terrain), not cloth-only ones. What a navmesh is built from
    // (Lua nav.build). Appends; returns the triangles added, at most `maxTriangles`.
    size_t staticTriangles(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, size_t maxTriangles = 4'000'000) const;
    // How many bodies are awake now (moving, not asleep, not static).
    size_t activeBodyCount() const;
    // The bodies that are moving or just woke (not asleep, not static): what trigger areas track.
    std::vector<BodyId> activeBodies() const;
    glm::vec3 gravity() const; // m/s^2, world axes (Settings::gravity)
    // True while the body is awake (moving or just woken); false asleep or static.
    bool isActive(BodyId body) const;
    bool exists(BodyId body) const; // still in the world (not removed; a stale id says false)

    // Where the body is.
    glm::vec3 position(BodyId body) const;
    // How the body is turned.
    glm::quat rotation(BodyId body) const;
    // The body's position and turn as one matrix.
    glm::mat4 transform(BodyId body) const;
    // How fast and which way the body moves, in metres a second.
    glm::vec3 velocity(BodyId body) const;
    // The velocity of the body's material at a world point (spin included).
    glm::vec3 pointVelocity(BodyId body, const glm::vec3& worldPoint) const;
    glm::vec3 centerOfMass(BodyId body) const; // world
    float mass(BodyId body) const;             // kg; 0 for static and kinematic bodies
    // Sets how fast and which way it moves, m/s.
    void setVelocity(BodyId body, const glm::vec3& v);
    glm::vec3 angularVelocity(BodyId body) const; // rad/s, world axes
    // Sets its spin, rad/s, world axes.
    void setAngularVelocity(BodyId body, const glm::vec3& w);
    // Stops it and puts it to sleep now (it wakes again when something
    // awake touches it or it is pushed).
    void sleep(BodyId body);
    // A push (N*s) at a world point: the heavier it is, the less it moves; off centre it also spins. Wakes it.
    void addImpulse(BodyId body, const glm::vec3& impulse, const glm::vec3& worldPoint);
    // A velocity change whatever the mass (blasts, punches); wakes it.
    void addVelocity(BodyId body, const glm::vec3& deltaVelocity);
    // Kinematic bodies: move there over the next step (pushes things).
    void moveKinematic(BodyId body, const glm::vec3& position, const glm::quat& rotation, float dt);
    // Dynamic <-> kinematic (a network client shows the server's bodies
    // as kinematic: they push the local player but follow the server).
    // Static bodies can't change.
    void setMotion(BodyId body, Motion motion);
    // Falling rubble <-> solid (BodyDesc::debris): a broken piece that came to rest becomes solid, so
    // characters stand on it and step over it and rays (a pick-up, a tool) see it. Static bodies can't change.
    void setDebris(BodyId body, bool debris);
    // True while it is falling rubble (setDebris).
    bool isDebris(BodyId body) const;
    // How a body's surface feels and what it collides with (BodyDesc friction, restitution, material, layers and
    // collidesWith): the editor's Inspector shows them and changes them while the game runs. Its mass stays: that
    // follows from its shape and density when it is made.
    struct Surface {
        float friction = 0.6f, restitution = 0.1f;
        uint32_t material = 0;
        uint32_t layers = 1u, collidesWith = ~0u;
    };
    Surface surface(BodyId body) const; // a body that isn't there: the defaults
    void setSurface(BodyId body, const Surface& s); // sets a body's friction, bounce and material now
    // Straight there, no sweep (teleport; kinematic bodies after a jump).
    void setTransform(BodyId body, const glm::vec3& position, const glm::quat& rotation);
    // Makes a box body this big now (half the width, height and depth, each at least 1 cm); a dynamic body keeps its density, so its mass
    // follows the size. False when the body is not a box or is not there.
    bool setBoxHalfExtents(BodyId body, const glm::vec3& halfExtents);
    // The same for a sphere body: its radius (at least 5 mm). False when the body is not a sphere or is not there.
    bool setSphereRadius(BodyId body, float radius);

    // Closest hit, front or back face; the normal faces the ray's origin.
    RayHit raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const;
    // The same, through every body `accept` says no to (e.g. only the
    // static level: a network host checking a player's path,
    // khy/net/WorldMoveCheck.h). Called with the body and its motion, while the
    // body is locked: of the world, `accept` may ask only that body's mass().
    RayHit raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                   const std::function<bool(BodyId, Motion)>& accept) const;
    // Either of the above, also seeing falling rubble (BodyDesc::debris),
    // which characters walk through and plain rays don't see: a bullet, a
    // jackhammer's chisel or a grenade's fragment striking loose pieces.
    RayHit raycastWithDebris(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                             const std::function<bool(BodyId, Motion)>& accept = {}) const;

    // A body as an oriented box (exact for boxes, the shape's bounds for
    // spheres, capsules and hulls): what the FEMFX bridge mirrors.
    struct BodyBox {
        BodyId id = 0;
        Motion motion = Motion::Static;
        glm::vec3 center{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 halfExtents{0.5f};
        glm::vec3 velocity{0.0f}, angularVelocity{0.0f};
        float mass = 0.0f; // 0 = static or kinematic (immovable)
    };
    // Bodies whose bounds overlap the world box min..max (triangle-mesh
    // bodies left out: a level mesh isn't a box). Appends to `out`.
    // withDebris: the loose rubble too (BodyDesc::debris, which queries
    // don't see), as raycastWithDebris.
    void bodiesInBox(const glm::vec3& min, const glm::vec3& max, std::vector<BodyBox>& out, bool withDebris = false) const;

    // Ragdolls (khy/Ragdoll.h): one box body per RagdollBody, joined by
    // swing-twist joints (a cone and a twist range) and limited hinges.
    // Limbs collide with each other, the world and everything else,
    // except the two bodies of each joint (and pairs that already overlap
    // at creation, which would otherwise fly apart).
    using RagdollId = uint32_t; // 0 = none
    // 0 if the desc is empty or invalid (a joint naming a missing body).
    RagdollId addRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity);
    // Takes the ragdoll and all its bodies and joints out.
    void removeRagdoll(RagdollId id);
    // World transform of each body, in RagdollDesc::bodies order.
    bool ragdollTransforms(RagdollId id, std::vector<glm::mat4>& out) const;
    // Its bodies, in RagdollDesc::bodies order (empty if unknown).
    std::vector<BodyId> ragdollBodies(RagdollId id) const;
    // How many ragdolls are in the world.
    size_t ragdollCount() const;
    // Current hinge angle (degrees, as RagdollJoint measures it) of joint
    // `joint`; 0 for ball joints and unknown ids.
    float ragdollHingeAngle(RagdollId id, int joint) const;
    // Active ragdoll (khy/ProceduralAnim.h): joint motors (position mode,
    // torque scaled by strength; 0 = motor off) toward drive.targets, and
    // the assist body's velocity pulled toward its target. False if the
    // id is unknown or the drive doesn't match the ragdoll.
    bool driveRagdoll(RagdollId id, const RagdollDrive& drive);

    // Joints (ENG-F37): two bodies held together, or one held to the
    // world. Doors and wheels (Hinge), drawers and pistons (Slider), ropes,
    // chains and bouncy springs (Spring), welds (Fixed) and ball joints
    // (Ball). Every point and axis is in world space, as the bodies stand
    // when the joint is made. Removing a body removes its joints.
    using JointId = uint32_t; // 0 = none
    // How a joint holds two bodies: ball, hinge and so on.
    enum class JointType : uint8_t { Fixed, Ball, Hinge, Slider, Spring };
    // A joint between two bodies (or a body and the world): type, anchor, axis and limits.
    struct JointDesc {
        JointType type = JointType::Ball;
        BodyId a = kNoBody, b = kNoBody;   // one may be kNoBody: held to the world there
        glm::vec3 anchor{0.0f};            // where they join; Spring: a's end
        glm::vec3 anchorB{0.0f};           // Spring only: b's end (the world point when b is kNoBody)
        glm::vec3 axis{0.0f, 1.0f, 0.0f};  // Hinge: turns about it; Slider: slides along it
        // Limits. Hinge: degrees from where it starts, within -180..180;
        // Slider: metres along the axis from where it starts. Spring: the
        // shortest and longest it gets (defaults: its length now for
        // both, a rigid rod; a rope: 0 to its length).
        bool limited = false;
        float min = 0.0f, max = 0.0f;
        // Spring: how springy within its limits. 0 Hz = rigid at the
        // limits; 1-5 Hz soft to firm, damping 0 (bounces) to 1 (settles).
        float frequency = 0.0f, damping = 0.0f;
        float friction = 0.0f;             // Hinge N*m / Slider N: resists turning or sliding
        // False: the two bodies pass through each other while it holds (pieces of one bent beam, whose faces touch
        // at the joint). Only between two bodies, not a body and the world.
        bool collide = true;
    };
    // 0 if invalid: unknown bodies, both kNoBody, or a zero axis.
    JointId addJoint(const JointDesc& desc);
    // Takes the joint out; the two bodies stay.
    void removeJoint(JointId id);
    // A motor on a Hinge (target: deg/s or degrees, maxForce N*m) or a
    // Slider (m/s or metres, N). maxForce 0 = as strong as needed, which
    // also pushes a velocity motor through the joint's limits: give one
    // when the joint has limits.
    // Spring/Fixed/Ball have no motor: false, as for an unknown id.
    enum class JointMotor : uint8_t { Off, Velocity, Position };
    // Off, Velocity (target per second) or Position (target to reach); see above.
    bool setJointMotor(JointId id, JointMotor mode, float target = 0.0f, float maxForce = 0.0f);
    // Hinge: its angle in degrees; Slider: metres moved along the axis;
    // Spring: its length now; Fixed/Ball: 0. Measured from where it started.
    float jointValue(JointId id) const;
    // The force (N, world) the joint put on body `a` over the last step to hold it: what a fastener, a hinge pin or a
    // rope carries (khy::Fasteners reads it to know when a nail pulls out). Zero for an unknown id or a slider.
    glm::vec3 jointForce(JointId id) const;
    // True while the joint is in the world.
    bool hasJoint(JointId id) const;
    // How many joints addJoint made are in the world.
    size_t jointCount() const;

    // Makes a character controller and returns its id.
    CharacterId addCharacter(const CharacterDesc& desc);
    // Takes a character out of the world.
    void removeCharacter(CharacterId id);
    // Sets what the character should do on the next step.
    void setCharacterInput(CharacterId id, const CharacterInput& input);
    // The one body the character neither bumps nor pushes, nor stands on (kNoBody: none): what it carries (a plank under
    // the arm or on the back sits inside its capsule), as engines let a held object pass through its holder.
    void setCharacterIgnore(CharacterId id, BodyId body);
    glm::vec3 characterPosition(CharacterId id) const; // feet
    // Where to draw it: the feet between the last two physics steps, by
    // `alpha` (UpdateContext::alpha). Characters step at the physics rate;
    // drawn at their raw position on a faster screen they stand still one
    // frame and jump the next (a double image while running).
    glm::vec3 characterDrawPosition(CharacterId id, float alpha) const;
    // How fast and which way the character moves, m/s.
    glm::vec3 characterVelocity(CharacterId id) const;
    // True when it stands on something (after the last step).
    bool characterOnGround(CharacterId id) const;
    // Puts its feet there at once, no sweep, and stops it.
    void teleportCharacter(CharacterId id, const glm::vec3& feet);
    // Crouch/stand: swaps the capsule for one `height` tall (feet stay put).
    // Returns false, changing nothing, when there's no room (standing up
    // under a low ceiling).
    bool setCharacterHeight(CharacterId id, float height);
    // The same with a new radius too (G120 part 2: lying flat needs a capsule lower than the standing radius allows, as
    // the height is never under twice the radius). Growing either way is refused, changing nothing, where it would not
    // fit; shrinking always works. setCharacterHeight keeps the radius this last set.
    bool setCharacterShape(CharacterId id, float height, float radius);
    // Its capsule's height now, metres (crouched or standing).
    float characterHeight(CharacterId id) const;
    // Its capsule's radius, metres.
    float characterRadius(CharacterId id) const;
    // Crowds (khy/CrowdShapes.h): the character's shape as limb wraps, one convex hull per limb, points relative to its
    // feet in world axes (it does not turn with them); empty: its capsule again. Refused, changing nothing, when the
    // new shape would touch anyone or anything (ask again next step: two standers stand closer than two capsules).
    // A crouch (setCharacterHeight) gives it its capsule back.
    bool setCharacterWraps(CharacterId id, const std::vector<std::vector<glm::vec3>>& hulls);
    // True while the character has limb wraps instead of its capsule.
    bool characterWrapped(CharacterId id) const;
    // Every character in the world.
    std::vector<CharacterId> characterIds() const;
    // Scripted moves (vaults, climbs): a kinematic character is not
    // simulated by step(); the caller places it with moveCharacter() along
    // a path it has already checked for room (capsuleFits). Turning it back
    // off hands it to the controller again with `setCharacterVelocity`.
    void setCharacterKinematic(CharacterId id, bool kinematic);
    // True while setCharacterKinematic(id, true) holds.
    bool characterKinematic(CharacterId id) const;
    void moveCharacter(CharacterId id, const glm::vec3& feet); // keeps velocity
    // Sets how fast it moves now, m/s; the next step goes on from there.
    void setCharacterVelocity(CharacterId id, const glm::vec3& velocity);
    // Adds to how fast it moves at its next step, standing or not (a
    // trampoline's bounce, a blast): unlike setCharacterVelocity, which
    // the ground's own speed replaces while it stands.
    void launchCharacter(CharacterId id, const glm::vec3& velocity);
    // Input replay (khy/net/InputReplay.h): a character stepped by its
    // owner, one input at a time, with stepCharacter() instead of by
    // step(), so it can be rewound (characterState) and replayed.
    void setCharacterManual(CharacterId id, bool manual);
    // True while setCharacterManual(id, true) holds.
    bool characterManual(CharacterId id) const;
    // Advances one character by dt (as step() would), nothing else: no
    // bodies, no simulatedTime(). Kinematic ones only gain the time.
    void stepCharacter(CharacterId id, float dt);
    // Seconds this character has been simulated: step() and
    // stepCharacter() both count. Movement code measures motion against
    // it (a manual character's clock isn't the world's).
    double characterTime(CharacterId id) const;
    // Everything a character is (position, velocity, contacts, input,
    // size, clock), to put it back exactly with setCharacterState().
    struct CharacterState {
        std::string jolt;              // CharacterVirtual::SaveState
        CharacterInput input;
        float height = 0.0f;
        bool kinematic = false;
        double time = 0.0;
    };
    // Where the character is and how it is standing: position, speed, on the ground or not.
    CharacterState characterState(CharacterId id) const;
    // Puts the character somewhere with a given state (a teleport or a rollback).
    void setCharacterState(CharacterId id, const CharacterState& state);
    // Would an upright capsule (feet at `feet`) fit without touching
    // anything? For checking a vault's landing spot or a ledge's top.
    bool capsuleFits(const glm::vec3& feet, float height, float radius) const;

    // A capsule (a blade from hilt to tip, a club) moving from a0..b0 to
    // a1..b1 over one step, turning as it goes: where it first touches a
    // body. Tested at `steps` + 1 poses along the way (choose enough that
    // it can't pass through a thin wall between two, e.g.
    // khy::sweepSteps). `accept` picks the bodies (e.g. only Static: the
    // level, not the fighters' ragdolls); none = every body.
    struct ShapeHit {
        bool hit = false;
        BodyId body = kNoBody;
        float when = 0.0f;                   // 0..1 along the step
        glm::vec3 point{0.0f};               // on the body's surface
        glm::vec3 normal{0.0f, 1.0f, 0.0f};  // out of the body, towards the capsule
        uint32_t material = 0;
    };
    // Moves a capsule from one place to another in steps and says where it first hits something.
    ShapeHit sweepCapsule(const glm::vec3& a0, const glm::vec3& b0, const glm::vec3& a1, const glm::vec3& b1, float radius, int steps,
                          const std::function<bool(BodyId, Motion)>& accept = {}) const;
    // The convex hull of `points` (world, as they are now) moved by `move` in a straight line: where it first touches a body
    // (`when` 0..1 along the move). Already touching at the start: when 0. A foot's sole cast down onto a stair's edge (Kees
    // 2026-11-30; the contact research: a sole's hull lands on every edge, rays between its points miss them).
    ShapeHit castConvex(const std::vector<glm::vec3>& points, const glm::vec3& move, const std::function<bool(BodyId, Motion)>& accept = {}) const;

    // Advances characters then bodies by dt (fixed step recommended).
    // Cloth (khy/Cloth.h, docs/CLOTH.md): Jolt soft bodies stepped with
    // everything else, plus the engine's clipping protection. Positions
    // are world space, one per ClothDesc::mesh vertex.
    using ClothId = uint32_t; // 0 = none
    // Makes a piece of cloth and returns its id.
    ClothId addCloth(const ClothDesc& desc);
    // Takes the cloth out.
    void removeCloth(ClothId id);
    size_t clothCount() const;             // cloth only (not hair)
    // Every cloth vertex, world space, into out; false for an unknown id.
    bool clothPositions(ClothId id, std::vector<glm::vec3>& out) const;
    // Skinned or pinned cloth: the joints' world matrices, same order as
    // ClothDesc::bindPose (or one matrix moving every pin).
    void setClothJoints(ClothId id, const std::vector<glm::mat4>& joints);
    // How well the cloth is kept from going through things (khy/Cloth.h ClothProtection: Off, Basic, Full).
    void setClothProtection(ClothId id, ClothProtection level);
    // The level setClothProtection gave.
    ClothProtection clothProtection(ClothId id) const;
    void resetCloth(ClothId id);           // back to the rest pose, at rest
    // Its counters from the last step (khy/Cloth.h ClothStats).
    ClothStats clothStats(ClothId id) const;
    // Every cloth (not hair), in the order they were added: the editor's Cloth panel.
    std::vector<ClothId> clothIds() const;
    // The description it was made from (as last retuned); null for an unknown id.
    const ClothDesc* clothDesc(ClothId id) const;
    // Makes it anew from `desc` (a changed fabric, gravity, wind, back-stop;
    // the same mesh), keeping its id, where every vertex is and how fast it
    // moves, and how far its seams are sewn: a live change of stiffness
    // without the cloth jumping back to its rest pose. false: unknown id or
    // a different number of vertices.
    bool retuneCloth(ClothId id, const ClothDesc& desc);
    // How many of its vertices are inside a solid (not cloth, not a sensor):
    // clipping through a table, a mattress or a body's collider. `vertices`
    // (optional) gets which. One point query per vertex: a tool's check, not
    // for every frame of a game.
    size_t clothInsideSolids(ClothId id, std::vector<uint32_t>* vertices = nullptr) const;
    // ClothMesh::seams: their threads at `share` of the length they started
    // at (1 = as placed, 0 = sewn shut). Draw it down over half a second or
    // so: all at once yanks the panels across.
    void setClothSewing(ClothId id, float share);
    // The same, per pair of ClothMesh::seams (in its order): some seams
    // sewn before others.
    void setClothSewing(ClothId id, const std::vector<float>& shares);
    void setWind(const glm::vec3& velocity); // m/s, pushes on every cloth by its fabric's airDrag
    // The wind setWind gave, m/s.
    glm::vec3 wind() const;
    double lastClothMs() const;            // the engine's protection pass, last step (Jolt's own cloth solve is in lastStepMs)
    uint32_t lastClothPasses() const;      // cloths that pass worked on, last step: 0 while every cloth sleeps
    ClothStepParts lastClothParts() const; // the last step's cloth and hair time by stage (Jolt's solve included)
    // Those stages as the benchmark report's parts ("Cloth: narrow", ...),
    // for a game that steps a world with cloth or hair in it. Nothing
    // while the world has none.
    void reportClothParts(BenchRecorder& bench) const;
    // Full protection's pair search on the GPU (khy/ClothGpu.h;
    // ClothGpu::create(app.gpu()), null = the CPU, the default).
    void setClothGpu(const std::shared_ptr<ClothGpu>& gpu);

    // Hair (khy/Hair.h, docs/HAIR.md): guide strands as Jolt soft bodies,
    // stepped with the cloth and blown by setWind. Positions are world
    // space, hairStrandVertices(style) per guide, guide after guide.
    using HairId = uint32_t; // 0 = none
    // Makes a strand of hair and returns its id.
    HairId addHair(const HairDesc& desc);
    // Takes the hair out.
    void removeHair(HairId id);
    // Every hair, in the order they were added: the editor's Hair panel.
    std::vector<HairId> hairIds() const;
    // The description it was made from (as last retuned); null for an unknown id.
    const HairDesc* hairDesc(HairId id) const;
    // Makes it anew from `desc` (changed stiffness, damping, wind, volume...;
    // the same strands), keeping its id, where every point is and how fast it
    // moves, the head it follows and how much it moves: a live change without
    // the hair falling back to its rest pose. false: unknown id, or a
    // different number of strands or segments.
    bool retuneHair(HairId id, const HairDesc& desc);
    // How many hairs there are.
    size_t hairCount() const;
    // Fills `out` with the hair's current points; false for an unknown hair.
    bool hairPositions(HairId id, std::vector<glm::vec3>& out) const;
    void setHairJoint(HairId id, const glm::mat4& head); // the head's world matrix now (HairDesc::bindPose at rest)
    void resetHair(HairId id);             // back to the rest pose, at rest
    // How much it moves, live: 1 = natural (the style as made), less =
    // held closer to its styled shape with fewer solver iterations (a
    // third at most), 0 = solid: not simulated at all, it turns with the
    // head as styled (no physics cost). For slower devices, crowds, far
    // away heads.
    void setHairMotion(HairId id, float motion);
    // Hair LOD (khy/Hair.h HairLod): with it on, each hair's motion follows how far
    // its head is from the viewer (set it every frame, the camera's position), so a
    // crowd's far heads cost a fraction. setHairMotion stays the most a hair moves.
    void setHairLod(const HairLod& lod);
    // The LOD setHairLod gave.
    const HairLod& hairLod() const;
    // Where the viewer is (the camera, every frame), for hair LOD.
    void setHairViewer(const glm::vec3& position);
    // HairDesc::onCloth at run time: the strands kept out of Full cloth, or not.
    void setHairOnCloth(HairId id, bool on);
    // HairStyle::volume and cohesion at run time (0..1 each, 0 = off).
    void setHairVolume(HairId id, float volume, float cohesion);
    // Settings::clothSubstepFocus at run time.
    void setClothSubstepFocus(bool on);
    // Settings::clothRestDrawn at run time.
    void setClothRestDrawn(bool on);
    // Settings::clothSubsteps at run time (1..16): a game setting for
    // slower machines. 6 keeps pressed layers apart; 3 is cheaper on the
    // worst frames (a cape's p95 about a third lower) and lets more through.
    void setClothSubsteps(int substeps);
    // Settings::clothRestSubsteps at run time (0, or more than half of
    // clothSubsteps = always clothSubsteps).
    void setClothRestSubsteps(int substeps);
    // How much the hair moves now (setHairMotion; 1 for an unknown id).
    float hairMotion(HairId id) const;
    // Its counters from the last step (khy/Hair.h HairStats).
    HairStats hairStats(HairId id) const;

    // Wheeled vehicles (khy/Vehicle.h, docs/VEHICLES.md): Jolt's vehicle
    // constraint on a dynamic chassis body. The chassis is an ordinary
    // body (vehicleBody): it collides, reports contacts, can be pushed,
    // teleported (setTransform) and read like any other.
    using VehicleId = uint32_t; // 0 = none
    // Makes a vehicle and returns its id.
    VehicleId addVehicle(const VehicleDesc& desc);
    // Takes the vehicle out.
    void removeVehicle(VehicleId id);
    // How many vehicles there are.
    size_t vehicleCount() const;
    // The body of a vehicle (its chassis).
    BodyId vehicleBody(VehicleId id) const;
    // Sets the throttle, brake and steering for the next step.
    void setVehicleInput(VehicleId id, const VehicleInput& input);
    // Speed, engine, gear and every wheel (false if the id is unknown).
    bool vehicleState(VehicleId id, VehicleState& out) const;
    // Engine torque x `scale` (a damaged engine: 0.5 = half power).
    void setVehiclePower(VehicleId id, float scale);
    // One tyre's grip x `scale` (a bent wheel or a puncture: that corner
    // slides first). 1 = as made.
    void setVehicleWheelGrip(VehicleId id, int wheel, float scale);
    // Stops the wheels and the engine (after a teleport back on the track).
    void resetVehicle(VehicleId id);
    // Tyres (khy/Tyre.h, docs/VEHICLES.md "Tyres"). The grip of a kind of
    // ground, by the BodyDesc::material of the body under the wheel
    // (anything not set is tarmac): GroundGrip::gravel(), mud(), ...
    void setGroundGrip(uint32_t material, const GroundGrip& grip);
    void setAmbientTemperature(float celsius); // air and cold tyres (20 C)
    // Damage: a slow leak (`leak` of the air a second) that goes flat,
    // or straight to flat, on the rim or the wheel gone.
    void punctureVehicleTyre(VehicleId id, int wheel, float leak = 0.4f);
    // Its chassis made of these boxes from now on (body space, as VehicleDesc::boxes): a tailgate that opens, a side
    // that comes off. Its mass, inertia and centre of mass stay as they were. False: no such vehicle, no boxes.
    bool setVehicleBoxes(VehicleId id, const std::vector<VehicleDesc::Box>& boxes);
    // Sets a tyre's condition at once (khy/Tyre.h TyreCondition: inflated, flat, ...).
    void setVehicleTyre(VehicleId id, int wheel, TyreCondition condition);
    // Tyre warmers (wheel -1: all of them).
    void setVehicleTyreTemperature(VehicleId id, int wheel, float surface, float core);
    // A fresh set: cold, full, unworn (a pit stop).
    void replaceVehicleTyres(VehicleId id);
    // Loads (G449): loose bodies lying in a carrier (a load bed, a trailer, a skip on a hook) carried as one. They leave the
    // simulation (no contacts, nothing to solve: a full bed of rubble costs what one body does), their mass goes onto the
    // carrier, and after each step they are put where they lie in it, so they are drawn riding along. They go loose
    // again, where they are and as fast as the carrier, by unloadBodies (dumped) or by themselves when the carrier tilts
    // past tipDegrees (tipped), in a crash (joltMps2), or when the carrier is removed. A body in a load can't be in a
    // second one or carry one.
    struct LoadOptions {
        float tipDegrees = 25.0f; // the carrier leaning this far off upright lets it all go loose (rubble slides out
                                  // of a bed from about there)
        // A crash: the carrier's speed along the ground (across gravity) changing faster than this (m/s^2) lets it all go
        // loose at the speed it had (rubble slides on as the bed stops). Up and down (bumps, the suspension taking the
        // weight) never shakes it loose. 12 is harder than full braking on tarmac (about 9); 0 never.
        float joltMps2 = 12.0f;
        // A static carrier too (G444): one a script moves by teleports, as a loader's bucket. Its load is put where it lies
        // in it after every step (a static body is never awake), tips out past tipDegrees, never jolts.
        bool staticCarrier = false;
    };
    // What a carrier carries (loadOf).
    struct CarrierLoad {
        size_t bodies = 0; // bodies in the load
        float kg = 0.0f;   // their mass together
    };
    // Adds bodies to the carrier's load (static, jointed and carrier bodies are left out; a static carrier only with
    // LoadOptions::staticCarrier); returns how many it took.
    size_t loadBodies(BodyId carrier, std::span<const BodyId> bodies, const LoadOptions& options);
    // The same with the default LoadOptions (tips at 25 degrees).
    size_t loadBodies(BodyId carrier, std::span<const BodyId> bodies) { return loadBodies(carrier, bodies, LoadOptions{}); }
    // Lets the whole load go loose, each body moving as the carrier did plus `push` (m/s); returns them.
    std::vector<BodyId> unloadBodies(BodyId carrier, const glm::vec3& push = glm::vec3(0.0f));
    // What the carrier carries now (0 and 0 when nothing).
    CarrierLoad loadOf(BodyId carrier) const;
    // The carrier a body is loaded in, or kNoBody.
    BodyId loadedIn(BodyId body) const;
    // Parked (G451: many vehicles, only the used ones cost): a parked vehicle sleeps and its wheels, engine and
    // tyres are not stepped, so it costs no physics time. It wakes by itself (parked false again) when anything
    // wakes its body (a hit, a push, a teleport) or a driver gives it input (setVehicleInput); takeWokenVehicles
    // says which. Parking a moving vehicle stops it where it is.
    void setVehicleParked(VehicleId id, bool parked);
    // G541: stands a fallen motorcycle (or any tipped vehicle) back on its wheels where it lies, turned upright about its
    // heading over `seconds` (eased, a little lifted, still), then it rides again (an arcade bike holds its lean again).
    // False: no such vehicle.
    bool uprightVehicle(VehicleId id, float seconds = 0.5f);
    // Whether it is parked now (false for an unknown id).
    bool vehicleParked(VehicleId id) const;
    // Parked vehicles that woke since the last call, oldest first (each once).
    std::vector<VehicleId> takeWokenVehicles();

    // Moves physics forward by dt seconds.
    void step(float dt);
    // How long the last step took, in milliseconds.
    double lastStepMs() const;
    // The last step in parts (PF2c): characters moved, Jolt's own update
    // (broad phase, contacts, solver over its threads), vehicles' tyres.
    struct StepParts {
        double charactersMs = 0.0, updateMs = 0.0, vehiclesMs = 0.0;
        // G823: of updateMs, how long the main thread stood waiting for Jolt's worker threads (its time in the barrier waits, less the
        // jobs it ran itself there). 0 with no worker threads.
        double updateWaitMs = 0.0;
        size_t characters = 0, awakeBodies = 0;
        // Body pairs that touched, a collision step (G470/G471: what a heap costs), and bodies held still.
        size_t touchingPairs = 0, heldBodies = 0;
    };
    // Where the last step spent its time, part by part.
    StepParts lastStepParts() const;
    // Seconds simulated by step() so far. Code that runs per rendered frame
    // measures motion against this: between steps nothing has moved.
    double simulatedTime() const;

    // Contacts since the last call.
    std::vector<Contact> takeContacts();

    // G697: a steady push on a watched body (watchLoads): something resting on it or leaning on it, with what holds that
    // up. A vehicle's wheel on it: the wheel's own impulses (Jolt's suspension and tyre lambdas). Any other dynamic body:
    // its contact impulses, from its change of momentum over the step less gravity (and less its wheels'), shared among
    // the bodies it touches by how much each faces the push. A body that touched a watched one last step counts; one
    // asleep on it keeps the push it had.
    struct ContactLoad {
        BodyId body = kNoBody;  // the watched body pushed
        BodyId by = kNoBody;    // the body pushing on it
        glm::vec3 point{0.0f};  // where, world
        glm::vec3 force{0.0f};  // N on `body`, world, over the last step
    };
    // Watch (on) a body's steady loads, or stop. For the bodies that hold others up: a structure's fixed pieces.
    void watchLoads(BodyId body, bool on);
    // Only bodies at least this heavy (kg) count as pushing on a watched one (0: any; default 100).
    void setLoadMinMass(float kg);
    // The loads on watched bodies as the last step left them.
    std::vector<ContactLoad> contactLoads() const;

    // Which physics backend this world runs on ("jolt"): see khy/PhysicsBackend.h.
    const char* backendName() const;

private:
    std::unique_ptr<PhysicsBackend> m; // every call above goes to it (khy/PhysicsBackend.h, written by tools/physics/gen_physics_backend.py)
};

// The convex hull of `points` as a triangle list (every 3 = one triangle,
// counter-clockwise seen from outside), points closer than `tolerance` to
// it left out: a small loose piece drawn as the shape it collides with,
// in a few dozen triangles instead of its voxel surface. Empty if the
// points are flat or too few. Needs a RigidWorld to exist (Jolt set up).
std::vector<glm::vec3> convexHullTriangles(const std::vector<glm::vec3>& points, float tolerance);

// What RigidWorld::Shape::Automatic picks for a moving body with these faces: ConvexHull (it fills at least 90% of its
// wrap, or it is not closed) or DistanceMap (closed, with dents or holes). Needs a RigidWorld to exist.
RigidWorld::Shape automaticShape(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices);

} // namespace khy

#include "khy/PhysicsBackend.h" // the backend interface and RigidWorld's calls forwarded to it
