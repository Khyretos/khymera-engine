#pragma once

// The soft-body lab's building blocks (task 182, research/souls-dungeon-tools.md
// section 8): FEM muscle cages over a skeleton, a wooden shield and a steel
// sword as FEM bodies held by their grips, and an arrow that slows inside
// what it passes through. Pure geometry and maths, no FEMFX: unit-tested in
// tests/test_soft_body_lab.cpp; khy/SoftBodyBench.h runs them in a FEMFX
// scene (the physics bench's Bodies lab and `khy_physics_lab bodies`).
//
// Ideas learned from, reimplemented here (nothing copied):
//  - Muscle cage with inner nodes on the bone: the "embedded skeleton" set-up of
//    J. Kim and N. S. Pollard, "Fast simulation of skeleton-driven deformable
//    body characters", ACM TOG 30(5), 2011 (bone-attached nodes are boundary
//    conditions, the flesh around them is FEM), and AMD FEMFX's own kinematic
//    vertices (FM_VERT_FLAG_KINEMATIC, FEMFX Overview & Integration.pdf).
//  - Arrow resistance: Poncelet's penetration law F = a + b v^2 (J.-V. Poncelet,
//    1829; the usual starting point in terminal ballistics, e.g. Backman and
//    Goldsmith, "The mechanics of penetration of projectiles into targets",
//    Int. J. Eng. Sci. 16, 1978) plus a friction term per metre of shaft inside,
//    which is what makes a long shaft keep slowing after the head is through.
//  - Disc cross sections from a square grid: P. Shirley and K. Chiu, "A low
//    distortion map between disk and square", J. Graphics Tools 2(3), 1997.

#include "khy/TetMeshAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy::softlab {

// ---------------------------------------------------------------- bodies

// One bone with the flesh around it: from joint `a` to joint `b` (rest pose,
// body space: feet at y = 0, facing +Z), a round section `radius` thick.
struct Segment {
    std::string name;
    glm::vec3 a{ 0.0f }, b{ 0.0f, 1.0f, 0.0f };
    float radius = 0.05f;
};

// A standing person `height` tall, guard pose: the left forearm forward at
// chest height (it holds the shield), the right arm hanging. Ten segments:
// pelvis, chest, head, upper arms, forearms, thighs, shins.
std::vector<Segment> humanoidSegments(float height = 1.8f);
// Index of the named segment, -1 if none.
int findSegment(const std::vector<Segment>& segments, const std::string& name);

// The segment's frame: origin at `a`, +Y along the bone, +Z as close to the
// body's forward (+Z) as the bone allows. Maps cage space to body space.
glm::mat4 segmentFrame(const Segment& s);

// How to build a muscle cage: cell size and cells across.
struct CageOptions {
    float cellSize = 0.1f;      // m along the bone (at most 2.5x the cells across); smaller = more tets
    int crossCells = 4;         // cells across the section (even, >= 2)
    float boneFraction = 0.5f;  // inner part of the section held on the bone (0..1)
};

// The flesh of one segment as a tetrahedral mesh in body space: a tube of
// crossCells x crossCells x n cells around the bone (a square grid bent into
// a disc), the grid's inner nodes pinned to the bone, the rest free.
struct Cage {
    TetMeshData mesh;
    std::vector<uint32_t> pinned;  // vertices on the bone
    glm::mat4 restFrame{ 1.0f };   // segmentFrame() at build time
};
// Builds a soft cage around a bone segment.
Cage buildMuscleCage(const Segment& s, const CageOptions& o = {});

// ---------------------------------------------------------------- held items

// A tet mesh in its own space plus the vertices a hand (or a strap) holds.
struct HeldMesh {
    TetMeshData mesh;
    std::vector<uint32_t> grip;
};

// A straight sword: grip from y = 0 to gripLength, the blade above it to
// gripLength + bladeLength; width along X, thickness along Z. The grip's
// vertices are the held ones.
struct SwordOptions {
    float gripLength = 0.2f;
    float bladeLength = 0.8f;
    float width = 0.05f;
    float thickness = 0.012f; // thinner fails FEMFX's tet aspect check at 12 cells
    int cellsAlong = 12;  // fewer fail FEMFX's tet aspect check; more need more solver iterations
};
// Builds a sword mesh.
HeldMesh buildSword(const SwordOptions& o = {});

// A round wooden shield: a board in the XY plane, `thickness` along Z (front
// face toward +Z), cut from a cells x cells grid to a disc. The held vertices
// are a small patch in the middle of the back face (the strap and handle).
struct ShieldOptions {
    float diameter = 0.6f;
    float thickness = 0.03f;
    int cells = 12;
    float gripRadius = 0.08f;
};
// Builds a shield mesh.
HeldMesh buildShield(const ShieldOptions& o = {});

// ---------------------------------------------------------------- arrows

// How hard a material is to push an arrow through (Poncelet + shaft friction):
// force = (head inside ? cut + quadratic * v^2 : 0) + friction * metres of
// shaft inside. Defaults: soft tissue, so a 30 g arrow at 55 m/s goes through a
// thigh and stops in a chest.
struct Resistance {
    float cut = 60.0f;        // N, the head parting the material
    float quadratic = 0.02f;  // N s^2/m^2
    float friction = 60.0f;   // N per metre of shaft inside (small next to the head's cut)
};
// How flesh resists a cut.
Resistance fleshResistance();
// How wood resists a cut.
Resistance woodResistance();

// An arrow: where it is and how it flies.
struct Arrow {
    glm::vec3 tip{ 0.0f };
    glm::vec3 dir{ 0.0f, 0.0f, -1.0f }; // unit, from nock to tip
    float speed = 55.0f;                // m/s
    float length = 0.75f;               // m
    float mass = 0.03f;                 // kg
    bool stuck = false;                 // stopped: in something, or in the floor or a wall
    int stuckIn = -1;                   // what it stopped in (the caller's index), -1 = the floor or a wall
    float entrySpeed = -1.0f;           // speed when the head first went into something (-1 = not yet)
    float exitSpeed = -1.0f;            // speed once the whole arrow is out the other side (-1 = not yet)
    bool headInside = false;            // the head was inside something last substep
    bool shaftInside = false;           // any of it was inside something last substep
};

// What lies at a point: -1 nothing, else the caller's index of the thing
// (an object), with its resistance.
struct TissueHit {
    int object = -1;
    Resistance resistance;
};

// Moves the arrow by dt (gravity, then resistance from every sample of the
// shaft inside something, in substeps no longer than maxStep metres so it
// never jumps over a limb). `query` says what is at a point. The floor (y = 0)
// and walls (`wallZ`: a plane z = wallZ facing +Z, NaN = none) stop it.
// `push(point, impulse, object)` gets the momentum the arrow gave the material
// at each inside sample (N s, along the flight), for the material to dent.
struct ArrowStepOptions {
    int samples = 8;          // points along the shaft
    float maxStep = 0.02f;    // m per substep
    float gravity = 9.81f;
    float wallZ = -1e30f;     // no wall by default
};
// Moves an arrow forward by dt seconds, asking the tissue what it hit.
void stepArrow(Arrow& a, float dt, const std::function<TissueHit(const glm::vec3&)>& query,
               const std::function<void(const glm::vec3&, const glm::vec3&, int)>& push, const ArrowStepOptions& o = {});

// Point inside a tetrahedron (with a small tolerance). Barycentric weights out.
bool pointInTet(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                glm::vec4* weights = nullptr);

// ---------------------------------------------------------------- swings

// A scripted swing of a held sword for the lab: the arm and blade turn about
// the shoulder from `startAngle` to `endAngle` (radians, about `axis`) in
// `swingSeconds`, hold `holdSeconds`, and come back in `returnSeconds`.
// Angle 0 points the arm and blade straight at `target`; the swing stops
// short of it by `stopShort` radians when the blade would otherwise go
// through (the blade bends against what it hits, it never passes it).
struct Swing {
    glm::vec3 shoulder{ 0.0f };
    glm::vec3 target{ 0.0f };
    glm::vec3 axis{ 0.0f, 0.0f, 1.0f };  // unit; perpendicular to (target - shoulder)
    float armLength = 0.55f;
    float startAngle = -1.9f;
    float endAngle = 0.12f;              // a little past the target: the blade presses into it
    float swingSeconds = 0.24f;
    float holdSeconds = 0.12f;
    float returnSeconds = 0.6f;
    // How long the swing lasts.
    float duration() const { return swingSeconds + holdSeconds + returnSeconds; }
    // Angle at time t (0..duration): speeding up to the stop, eased on the way back.
    float angleAt(float t) const;
    // The hand's grip frame at time t: origin at the hand, +Y along the blade,
    // +X the edge leading the swing, +Z against the swing axis.
    glm::mat4 gripAt(float t) const;
};

// ---------------------------------------------------------------- sleeping

// "Awake only where something happens": a body part sleeps once nothing in
// it has moved faster than `speed` (m/s, relative to its bone) for `seconds`.
struct SleepRule {
    float speed = 0.04f;
    float seconds = 0.4f;
};
// Per-part counter: feed it the fastest vertex speed each step; true when it
// should go to sleep now (once; reset() after it wakes).
class SleepTimer {
public:
    bool feed(float maxSpeed, float dt, const SleepRule& rule); // see above
    void reset() { m_still = 0.0f; m_slept = false; }            // it woke: count again
    bool slept() const { return m_slept; }                       // feed said sleep and it has not been reset

private:
    float m_still = 0.0f;
    bool m_slept = false;
};

} // namespace khy::softlab
