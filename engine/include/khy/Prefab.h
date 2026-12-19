#pragma once

#include "khy/ShapeFit.h"
#include "khy/Wires.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Prefabs (task 158-5, docs/EDITOR.md "Prefabs"): a model plus named parts
// that belong to it: the light in a lantern, where a torch's fire starts,
// the hand socket on a sword's grip, a crackle sound, a candle on a table.
// One file per prefab (<game>/prefabs/<name>.prefab.json), placed with
// prefab.spawn in Lua or from the editor's Assets; every copy follows the
// file, and the parts move with their model. The file is plain data: at
// spawn time each part becomes the light, emitter, sound or model it names,
// so a prefab costs what its parts cost and nothing more.

namespace prefab {

// What a part of a prefab is: a light, a sound and so on.
enum class PartKind : uint8_t {
    Light,  // a point light: colour, intensity, range, shadows
    Effect, // a particle effect by name (fx.names()), started at spawn
    Sound,  // a sound, looping: a file of the game's own (assets/...) or an event of the sound library
    Model,  // another model (pack asset or game path), moving with this one
    Socket, // a named place and turn to hold or attach things (a hand on a grip)
    Origin, // a named point where something starts (fire, muzzle flash, a spell)
    Prefab, // another prefab placed inside this one (a scene in a scene): a guard with his sword, a crate stack
    Count,
};

const char* kindName(PartKind kind);                     // "light", "effect", ...
bool kindFromName(const std::string& name, PartKind& out); // false: not a kind
// A Sound part's asset names a sound file of the game's own (a path like "assets/sounds/fire.ogg", relative to the
// game's folder: true) or an event of the sound library ("fire.torch": false). G90: a new game has no library.
bool soundIsFile(const std::string& asset);

// One part of a prefab: its name, kind and place.
struct Part {
    std::string name; // unique in its prefab ("flame", "grip"); Lua finds parts by it
    PartKind kind = PartKind::Origin;
    glm::vec3 position{ 0.0f };      // metres, in the model's own space
    glm::vec3 rotationDegrees{ 0.0f }; // pitch (x), yaw (y), roll (z): turned by yaw, then pitch, then roll
    // Light
    glm::vec3 color{ 1.0f, 0.72f, 0.42f };
    float intensity = 2.0f;
    float range = 6.0f;
    bool shadows = false;
    bool inverseSquare = false; // fades with the square of the distance too, as light.point's inverseSquare (a street lamp's pool)
    // G837: a spot when spotOuter > 0 (degrees from its axis; full light within spotInner): it shines along the part's
    // own -y, turned by rotationDegrees and the copy, so a lamp turned over shines up. 0: a point light.
    float spotInner = 0.0f;
    float spotOuter = 0.0f;
    // Effect, Sound, Model, Prefab: what it is (an effect name, a sound event, a model asset, a prefab's name)
    std::string asset;
    float scale = 1.0f;  // Effect: size; Model, Prefab: uniform scale
    float volume = 1.0f; // Sound

    glm::mat4 local() const; // its place and turn in the model's space
};

// G837: which way a light part shines in the world: its world matrix's -y (prefab::partWorld), unit length.
glm::vec3 lightTravels(const glm::mat4& partWorld);
// The rotationDegrees (pitch, yaw; roll 0) that turn a light part's -y to `travels` (a spot moved into the scene).
glm::vec3 rotationForTravels(const glm::vec3& travels);

// Components (the Inspector's "+ Add component", docs/EDITOR.md "Components"): what a copy does in the game, beside
// what it looks like. Each one is off until added; a file without them loads as before.

// What made the model when it is a built-in shape (khy/ShapeMesh.h): the editor makes the model file again from this.
struct ShapeInfo {
    std::string kind;          // "cube", "sphere", "capsule", "plane", "cylinder"; "" = the model is a file of its own
    glm::vec3 size{ 1.0f };    // metres (khy::shapes::sizeMeaning)
    int segments = 24;         // steps round a curve
    bool hasColour = false;    // "colour" given: the shape's own colour (its .mtl is written from it); else the kind's default
    glm::vec3 colour{ 1.0f };  // 0 to 1 red, green, blue (G103: a picked colour is the colour, not a tint over blue)
    bool empty() const { return kind.empty(); } // no component of this kind
};

// How physics moves it. None: it has no body (a picture only, things pass through it).
enum class Motion : uint8_t { None, Static, Dynamic, Kinematic, Count };
const char* motionName(Motion motion);                    // "none", "static", "dynamic", "kinematic"
bool motionFromName(const std::string& name, Motion& out); // "static", "dynamic", "kinematic"; false for anything else

// The rigid body: how it moves and how heavy it is.
struct BodyInfo {
    Motion motion = Motion::None;
    float mass = 1.0f;     // kg (dynamic)
    float friction = 0.6f; // 0 ice .. 1 rubber
    float bounce = 0.1f;   // 0 dead .. 1 a rubber ball
};

// Which shape the physics sees: a box, a ball, a capsule, or the model's own triangles (only for static and
// kinematic bodies; a moving one then uses its box).
// Fitted: a few convex parts fitted to the model by Make from the mesh (khy/ShapeFit.h), one compound shape; Mesh: the model's own triangles.
enum class ColliderShape : uint8_t { Box, Sphere, Capsule, Mesh, Fitted, Count };
const char* colliderName(ColliderShape shape); // the collider's name as saved
bool colliderFromName(const std::string& name, ColliderShape& out); // false for an unknown name

// The collision shape, in the model's own space (before the copy's scale).
struct ColliderInfo {
    bool on = false;
    ColliderShape shape = ColliderShape::Box;
    bool autoFit = true;           // follow the model's box: the sizes below are filled from it
    glm::vec3 center{ 0.0f, 0.5f, 0.0f };
    glm::vec3 halfSize{ 0.5f };    // Box
    float radius = 0.5f;           // Sphere, Capsule
    float halfHeight = 0.5f;       // Capsule: half its straight middle
    std::vector<shapefit::Frustum> parts; // Fitted: the parts, in the model's space (the middle above is the body's origin)
};

// A trigger area: a box that notices who walks or falls into it (prefab.inside in Lua), without being solid.
struct TriggerInfo {
    bool on = false;
    glm::vec3 center{ 0.0f, 0.5f, 0.0f };
    glm::vec3 halfSize{ 0.75f };
    bool onlyPlayer = false; // notices only the player (the game's character and copies with Player control), not crates or enemies (G96)
};

// Breakable: it breaks after this many hits (game scripts hit it with prefab.hit; docs/EDITOR.md "Components").
struct BreakableInfo {
    bool on = false;
    int hits = 5;
};

// Player control, no code (lessons, G55): the arrow keys or WASD (the "move" action) walk it, "jump" (Space, pad A)
// jumps when it stands on something. With a dynamic rigid body it is pushed and stays upright; without one it slides.
struct PlayerInfo {
    bool on = false;
    float speed = 4.0f; // metres a second
    float jump = 5.0f;  // metres a second upwards
    int winAt = 0;      // the score that wins the game (pickups, G64); 0: no win
    bool animate = true; // a rigged model plays idle, walk, jog and a jump by itself (G105); off: the model stays as it is
};

// Chase, no code (lessons, G96): while the game runs it moves towards its target at a set speed and stops a little short of it.
// The target is "" (the nearest player: a copy with Player control, or the game's character) or the name of another prefab (the nearest
// copy of it). With a dynamic rigid body it is pushed along and gravity stays; without one it slides at the height it has.
struct ChaseInfo {
    bool on = false; // the component is there
    std::string target;      // "": the player; otherwise a prefab's name
    float speed = 2.0f;      // metres a second
    float stopDistance = 1.0f; // metres from the target where it stops
    bool stayOnGround = true; // false: it also climbs or sinks towards the target (a bird, a ghost)
};

// Where a chaser at `from` goes in `dt` seconds towards `to`: a step of at most speed*dt that never goes past the stop distance.
// `turn` gets the way it faces (radians about +y, the same as player control's yaw) when it moved; otherwise it is left alone.
glm::vec3 chaseStep(const glm::vec3& from, const glm::vec3& to, const ChaseInfo& chase, float dt, float* turn = nullptr);

// A Pickup's points (Kind = Pickup, lessons G64): a player that touches it collects it and the score goes up by this.
struct PickupInfo {
    int points = 1;
};

// Follow camera, no code (lessons, G56): while the game runs the camera looks at it from behind and above.
struct FollowCameraInfo {
    bool on = false;
    float distance = 5.0f; // metres behind it
    float height = 3.0f;   // metres above it
};

// Spin, no code (a beginner's first "make it move"; the assistant's "a spinning cube"): while the game runs it turns
// round its up axis at this many degrees a second. A negative speed turns the other way.
struct SpinInfo {
    bool on = false;     // it has the Spin component
    float speed = 90.0f; // degrees a second, round its own up axis
};

// Move between two points, no code (G106: a lift or a moving platform without typing): while the game runs it goes from
// point A to point B and back, waiting at each end. A and B are offsets from where the copy stands in the editor (metres,
// along the world's axes), so every copy moves from its own place. The editor shows it where you put it.
struct MoverInfo {
    bool on = false;            // it has the Move between two points component
    glm::vec3 a{ 0.0f };        // point A: where it starts, from where it was put (0 0 0: right there)
    glm::vec3 b{ 0.0f, 3.0f, 0.0f }; // point B: where it goes, from where it was put (default: 3 m up, a lift)
    float speed = 2.0f;         // metres a second while it travels
    float wait = 1.0f;          // seconds it stays at each end
};
// Where a mover is `t` seconds after Play started: its offset from where it was put (A, wait, to B, wait, back to A ...).
glm::vec3 moverOffset(const MoverInfo& mover, float t);

// What the thing is to the game: a prop, a weapon, a tool, something to use, something to pick up. The editor's grip
// and forward warnings are only for weapons and tools.
enum class Role : uint8_t { Prop, Weapon, Tool, Interactable, Pickup, Count };
const char* roleName(Role role); // "prop", "weapon", ...
bool roleFromName(const std::string& name, Role& out); // "weapon" -> Role::Weapon; false for a name it does not know

// A prefab: a model and the named parts that belong to it.
struct Prefab {
    std::string name;  // the file's name without .prefab.json
    std::string id;    // its UUID (the same as its .meta file's), for people reading the file; "" when not given yet
    std::string model; // what models.load takes: "POLYGON_Dungeon/SM_Wep_Torch_01" or "models/lantern.glb"
    std::string about; // a line for people: what it is, what its parts are for
    ShapeInfo shape;   // a built-in shape made the model
    Role role = Role::Prop;
    BodyInfo body;
    ColliderInfo collider;
    // Collision layers by name (game.json "collisionLayers"): the layers it is on and the ones it touches.
    // Empty "layers": the first layer ("Default"); empty "collidesWith": every layer.
    std::vector<std::string> layers;
    std::vector<std::string> collidesWith;
    TriggerInfo trigger;
    BreakableInfo breakable;
    PlayerInfo player;
    PickupInfo pickup; // only read when role is Pickup
    FollowCameraInfo followCamera;
    ChaseInfo chase; // walks towards its target while the game runs (G96)
    SpinInfo spin;
    MoverInfo mover; // goes between two points while the game runs (G106)
    std::string script; // a Lua file in scripts/ that runs for each copy (start(copy), update(copy, dt)); "" = none
    std::vector<Part> parts;
    // Wires inside the copy (docs/WIRES.md): "from" and "to" are part names or "self" (the copy); any other name is a
    // thing of the scene (a door). Each copy gets its own: part things are called "<copy>.<part>".
    std::vector<Wire> wires;

    int find(const std::string& partName) const; // -1: none
    std::string uniqueName(const std::string& base) const; // base, base2, base3... not used yet
};

// What "Player control" does to a prefab (the Inspector's + Add component): a pushed, jumping body with a shape unless it has its
// own way of moving, and, when nothing in the scene has a Follow camera yet (`sceneHasFollowCamera`), the Follow camera too, so the
// player is not walked out of sight (G102). `addedCamera` says whether it was added, for the note the editor shows.
Prefab withPlayerControl(Prefab p, bool sceneHasFollowCamera, bool* addedCamera = nullptr);


// JSON in and out. A part with an unknown kind, or a file without a model,
// is refused with the reason; unknown keys are kept out quietly so newer
// files still load. Writing sorts nothing: parts stay in the author's order.
[[nodiscard]] bool fromJson(const std::string& text, Prefab& out, std::string* error = nullptr);
std::string toJson(const Prefab& prefab); // the .prefab.json text fromJson reads back

// Where a part is in the world, for a copy standing at `instance`.
inline glm::mat4 partWorld(const glm::mat4& instance, const Part& part) { return instance * part.local(); }

// The prefabs of one folder, read on first use and again when a file changes.
class Library {
public:
    // Reads from this folder from now on (the next refresh loads its files).
    void setFolder(const std::filesystem::path& folder);
    const std::filesystem::path& folder() const { return m_folder; } // where its .prefab.json files are
    // Re-reads changed, new and deleted files (cheap: one directory listing).
    // True when anything changed since the last call.
    bool refresh();
    // The prefab of that name (file name without .prefab.json), or null.
    const Prefab* get(const std::string& name) const;
    // Every prefab it holds, by name in sorted order.
    std::vector<std::string> names() const;
    const std::map<std::string, std::string>& problems() const { return m_problems; } // file -> why it did not load
    // Writes the prefab to <folder>/<name>.prefab.json (making the folder) and keeps it.
    [[nodiscard]] bool save(const Prefab& prefab, std::string* error = nullptr);
    // The file a prefab of that name is kept in.
    std::filesystem::path fileOf(const std::string& name) const { return m_folder / (name + ".prefab.json"); }
    // Changed in memory (the editor): the copies follow at once, Save writes it.
    void put(const Prefab& prefab) { m_prefabs[prefab.name] = prefab; }

private:
    std::filesystem::path m_folder;
    std::map<std::string, Prefab> m_prefabs;
    std::map<std::string, std::filesystem::file_time_type> m_times;
    std::map<std::string, std::string> m_problems;
};

} // namespace prefab
} // namespace khy
