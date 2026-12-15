#pragma once
// Soft parts that bounce with the body (G262): a breast, a buttock. One zone of JiggleSkin moved as a whole by one of
// three solvers, the same parameters for each, so they can be compared side by side on the same body:
//   Springs - a damped spring per axis of the part's own frame (across, up, out), driven by how the body speeds up and
//             slows down. Microseconds for a whole character; the default.
//   Jolt    - a closed soft body (a filled bag: RigidWorld cloth, Jolt's pressure soft body) with its back held on the
//             body, in a physics world of its own.
//   Femfx   - a dome of tetrahedra (AMD FEMFX finite elements) with its back held on the body, in a scene of its own.
// Each takes the zone frames every frame and gives back where each part's middle is pushed to; JiggleSkin moves the
// skin round it (khy/JigglePhysics.h). Pure interface here; docs/JIGGLE.md "Bounce per part".
//
// Ideas learned from, written anew (nothing copied):
//  - A breast on a running body as a damped mass on a spring in three directions, its travel measured per direction:
//    J. Scurr, J. White, W. Hedger, "The effect of breast support on the kinematics of the breast during the running
//    gait cycle", J. Sports Sciences 28(10), 2010 (unsupported breasts move most up and down, then side to side).
//  - Rayleigh damping (C = a M + b K) as FEMFX takes it: a = 2 zeta omega damps a mode of omega by zeta.

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// A world-space collider the points are pushed out of: a sphere when a
// and b are equal, a capsule otherwise. Personal colliders (the chest,
// the upper arms) keep breasts from swinging through the body. Defined
// here so this header compiles on its own; khy/JigglePhysics.h includes it.
struct JiggleCollider {
    glm::vec3 a{ 0.0f }, b{ 0.0f };
    float radius = 0.1f;
};

// How one soft part bounces, per axis of its own frame: x across the body (left and right), y up, z out of the body
// (a breast's front, a buttock's back).
struct TissueSpring {
    // Bounces per second each way: lower is softer and swings further and slower. G262 r3 (BUILD films on 3edd1a10e: the
    // breasts went 81.8 mm up and down at a jog, at a sprint and at the stop alike, every stride at the end of their travel):
    // up and out were 2.6 and 3.6, right on a jog's and a sprint's steps (2.7-3.4 a second), so each step pumped the
    // bounce up to its limit. Now over the steps: a step moves the part about half the body's own bob, a stop still swings
    // it round its middle.
    glm::vec3 hz{ 3.2f, 4.4f, 4.4f };
    // Share of the damping that stops a bounce without overshoot (0 = bounces on and on, 1 = settles at once).
    glm::vec3 damping{ 0.25f, 0.3f, 0.35f };
    // The most it moves each way (metres): it eases into this, never stops hard on it.
    glm::vec3 travel{ 0.03f, 0.04f, 0.025f };
    // 0..1: 0 = no bounce at all.
    float blend = 1.0f;
};

// One part as the solvers see it: its spring and its size round its middle, in its own frame.
struct TissueZone {
    TissueSpring spring;
    // Half its size across, up and out (metres). The soft solvers build a dome this size: its back is held on the
    // body at -half.z, it bulges out to +half.z. The contact test (a stick) treats it as this ellipsoid.
    glm::vec3 half{ 0.07f, 0.07f, 0.045f };
    float density = 1000.0f; // kg/m^3 (fat and gland: about water)
    // Springs only: the share of a press (a stick) the part moves away as a whole; the rest dents the skin where it
    // presses (JiggleSkin). The soft solvers dent and move by themselves.
    float give = 0.5f;
};

// Which solver moves the parts.
enum class TissueKind : uint8_t { Springs, Jolt, Femfx };
// "springs", "jolt" or "femfx".
const char* tissueKindName(TissueKind kind);
// Reads a solver's name; false for an unknown one.
[[nodiscard]] bool parseTissueKind(const std::string& text, TissueKind& out);

// Moves soft parts with the body; one of the three solvers above.
class TissueSolver {
public:
    virtual ~TissueSolver() = default;
    // Which solver this is.
    virtual TissueKind kind() const = 0;
    // One frame of dt seconds. frames: each part's frame now, world space (origin = its middle where the animation
    // puts it, columns x, y, z = across, up, out, unit length). colliders: things that touch the parts (a stick),
    // world space; empty = none. offsets: where each part's middle is pushed from its frame's origin, world space
    // (resized to the parts).
    virtual void update(const std::vector<glm::mat4>& frames, const std::vector<JiggleCollider>& colliders, float dt,
                        std::vector<glm::vec3>& offsets) = 0;
    // Forgets the motion (a teleport, a cut).
    virtual void reset() = 0;
    // New parameters for the parts (sliders), same count. The soft solvers build their bodies again.
    virtual void retune(const std::vector<TissueZone>& zones) = 0;
    // Points it moves in all (spring ends, soft-body vertices, finite-element vertices), for the cost line.
    virtual size_t points() const = 0;
    // Milliseconds the last update() took.
    double lastMs() const { return m_lastMs; }

protected:
    double m_lastMs = 0.0;
};

// A solver of `kind` for these parts; null when the build has no such solver (FEMFX off) or it failed to start
// (`why` says which).
std::unique_ptr<TissueSolver> makeTissueSolver(TissueKind kind, const std::vector<TissueZone>& zones, std::string* why = nullptr);
// The FEMFX one (engine/src/backends/femfx/FemfxTissue.cpp); null in a build without FEMFX. makeTissueSolver calls it.
std::unique_ptr<TissueSolver> makeFemfxTissue(const std::vector<TissueZone>& zones, std::string* why);

// How far a capsule or sphere reaches into a part: the part as an ellipsoid of `half` round `centre` in `frame`'s
// axes. Returns the depth (metres, <= 0 = not touching) and, when touching, the point on the part's surface nearest
// the collider and the way out of the part there (world, unit).
float tissueContact(const glm::mat4& frame, const glm::vec3& centre, const glm::vec3& half, const JiggleCollider& c,
                    glm::vec3* surface = nullptr, glm::vec3* out = nullptr);

} // namespace khy
