#pragma once
// Learned from, written anew (nothing copied):
// - Jakobsen 2001, "Advanced Character Physics" (GDC 2001, IO Interactive): Verlet points kept by distance constraints.
// - Mueller, Heidelberger, Teschner, Gross 2005, "Meshless Deformations Based on Shape Matching" (SIGGRAPH 2005):
//   JellyBody's shape matching.

#include "khy/Animator.h"
#include "khy/DistanceMap.h"
#include "khy/JiggleTissue.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// Jiggle physics: secondary motion on top of animation. Soft parts
// (breasts, bellies, glutes, hair, tails, antennae, cloth tips) lag,
// overshoot and settle when the body they hang from moves. Pure CPU, no
// GPU types; tested in tests/test_jiggle.cpp. See docs/JIGGLE.md.
//
// Three pieces, cheapest first:
//   JiggleRig  - bones. A chain of bones becomes a chain of verlet points
//                that chase the animated pose; the bones are then turned
//                (and optionally stretched) to follow the points. Works on
//                any skeleton; addJiggleBone() adds soft-tissue bones to
//                a rig that has none (most game characters).
//   JiggleSkin - meshes without bones. A few verlet points ride on bones;
//                vertices near a point move with its lag (ModelModule
//                applies it after skinning). Bellies and thighs.
//   JellyBody  - a whole soft object (jelly, slime, a water balloon): a
//                particle lattice kept in shape by overlapping local
//                shape matching, colliding with spheres and a floor.
//
// Why not FEMFX for this: FEM solves real volumetric elasticity and
// fracture (khy::PhysicsModule), which is what breakable hero objects
// need, but a jiggle is secondary motion that has to run on every
// character every frame. These solvers cost microseconds per character
// (a handful of points, no matrices to assemble) and never explode: every
// step is a clamp or a blend, not a force.
//
// Techniques (ideas from naelstrof's JigglePhysics for Unity, rewritten
// for this engine, and the usual failure modes of the "jiggle physics"
// trope avoided on purpose):
//  - Verlet points driven by the *difference* from animation, so the
//    authored pose always wins in the end and nothing drifts.
//  - Fixed internal step (default 90 Hz) with the result interpolated as
//    an offset from the current animated pose: frame-rate independent,
//    and no lag or jitter against the body at any frame rate.
//  - Two drags: `drag` damps motion relative to the parent (the tissue's
//    own wobble), `airDrag` damps world motion (what makes a ponytail
//    trail when running). Separate so a character in an elevator or a car
//    doesn't wobble forever.
//  - `soften`: the pull back to the pose is weaker near rest, so small
//    motions give a soft wobble and big motions are still held in check
//    (the trope's "bounces on its own while standing still" can't happen:
//    with no motion there is no energy to bounce with).
//  - Angle limit, length limits and collision spheres keep it anatomically
//    sane regardless of settings.
//  - Sleep: a rig whose points are at rest and whose pose isn't moving
//    skips its solve entirely. Teleports reset instead of snapping.

// How a jiggle behaves: stiffness, softening, stretch, damping and limits.
struct JiggleSettings {
    float stiffness = 0.25f;  // 0..1: pull toward the animated pose each step (0 = free, 1 = locked)
    float soften = 0.4f;      // 0..1: how much weaker that pull is near rest
    float stretch = 0.08f;    // 0..1: 0 = bone length is kept, 1 = bones stretch freely (squash and stretch)
    float angleLimit = 60.0f; // degrees a point may swing away from its pose; 0 = unlimited
    float drag = 0.12f;       // 0..1: velocity lost per step relative to the parent
    float airDrag = 0.03f;    // 0..1: world velocity lost per step
    float gravity = 0.25f;    // multiple of world gravity acting on the points (sag)
    float blend = 1.0f;       // 0..1: 0 = animation only
    float radius = 0.04f;     // collision radius of each point (metres)
    float maxStretch = 1.35f; // hard clamp on segment length (x rest, and 1/x)
};

// Shared fixed-step clock: how many steps to run this frame and the
// interpolation fraction for rendering.
class JiggleClock {
public:
    // Steps of 1/stepHz seconds, at most `maxSteps` a frame.
    explicit JiggleClock(float stepHz = 90.0f, int maxSteps = 4) : m_step(1.0f / stepHz), m_maxSteps(maxSteps) {}
    // Returns steps to run; a hitch past maxSteps drops the extra time.
    int advance(float dt);
    // How far between the last step and the next the frame is (0..1), for drawing.
    float alpha() const { return m_accum / m_step; }
    // One step's length, seconds.
    float step() const { return m_step; }

private:
    float m_step;
    int m_maxSteps;
    float m_accum = 0.0f;
};

// ---------------------------------------------------------------------
// Bones.
class JiggleRig {
public:
    // One jiggling branch: its root bone, where a last bone ends, and how it moves.
    struct Chain {
        int root = -1; // this bone stays animated; its descendants jiggle
        // Where the last bone of a branch "ends", in that bone's local
        // space. Zero = continue the direction and length of its parent
        // segment; a chain of one bone (a breast bone) needs this set.
        glm::vec3 tipOffset{ 0.0f };
        JiggleSettings settings;
    };
    // The root's head stays where the animation puts it; the root and its
    // descendants turn (and, with `stretch`, lengthen) to follow the
    // points. For hair, pass the first hair bone, not the head. A chain
    // of one bone whose tip lies along one of its local axes (what
    // addJiggleBone makes) also squashes and stretches along it, keeping
    // its volume.

    JiggleRig() = default;
    JiggleRig(const ModelData& model, const std::vector<Chain>& chains, float stepHz = 90.0f);

    // Runs the simulation for `dt` and bends `pose` (the model's local
    // TRS pose, e.g. Animator::pose()) to follow it. `toWorld` = the
    // instance transform: jiggle reacts to world motion.
    void apply(const ModelData& model, Pose& pose, const glm::mat4& toWorld, float dt,
               const std::vector<JiggleCollider>& colliders = {});
    // Forget the motion (after a teleport or a cut).
    void reset() { m_initialized = false; }

    // True when it has points to move.
    bool valid() const { return !m_points.empty(); }
    // How many points it moves.
    size_t pointCount() const { return m_points.size(); }
    // True when it has settled and stopped simulating.
    bool sleeping() const { return m_sleeping; }
    // How many steps it has run.
    uint64_t stepsRun() const { return m_stepsRun; }
    // World-space simulated / animated position of point i (debug view).
    glm::vec3 pointPosition(size_t i) const { return m_points[i].rendered; }
    // Where the animation puts point i (world, debug view).
    glm::vec3 pointTarget(size_t i) const { return m_points[i].animNow; }
    // One chain's settings, to change.
    JiggleSettings& settings(size_t chain) { return m_chains[chain].settings; }
    // Largest angle (degrees) any segment is swung away from its pose, and
    // largest length change (ratio - 1) right now: for tuning panels and tests.
    float maxSwingDegrees() const;
    // See maxSwingDegrees.
    float maxStretchNow() const;
    float teleportDistance = 1.5f; // metres the root may move in one frame before we reset

private:
    // One simulated point: its bone (or a virtual tip), its parent point, rest length, positions and turn this step.
    struct Point {
        int bone = -1;        // -1 = virtual tip
        int parent = -1;      // point index; -1 = anchored (follows animation)
        int chain = 0;
        int firstChildOf = -1; // this point is the first child of that point (whose bone it turns)
        glm::vec3 tipLocal{ 0.0f }; // virtual tip: offset in the parent bone's space
        float restLength = 0.0f;
        glm::vec3 pos{ 0.0f }, prev{ 0.0f };
        glm::vec3 animPrevFrame{ 0.0f }, animNow{ 0.0f }, animStep{ 0.0f };
        glm::vec3 offsetPrev{ 0.0f }, offsetCur{ 0.0f }; // (sim - anim) at the last two steps
        glm::vec3 rendered{ 0.0f };
        glm::quat delta{ 1.0f, 0.0f, 0.0f, 0.0f }; // rotation this point's bone got this step (for children)
    };
    // One fixed step of `h` seconds at `t` (0..1) of the way through the frame's animation: integrate, keep lengths, collide.
    void stepOnce(float h, float t, const std::vector<JiggleCollider>& colliders);
    std::vector<Chain> m_chains;
    std::vector<Point> m_points;
    JiggleClock m_clock;
    bool m_initialized = false;
    bool m_sleeping = false;
    int m_quietSteps = 0;
    uint64_t m_stepsRun = 0;
    std::vector<glm::mat4> m_scratchModel;
};

// Adds a soft-tissue bone to a rig that has none: a new bone under
// `parent` at `position` (model space, rest pose) whose local +Y points
// along `axis` (so its chain tip is (0, length, 0)), and the skin within
// `radius` of it moves with it (weight `strength` at the centre, fading
// smoothly to 0 at the edge). Every animation clip gets the bone at its
// rest pose. At rest nothing changes visually; driven by a JiggleRig the
// tissue moves. Returns the new bone's index, or -1 if `parent` is invalid.
// Only skin that mostly follows `parent` or one of its ancestors is taken
// (so an arm resting against the chest keeps its own bones).
int addJiggleBone(ModelData& model, int parent, const std::string& name, const glm::vec3& position, const glm::vec3& axis,
                  float radius, float strength = 1.0f);
// Model-space rest transform of every bone.
std::vector<glm::mat4> restModelTransforms(const ModelData& model);

// Pushes the skin near `center` (model space, rest pose) outward by up to
// `amount` metres: away from `center`, blended toward `direction`
// if given (e.g. forward for breasts), with a smooth falloff to 0 at
// `radius`. The shape is edited in the mesh's own space, so skinning is
// unaffected. Returns how many vertices moved.
size_t inflateSkin(ModelData& model, const glm::vec3& center, float radius, float amount,
                   const glm::vec3& direction = glm::vec3(0.0f), float directionBias = 0.5f);

// ---------------------------------------------------------------------
// Meshes without bones.
struct SkinJiggleOffset {
    glm::vec3 center{ 0.0f }; // model space, where the zone is now (animated)
    float radius = 0.1f;
    glm::vec3 offset{ 0.0f }; // model space displacement at the centre
};
// Sum of zone displacements at model-space point p (smooth falloff).
glm::vec3 skinJiggleDisplacement(const std::vector<SkinJiggleOffset>& zones, const glm::vec3& p);
// The skinned normal n at p (before the displacement) bent the way the zones bend the surface there (G262 r3: a stick's
// dent moved the skin but the light still fell as on the smooth skin, so from the front no dent showed). For the
// field d(p) = sum offset (1 - |p-c|^2/r^2)^2 the surface's normal turns by -J^T n, J the field's gradient:
// n + sum 4 x / r^2 (offset . n) (p - c), unit again. skin.comp and skinPackedVertex do the same.
glm::vec3 skinJiggleNormal(const std::vector<SkinJiggleOffset>& zones, const glm::vec3& p, const glm::vec3& n);

// Jiggle on the skin itself: zones of the body that move a little with it.
class JiggleSkin {
// One zone: a bone, a spot in the bone's space and a radius.
public:
    struct Zone {
        int bone = -1;
        glm::vec3 local{ 0.0f }; // centre in the bone's local space
        float radius = 0.1f;
        float maxOffset = 0.05f; // metres the skin may be displaced
        // Across (sideways and front to back, in the world: up is +y) against up and down. sideStiffness: a multiple
        // of the pull across (1 = the same both ways; 3 holds it across and lets it bounce up and down, as a breast
        // does, G262). sideTravel: the most it moves across, a share of maxOffset (1 = a round limit as before).
        float sideStiffness = 1.0f;
        float sideTravel = 1.0f;
        JiggleSettings settings;
        // A part that bounces as a whole (a breast, a buttock, G262 r2): moved by a TissueSolver (khy/JiggleTissue.h,
        // springs unless setTissueKind says otherwise) in its own frame, not by `settings` above. `out`: the way out of
        // the body there, model space at rest (a breast's front, a buttock's back); the frame's x is across, y up.
        bool sprung = false;
        TissueZone tissue;
        glm::vec3 out{ 0.0f, 0.0f, 1.0f };
    };
    JiggleSkin() = default;
    // `modelPositions`: zone centres in model space, rest pose (converted to bone space here).
    JiggleSkin(const ModelData& model, std::vector<Zone> zones, const std::vector<glm::vec3>& modelPositions,
               float stepHz = 90.0f);
    // Works out the zones' offsets for this pose.
    void apply(const ModelData& model, const Pose& pose, const glm::mat4& toWorld, float dt);
    // The offsets to apply to the skin.
    const std::vector<SkinJiggleOffset>& offsets() const { return m_out; }
    // How many zones.
    size_t zoneCount() const { return m_zones.size(); }
    // One zone's settings.
    JiggleSettings& settings(size_t zone) { return m_zones[zone].settings; }
    // One zone.
    Zone& zone(size_t i) { return m_zones[i]; }
    // True when it has zones.
    bool valid() const { return !m_zones.empty(); }
    // Puts everything back at rest.
    void reset() {
        m_initialized = false;
        if (m_tissue) m_tissue->reset();
    }

    // The solver that moves the sprung zones (springs unless set). False, and the one before kept, when that kind
    // can't start in this build (`why` says so).
    bool setTissueKind(TissueKind kind, std::string* why = nullptr);
    // Which solver moves the sprung zones.
    TissueKind tissueKind() const { return m_tissueKind; }
    // That solver (null with no sprung zones): its cost (lastMs) and size (points).
    const TissueSolver* tissueSolver() const { return m_tissue.get(); }
    // The sprung zones' parameters (zone(i).tissue) changed: passes them on.
    void retuneTissue();
    // Things that touch the sprung parts (a stick), world space: they push the parts (unless pushParts is false)
    // and dent the skin where they still press in after that.
    void setColliders(std::vector<JiggleCollider> colliders) { m_colliders = std::move(colliders); }
    bool pushParts = true; // false: the colliders only dent the skin, the parts don't feel them
    // A sprung zone's offset now in its own frame (across, up, out; metres): for tuning panels, logs and tests.
    glm::vec3 tissueOffset(size_t zone) const { return zone < m_tissueLocal.size() ? m_tissueLocal[zone] : glm::vec3(0.0f); }
    // How deep the colliders press into the parts now, after the parts moved (deepest, metres; 0 = not touching).
    float pressDepth() const { return m_press; }
    // A sprung zone's frame at the last apply (world: origin = its middle where the animation puts it, columns =
    // across, up, out); identity before the first apply or for a zone that isn't sprung. Where to hold a stick.
    glm::mat4 tissueFrame(size_t zone) const { return zone < m_zoneFrames.size() ? m_zoneFrames[zone] : glm::mat4(1.0f); }

private:
    // One zone's simulated and animated positions, now and last step.
    struct State { glm::vec3 pos{ 0 }, prev{ 0 }, animPrev{ 0 }, animNow{ 0 }, offPrev{ 0 }, offCur{ 0 }; };
    // The sprung zones' parameters, in m_sprung's order, for the solver.
    std::vector<TissueZone> tissueZones() const;
    std::vector<Zone> m_zones;
    std::vector<State> m_state;
    std::vector<SkinJiggleOffset> m_out;
    JiggleClock m_clock;
    bool m_initialized = false;
    // Sprung zones (G262 r2): which zones, their axes in their bone's space, the solver and what it gave.
    std::vector<size_t> m_sprung;
    std::vector<glm::mat3> m_axesInBone; // one per zone (identity for zones that aren't sprung)
    std::unique_ptr<TissueSolver> m_tissue;
    TissueKind m_tissueKind = TissueKind::Springs;
    std::vector<glm::mat4> m_frames;
    std::vector<glm::mat4> m_zoneFrames; // one per zone
    std::vector<glm::vec3> m_tissueOut;
    std::vector<glm::vec3> m_tissueLocal; // one per zone
    std::vector<JiggleCollider> m_colliders;
    float m_press = 0.0f;
};

// ---------------------------------------------------------------------
// Soft tissue for any humanoid in one call: finds the chest, hips and
// thighs from the skeleton (canonical UE-style names: pelvis, spine_01..03,
// thigh_l/r, which Synty, Mixamo and UAL rigs all map to) and the skin
// around them, optionally reshapes the body (volume in metres; 0 leaves
// the mesh as the artist made it), adds breast and glute bones, and
// returns ready-to-use rig chains and skin zones (belly, thighs).
struct HumanoidSoftTissue {
    float bust = 0.0f;     // extra volume, metres
    float glutes = 0.0f;
    float hips = 0.0f;     // widens the hips to the sides
    bool breastBones = true, gluteBones = true;
    bool bellyZone = true, thighZones = true;
    // A skin zone on each breast besides its bone. The bone swings the
    // breast about a point inside it (a centimetre of skin travel at most);
    // the zone moves it as a whole and lets it lag, which is most of what a
    // breast does when the body jogs. breastTravel: the most it moves, metres
    // for a 1.8 m person. The spring is stiff enough (0.2) to stay off that
    // limit in a sprint: much softer and it resonates with the stride and sits
    // on the limit (measured on the demo's tour).
    bool breastZones = true;
    float breastTravel = 0.055f;
    // Across against up and down for the breast zones (JiggleSkin::Zone sideStiffness, sideTravel): a breast
    // bounces up and down when the body jogs and hardly sways (G262: the round limit let it sag and sway only).
    float breastSideStiffness = 3.0f;
    float breastSideTravel = 0.4f;
    // Metres for a 1.8 m person: the zone's reach round the breast's centre. 0.125 (G262 r1) reached the other breast and
    // the breastbone, so both breasts and the chest between them moved as one lump; 0.1 keeps each breast its own.
    float breastZoneRadius = 0.1f;
    // Buttocks as whole parts too (G262 r2), like breastZones: a zone on the pelvis behind each.
    bool gluteZones = true;
    float gluteZoneRadius = 0.105f; // metres for a 1.8 m person
    // The breast and buttock zones bounce per axis (JiggleSkin::Zone::sprung, khy/JiggleTissue.h) with these springs.
    // False: the G262 r1 breast zones (one pull, up and down against across), and no buttock zones.
    bool sprungParts = true;
    // Travel in metres for a 1.8 m person (scaled with the body).
    TissueSpring breastSpring;
    TissueSpring gluteSpring = [] {
        TissueSpring s;
        // (G262 r3: up 3.2 sat on a jog's step and ran 47 mm up and down every stride, as much as a breast; firmer and
        // over the steps now)
        s.hz = { 4.2f, 5.0f, 5.2f };
        s.damping = { 0.3f, 0.35f, 0.4f };
        s.travel = { 0.014f, 0.02f, 0.012f };
        return s;
    }();
    JiggleSettings breastSkin = [] {
        JiggleSettings s;
        s.stiffness = 0.15f; s.soften = 0.5f; s.drag = 0.08f; s.airDrag = 0.01f; s.gravity = 0.05f;
        return s;
    }();
    JiggleSettings breast = [] {
        JiggleSettings s;
        s.stiffness = 0.16f; s.soften = 0.5f; s.stretch = 0.18f; s.angleLimit = 32.0f;
        s.drag = 0.1f; s.airDrag = 0.02f; s.gravity = 0.2f;
        return s;
    }();
    JiggleSettings glute = [] {
        JiggleSettings s;
        s.stiffness = 0.26f; s.soften = 0.5f; s.stretch = 0.12f; s.angleLimit = 22.0f;
        s.drag = 0.14f; s.airDrag = 0.02f; s.gravity = 0.25f;
        return s;
    }();
    JiggleSettings skin = [] {
        JiggleSettings s;
        s.stiffness = 0.3f; s.soften = 0.4f; s.drag = 0.16f; s.airDrag = 0.02f; s.gravity = 0.3f;
        return s;
    }();
};
// What a humanoid's soft tissue needs: chains, zones and their positions.
struct HumanoidJiggleSetup {
    std::vector<JiggleRig::Chain> chains;  // for JiggleRig
    std::vector<JiggleSkin::Zone> zones;   // for JiggleSkin
    std::vector<glm::vec3> zonePositions;  // model space, rest pose
    std::vector<size_t> breastZones;       // which of `zones` are the breasts (left, right)
    std::vector<size_t> gluteZones;        // which of `zones` are the buttocks (left, right)
    std::vector<std::string> missing;      // what couldn't be found (logged by the caller)
    std::vector<int> addedBones;
};
// Adds jiggle for a humanoid's soft tissue to a model.
HumanoidJiggleSetup addHumanoidSoftTissue(ModelData& model, const HumanoidSoftTissue& options);

// ---------------------------------------------------------------------
// A soft body: a lattice of particles filling a box, kept in shape by
// shape matching over every 2x2x2 cell of the lattice (each cell's best
// rigid fit pulls its 8 particles back; overlapping cells make the whole
// thing act as one piece of jelly that can still dent locally). Balls
// (spheres with their own velocity) collide with it both ways: they dent
// the jelly and the jelly pushes them back, which is what makes them
// bounce.
class JellyBody {
public:
    // The box, lattice, stiffness, damping, floor and mass of the jelly.
    struct Params {
        glm::vec3 min{ -0.5f, 0.0f, -0.5f }, max{ 0.5f, 0.6f, 0.5f };
        glm::ivec3 cells{ 6, 4, 6 };   // lattice cells per axis (particles = cells + 1)
        float stiffness = 0.35f;       // 0..1 shape-matching pull per iteration
        int iterations = 3;
        float damping = 0.02f;         // velocity lost per step
        float gravity = -9.81f;
        float floorY = 0.0f;
        float floorFriction = 0.9f;    // 0..1: sliding motion lost where a particle touches the floor
        bool pinBottom = true;         // bottom layer glued to the floor (a jelly on a plate)
        float mass = 4.0f;             // kg, whole body
        float stepHz = 120.0f;
    };
    // A ball in the jelly: position, speed, size, mass and bounce.
    struct Ball {
        glm::vec3 pos{ 0.0f }, vel{ 0.0f };
        float radius = 0.1f;
        float mass = 0.3f;
        float restitution = 0.5f; // extra bounce off the floor
    };

    // An empty jelly (no particles).
    JellyBody() = default;
    // A jelly from `p`, at rest.
    explicit JellyBody(const Params& p);

    // Something solid the jelly lies on or squeezes against, on its real faces: the model's distance map
    // (khy/DistanceMap.h, baked once) and where the model stands. The jelly does not move it; what the jelly
    // pushed on it is in pushes(), for the game to pass on.
    struct Solid {
        const DistanceMap* map = nullptr;
        glm::mat4 place{1.0f};
        float friction = 0.5f; // 0..1: sliding motion lost where a particle touches it
    };

    // Moves the jelly and the balls by dt seconds.
    void step(float dt, std::vector<Ball>& balls);
    // The same, with solids: no particle ends a step inside one.
    void step(float dt, std::vector<Ball>& balls, const std::vector<Solid>& solids);
    // What the jelly pushed on a solid during the last step(): its weight, and more when it lands or is squeezed.
    // For a solid that is a body in the physics world: RigidWorld::addImpulse(body, push.impulse, push.at).
    struct Push {
        glm::vec3 impulse{0.0f}; // N s over that step, world space
        glm::vec3 at{0.0f};      // where it pushed, world space (the middle of the touching particles, by push)
    };
    // One for each solid of the last step(), in the same order.
    const std::vector<Push>& pushes() const { return m_pushes; }
    // Pushes the jelly at a point.
    void poke(const glm::vec3& at, const glm::vec3& impulse, float radius);

    // The render surface: a grid of `res` quads per box face, embedded in
    // the lattice (trilinear), smooth normals. Rebuilt by deform().
    void buildSurface(int res);
    // Moves the surface with the lattice and works out its normals.
    void deform();
    // The surface's positions.
    const std::vector<glm::vec3>& surfacePositions() const { return m_surfPos; }
    // The surface's normals.
    const std::vector<glm::vec3>& surfaceNormals() const { return m_surfNrm; }
    // The surface's UVs.
    const std::vector<glm::vec2>& surfaceUvs() const { return m_surfUv; }
    // The surface's triangles.
    const std::vector<uint32_t>& surfaceIndices() const { return m_surfIdx; }

    // Where a point given in the rest shape is now (trilinear in the
    // lattice): things suspended in the jelly move with it.
    glm::vec3 deformedPoint(const glm::vec3& restPosition) const;
    // The lattice particles now.
    const std::vector<glm::vec3>& particles() const { return m_x; }
    // How many particles there are.
    size_t particleCount() const { return m_x.size(); }
    // How far the lattice is from its rest shape: mean particle displacement (m).
    float deformation() const;
    // The settings.
    const Params& params() const { return m_p; }
    // The settings, to change (reset() applies a new box or lattice).
    Params& params() { return m_p; }
    // Back to rest: the lattice built from params() again.
    void reset();

private:
    // A particle's index in the lattice.
    size_t id(int x, int y, int z) const { return (static_cast<size_t>(z) * (static_cast<size_t>(m_p.cells.y + 1)) + static_cast<size_t>(y)) * (static_cast<size_t>(m_p.cells.x + 1)) + static_cast<size_t>(x); }
    // One step of `h` seconds: integrate, shape-match the cells, collide with the floor and the balls.
    void substep(float h, std::vector<Ball>& balls, const std::vector<Solid>& solids);
    Params m_p;
    std::vector<glm::vec3> m_rest, m_x, m_prev, m_goal;
    std::vector<float> m_goalW;
    std::vector<glm::quat> m_cellRot; // warm start for each cell's rotation
    std::vector<uint8_t> m_pinned;
    float m_accum = 0.0f;
    float m_particleMass = 0.0f;
    std::vector<Push> m_pushes;
    std::vector<float> m_pushWeight;
    // surface embedding
    struct Embed { uint32_t cell; glm::vec3 w; };
    std::vector<Embed> m_embed;
    std::vector<glm::vec3> m_surfPos, m_surfNrm;
    std::vector<glm::vec2> m_surfUv;
    std::vector<uint32_t> m_surfIdx;
};

// Rotation part of a 3x3 matrix, iteratively (Mueller et al. 2016, "A
// robust method to extract the rotational part of deformations"), warm
// started from `q`. Exposed for tests.
void extractRotation(const glm::mat3& a, glm::quat& q, int iterations = 8);

} // namespace khy
