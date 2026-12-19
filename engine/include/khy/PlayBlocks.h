#pragma once
// Credit: original (no outside source): the Simple mode palette and the bat, from Kees's play-to-make design (docs/PLAY_TO_MAKE.md); pure
// logic with no outside technique.

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

// Building blocks for Simple mode ("make the game while playing it",
// docs/PLAY_TO_MAKE.md): the big-icon palette a five-year-old drags
// things out of, and the bat that knocks characters over. Pure logic, no
// rendering or physics, so the three levels (Simple palette, node graph,
// Lua) can share it and it is unit-tested (tests/test_play_blocks.cpp).

// What a block is: a character, a prop, a tool or an animal.
enum class PlayBlockKind : uint8_t {
    Character, // placed in the world; ragdolls when hit
    Prop,      // placed in the world
    Tool,      // held: what a click does (the bat)
    Animal,    // placed in the world; lives on the AI core in Play (khy::ai)
};

// One block of Simple mode: its id, label, kind and the assets it can use.
struct PlayBlock {
    std::string id;                  // stable: "person", "bat", ...
    std::string label;               // what the palette shows under the icon
    PlayBlockKind kind = PlayBlockKind::Prop;
    // Catalog asset names that can stand for this block, most wanted
    // first. Characters pick one at random from those present, so every
    // person dragged out looks different.
    std::vector<std::string> assets;
    bool randomAsset = false;
    // Size it comes out at (some packs' animals are made metres tall).
    float scale = 1.0f;
    // Animals: its AiWorld species ("sheep"), which its recipe adds it as
    // (playBlockRecipe: When put down -> Be a "sheep").
    std::string species;
    // Stays where it is put in Play mode: never a loose body that tumbles,
    // never made breakable by itself (a door swings on its hinge instead).
    bool fixed = false;
    // Its recipe (the graph that makes it do things, khy::NodeGraph JSON),
    // when it comes from a block file; empty: the built-in one, if any
    // (playBlockRecipe in khy/NodeGraph.h).
    std::string recipe;
};

// The palette as data (docs/PLAY_TO_MAKE.md "Blocks from files"): a new
// block is a file, not C++. JSON or YAML (khy/DataFile.h):
//
//   { "blocks": [ { "id": "trampoline", "label": "Bounce", "kind": "prop",
//                   "assets": ["SM_Prop_BoostPad_01"], "fixed": true,
//                   "recipe": { "nodes": [...], "links": [...] } } ] }
//
// kind is "character", "prop" (the default), "tool" or "animal"; "random"
// picks one of the assets each time; "scale" and "species" as above. A
// single block may also be the whole file (no "blocks" list). False with
// `error` (and `out` untouched) when anything is wrong: a missing id or
// label, an unknown kind, no assets, a recipe that isn't a graph.
bool playBlocksFromText(const std::string& text, std::vector<PlayBlock>& out, std::string* error = nullptr);
// The blocks as {"blocks": [...]} JSON, pretty; defaults (scale 1, not random...) left out.
std::string playBlocksToJson(const std::vector<PlayBlock>& blocks);
// Adds `more` to `into`: a block with an id already there replaces it (a
// game's own "ball"), new ones go at the end in their order.
void mergePlayBlocks(std::vector<PlayBlock>& into, const std::vector<PlayBlock>& more);
const char* playBlockKindName(PlayBlockKind kind); // "character", "tool", "animal" or "prop"

// The Simple palette: a person, a bat, a crate, a barrel, a ball, a cone,
// a door (tap it: it opens, tap again: it shuts; playBlockRecipe), and farm animals (a sheep, a cow, a pig, a horse: Quaternius' CC0 Farm
// Animals).
// Asset names are from the Synty packs the project uses (POLYGON City
// Characters / Fantasy Characters, POLYGON Prototype); anyone without
// them simply doesn't see those blocks (see availableAssets).
std::vector<PlayBlock> defaultPlayBlocks();

// A door swinging on its hinge (the "door" block, play.open / play.close).
// The hinge is the vertical edge at one end of the door's width (the wider
// of its model x and z), in the middle of its thickness, so it works
// whatever the model's own pivot is. Positive angles open it away from +z
// (the side the model faces) for a door that is wide along x.
struct DoorSwing {
    float angle = 0.0f;          // degrees now
    float target = 0.0f;         // where it is going: 0 shut, openDegrees open
    float openDegrees = 90.0f;
    float degreesPerSecond = 200.0f;
    // True when the door is open.
    [[nodiscard]] bool open() const { return target != 0.0f; }
    // Opens or closes the door.
    void setOpen(bool open) { target = open ? openDegrees : 0.0f; }
    // Moves toward the target; true while it is moving.
    bool update(float dt);
};
// The model-space turn about the hinge for `angleDegrees`, given the
// door's model bounds. Identity at 0.
glm::mat4 doorHingeTransform(const glm::vec3& boundsMin, const glm::vec3& boundsMax, float angleDegrees);

// The block's assets that `exists` says are on disk, in the block's order.
std::vector<std::string> availableAssets(const PlayBlock& block, const std::function<bool(const std::string&)>& exists);

// Which asset a block uses this time: the first available one, or (for
// randomAsset blocks) available[pick % size]. Empty if none is available.
std::string chooseAsset(const PlayBlock& block, const std::vector<std::string>& available, uint32_t pick);

// Yaw (degrees, about +Y, the engine's placement convention: a model's +Z
// ends up pointing at (sin yaw, 0, cos yaw)) that turns something at
// `position` to face `viewer`. 0 if they're on top of each other.
float yawToFace(const glm::vec3& position, const glm::vec3& viewer);

// A long, thin model (a bat) described along its length: `axis` is a unit
// vector in model space from the handle to the thick end, `handle` the
// handle's end point. Found from the vertices: the longest bounds axis,
// oriented so the end with the wider cross-section is the far one.
struct LongAxis {
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    glm::vec3 handle{0.0f};
    float length = 0.0f;
};
// Finds the long axis of a set of points.
LongAxis findLongAxis(const std::vector<glm::vec3>& points);

// A controller as a pointer (Simple mode on a gamepad): the left stick
// moves a cursor, so every drag-and-click in the palette and the world
// works the same as with a mouse or a finger.
struct PadPointerSettings {
    float deadzone = 0.2f;        // stick deflection that does nothing (worn sticks drift)
    float pixelsPerSecond = 900.0f; // at full tilt, on a 720-pixel-tall screen
    float curve = 2.0f;           // deflection^curve: small tilts for aiming, full tilt to cross the screen
};
// How far the cursor moves this frame for a stick deflection (-1..1 per
// axis). `screenHeight` scales the speed so it takes the same time to
// cross any screen.
glm::vec2 padPointerStep(const glm::vec2& stick, float dt, float screenHeight, const PadPointerSettings& settings = {});
// The palette cell to jump to from `cursor` with the shoulder buttons:
// `direction` +1 = the next cell to the right, -1 = to the left, wrapping
// around. `centers` in left-to-right order. -1 if there are none.
int stepPaletteCell(const std::vector<glm::vec2>& centers, const glm::vec2& cursor, int direction);

// A horizontal bat swing, right-handed: the bat sweeps from the swinger's
// left, through straight ahead, to the right, around `pivot` (the
// swinger's shoulder). Angle 0 = straight ahead along `forward`.
struct SwingSettings {
    float swingSeconds = 0.26f;   // the fast part, the only part that hits
    float maxStepSeconds = 0.05f; // longer frames (a hitch) advance the swing by this much, so it's still seen
    float holdSeconds = 0.30f;    // follow-through pose, then the bat goes away
    float startDegrees = -80.0f;  // negative = to the left
    float endDegrees = 95.0f;
    float innerReach = 0.35f;     // hands, from the pivot (m)
    float reach = 1.25f;          // bat tip, from the pivot (m)
    float pivotHeight = 1.15f;    // shoulder height above the ground (m)
    float maxPushSpeed = 9.0f;    // m/s given to what is hit, at full swing speed
    float minPushSpeed = 4.0f;    // m/s at least: a hit always knocks things over, even at the swing's slow ends
    float lift = 2.5f;            // m/s upward on a hit, so hit things leave the ground
};

// A bat swing: where to stand, how the swing turns, and what it hits.
class BatSwing {
public:
    explicit BatSwing(SwingSettings settings = {});

    // Where to stand so the sweet spot (80% of the reach, angle 0) passes
    // through `target`, swinging toward `forward` (only its XZ part counts).
    glm::vec3 pivotFor(const glm::vec3& target, const glm::vec3& forward) const;

    // Starts a swing; false (and nothing changes) if one is still going.
    [[nodiscard]] bool start(const glm::vec3& pivot, const glm::vec3& forward);
    // Advances time. Returns true while the bat is out (swing + hold).
    bool update(float dt);

    // True while swinging.
    bool active() const { return m_phase != Phase::Idle; }
    // True during the part of the swing that can hit.
    bool hitting() const { return m_phase == Phase::Swing; }
    // The swing's angle, in degrees.
    float angleDegrees() const { return m_angle; }
    // The point the bat turns around.
    const glm::vec3& pivot() const { return m_pivot; }
    // Unit, horizontal: from the pivot along the bat, at `degrees`.
    glm::vec3 direction(float degrees) const;
    glm::vec3 direction() const { return direction(m_angle); } // at the bat's angle now

    // What the bat hit between the previous update and this one: its path
    // (the segment from the hands to the tip, swept through the angles in
    // between) against a box. `push` is the velocity to give what was hit:
    // along the swing, a little away from the swinger, and up.
    struct Hit {
        bool hit = false;
        glm::vec3 point{0.0f};
        glm::vec3 push{0.0f};
        float degrees = 0.0f;     // the bat's angle when it hit
    };
    // Checks the bat against a box; returns what it hit.
    Hit sweep(const glm::vec3& boxMin, const glm::vec3& boxMax) const;

    // The swing settings.
    const SwingSettings& settings() const { return m_settings; }

private:
    // Idle; Swing = the turn that can hit; Hold = the follow-through after it.
    enum class Phase : uint8_t { Idle, Swing, Hold };
    float angleAt(float t) const;        // t = seconds into the swing
    float angularSpeedAt(float t) const; // degrees per second at t

    SwingSettings m_settings;
    Phase m_phase = Phase::Idle;
    float m_time = 0.0f;
    float m_angle = 0.0f, m_prevAngle = 0.0f;
    float m_sweptFrom = 0.0f, m_sweptTo = 0.0f; // swing time the last update covered
    bool m_swept = false;        // the last update moved the bat through the swing
    glm::vec3 m_pivot{0.0f};
    glm::vec3 m_forward{0.0f, 0.0f, -1.0f}, m_right{1.0f, 0.0f, 0.0f};
};

} // namespace khy
