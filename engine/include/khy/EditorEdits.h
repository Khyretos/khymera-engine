#pragma once
// Learned from (ideas only, no code copied): Godot's node tree and Camera3D.current
// (https://docs.godotengine.org/en/stable/classes/class_node3d.html,
// https://docs.godotengine.org/en/stable/classes/class_camera3d.html): nesting and the scene's camera kept with the scene.

#include "khy/Paint.h"
#include "khy/Wires.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <array>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// The live editor's edits (ED3, docs/EDITOR.md "Edits and saving"): what a
// change in the inspector is, how it is undone, and how it outlives the run.

// Undo and redo: each step carries both directions, already applied when
// pushed. A new step after an undo drops what could have been redone.
class UndoStack {
public:
    struct Step {
        std::string label; // "Move crate.fbx #3"
        // What undoing and redoing a step does.
        std::function<void()> undo, redo;
    };
    explicit UndoStack(size_t limit = 256) : m_limit(limit) {}
    // Adds a step.
    void push(Step step);
    // Where the next step goes, and every step since `from` made into one (several things changed by one action).
    size_t mark() const { return m_next; }
    void mergeFrom(size_t from, std::string label); // the steps since mark() `from` become one step called `label`
    // Adds a step that opens something (a level) rather than changes it: undo still brings back what was open, but a
    // saved scene stays saved, as in other editors where opening a file is no unsaved change (G602).
    void pushOpened(Step step) {
        const bool saved = !dirty();
        push(std::move(step));
        if (saved) markSaved();
    }
    // Undoes the last step; false when there is none.
    bool undo();
    // Redoes a step; false when there is none.
    bool redo();
    // True when there is a step to undo.
    bool canUndo() const { return m_next > 0; }
    // True when there is a step to redo.
    bool canRedo() const { return m_next < m_steps.size(); }
    // What undo / redo would do next ("" when nothing).
    std::string undoLabel() const { return canUndo() ? m_steps[m_next - 1].label : std::string(); }
    std::string redoLabel() const { return canRedo() ? m_steps[m_next].label : std::string(); }
    // Every step's label, oldest first, and how many of them are done (the rest can be redone): the Edit menu's history.
    size_t done() const { return m_next; }
    const std::string& labelAt(size_t i) const { return m_steps[i].label; } // i < size()
    // Something changed since the last save (or since the start).
    bool dirty() const { return m_next != m_savedAt; }
    void markSaved() { m_savedAt = m_next; }
    // Undoes (or redoes) back to the last save: Don't Save. False when that state is gone (past the history's limit,
    // or undone past and then changed): as far back as it goes.
    bool revertToSaved();
    // How many steps the scene is from the last save (undone ones count too; 0 when saved). SIZE_MAX states read as 99+.
    size_t unsavedSteps() const { return m_savedAt == SIZE_MAX ? m_next : (m_next > m_savedAt ? m_next - m_savedAt : m_savedAt - m_next); }
    void clear();
    size_t size() const { return m_steps.size(); }

private:
    std::deque<Step> m_steps;
    size_t m_next = 0;    // steps [0, m_next) are applied
    size_t m_savedAt = 0; // m_next at the last save (SIZE_MAX: that state is gone)
    size_t m_limit;
};

// One kind of work the editor can hold unsaved (the level, the 2D maps, a sound ...). EditorModule::unsavedKinds() lists
// them all, and Save, the question before closing, Switch project and Restart all go by that one list, so none of them
// can say "Saved" while another still holds changes (code review R31).
struct UnsavedKind {
    std::string name;                                // what the question calls it: "level"
    std::function<bool()> changed;                   // it holds changes now
    std::function<bool(std::string* message)> save;  // writes them; false when it could not. `message` says what happened
};
// The names of the kinds that hold changes, "level, 2D maps" ("" none).
std::string unsavedNames(const std::vector<UnsavedKind>& kinds);
// Saves every kind that holds changes, each whatever happened to the one before (R41: one that failed kept all after it
// unsaved). True when none failed; `message` gets what each said, joined with "; ".
bool saveUnsaved(const std::vector<UnsavedKind>& kinds, std::string* message);

// Where a placed thing stands, as the editor last left it.
struct PlacedOverride {
    glm::vec3 position{0.0f};
    float yawDegrees = 0.0f; // about +y, as models.spawn's yaw
    // Its tilt (row 22: a sign leant on a wall, a plank on a step): turned by yaw, then pitch about its own x, then
    // roll about its own z (Ry * Rx * Rz, as a prefab part); both 0 = upright, and left out of the files then.
    float pitchDegrees = 0.0f;
    float rollDegrees = 0.0f;
    glm::vec3 scale{1.0f};
    glm::vec3 tint{1.0f};
    bool visible = true;
};

struct Light;

// A point light a script placed (light.point), as the editor last left it.
struct LightOverride {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    float range = 10.0f;
    bool visible = true; // the Scene tree's eye: off = the light is switched off (saved as "visible": false)
    // G837: a spot's cone (Light::direction, spotInner, spotOuter; light.spot). Saved only for a spot (spotOuter > 0).
    glm::vec3 travels{0.0f, -1.0f, 0.0f};
    float spotInner = 0.0f;
    float spotOuter = 0.0f;
    // G837 step 2: whether it casts shadows and how far (Light::castsShadows, shadowRange), once the editor set it: unset in
    // a file from before keeps the script's own choice.
    std::optional<bool> shadows;
    float shadowRange = 20.0f;
    // What the editor keeps of a live light: its place, colour, strength, range, on, cone and shadows.
    static LightOverride of(const Light& light);
    // Puts these numbers into a live light (its place, colour, strength, range, on, cone and, when set, shadows).
    void applyTo(Light& light) const;
};

// The edits to things scripts placed, by a stable key: the script file and
// the how-manyth models.spawn of that script it is ("level.lua#3"). Scripts
// run the same way every time, so the key finds the same model again; a
// script edited so its spawns come in another order moves the edits along
// with the order (the editor says which keys it could not place).
// Kept in the scripts folder as editor_placed.json.
struct EditorOverrides {
    std::map<std::string, PlacedOverride> models;
    std::map<std::string, LightOverride> lights; // "level.lua light#2": the script's second light.point
    std::map<std::string, std::string> groups;   // "level.lua#3" -> "Trees": the editor's "Put in group", by the same keys as models
    // Models placed in the editor itself (the level builder, task 158-4):
    // "editor#3" -> the asset ("POLYGON_Town/SM_Prop_Crate_01", or a path in
    // the game's folder). Where each stands is in `models` under the same key.
    std::map<std::string, std::string> added;
    // Surfaces (task 158-7): another texture in place of a model's albedo
    // textures (Synty's recoloured atlases), for one copy by the keys above, or
    // for every copy of an asset by its asset name. The path is relative to the
    // game's folder or the packs' folder when it is in one.
    std::map<std::string, std::string> textures;      // "level.lua#3" -> "POLYGON_Dungeon/Textures/Dungeon_Texture_01_B.png"
    std::map<std::string, std::string> assetTextures; // "POLYGON_Dungeon/SM_Env_Wall_01" -> the same
    // Paint (G448, khy/Paint.h): a copy's own colours and decal (Inspector > Surfaces > Paint), by the same keys, or
    // for every copy of an asset by its asset name. The decal's path is kept as textures' paths are.
    std::map<std::string, Paint> paints;
    std::map<std::string, Paint> assetPaints;
    // Locked in the editor (the lock next to the eye in the Scene tree, Kees 2026-11-24): a locked model can't be
    // picked in the scene view or moved, so it stays put while you work around it. By the keys above.
    std::set<std::string> locked;
    // Static physics bodies deleted in the editor, by where they stand (ScriptModule::removedBodyKey).
    std::set<std::string> removedBodies;
    std::set<std::string> hiddenBodies;                        // not drawn (bodies and breakables, by the same keys)
    std::map<std::string, std::array<float, 7>> movedBodies;  // a static body: position xyz, turn wxyz; a breakable: offset xyz
    std::map<std::string, std::array<float, 3>> sizedBodies;  // a static script box: its half size xyz (G930: the editor's size handles)
    // Script models moved into the scene (G899, Move into Scene): not drawn, no collider, by ScriptModule::bakedModelKey (their
    // script, model file and spawn place, not their spawn number). The scene holds the editor's copies.
    std::set<std::string> bakedModels;
    // Script lights moved into the scene the same way (light.point; ScriptModule::bakedLightKey: script and place): switched off,
    // the scene's light copy shines instead.
    std::set<std::string> bakedLights;
    // Breakables moved into the scene (G906: a town's houses are level content too): each kept as a wreck file
    // (khy/BreakableBake.h, game-relative "scenes/parts/<name>.json") and put back at start; the script's original is
    // deleted by its key in removedBodies. File -> that original's key ("" when not known), for the "BreakableHandover" hook.
    std::map<std::string, std::string> sceneWrecks;
    // A copy's own material colours (models.color carried over by Move into Scene and Duplicate): material number -> colour,
    // by the keys above.
    std::map<std::string, std::map<int, glm::vec3>> materialColours;
    // The generated terrain's settings changed in the editor (its Terrain row, 19 Dec): ScriptTerrain::Setting key -> its
    // numbers (one, or three for "pos"; a flag 0 or 1), laid over what terrain.create was given. Saved as
    // "terrain": {"size": 600, "pos": [-300, 0, -300], "ridged": 1}.
    std::map<std::string, std::vector<float>> terrain;
    // Names given in the editor (F2 or double-click in the Scene tree, Kees 2026-11-24): "level.lua#3" -> "Big oak".
    // The tree shows the name instead of the file's; scripts find it with models.name(instance).
    std::map<std::string, std::string> names;
    // An icon and colour of one's own for a model in the Scene tree and the Inspector (Kees 2026-11-26), by the keys
    // above: "level.lua#3" -> {"icon": "camera", "colour": "#ff8800"}. Either may be "" (the kind's own).
    struct ItemIcon {
        std::string icon;
        std::string colour;
    };
    std::map<std::string, ItemIcon> icons;
    // The groups made in the editor, by their path ("Town/Shop 3"): an id that stays when the group is renamed, the icon
    // the tree shows for it (an editor icon name: "folder", "tree", "home", ...) and a script that runs on what is in it.
    struct GroupInfo {
        std::string id;     // 16 hex digits, made once
        std::string icon;   // a Tabler icon name (khy/EditorIconNames.h); "" : a folder
        std::string colour; // the icon's colour, "#rrggbb"; "" : the tree's own (orange for a group)
        std::string script; // a Lua file in the scripts folder, "" for none (scripts call models.inGroup(name))
    };
    std::map<std::string, GroupInfo> groupInfo;
    // The UUID of a thing by the keys above (task 234, khy/Uuid.h): "editor#3" -> "3f2b8c1e-...". Things the editor
    // placed get a random one when they are made. Things a script placed need no entry: their id is derived from the
    // project's id and the key (ScriptModule::entityId), the same on every run and every machine. An entry here wins,
    // which is how an id survives when a script is edited and its keys move.
    std::map<std::string, std::string> ids;
    // Nesting (E10, Kees's b68 review; Godot's and Unity's child nodes): "editor#7" -> "editor#3", the child's key to its
    // parent's, by the keys above. A child keeps its own place in `models` (where it is in the world); moving the parent in
    // the editor or from a script moves its children with it. Any depth; never a loop.
    std::map<std::string, std::string> parents;
    // Held (G293): a child its parent holds in a hand, by the keys above: "editor#7" -> "right hand" ("left hand", or one of
    // the parent's slots). It rides the hand bone, its grab point in the palm (ScriptModule::holdIn); its own place is kept.
    std::map<std::string, std::string> held;
    // Scene cameras (E9; Godot's Camera3D "Current", Unity's camera component): a placed Camera (+ Add > Camera) by its key,
    // with how it looks; `viewCamera` names the one the game looks from ("" = the game's own camera, as its code sets it).
    struct SceneCamera {
        float fovDegrees = 0.0f; // 0 = the game camera's own
        float pitchDegrees = 0.0f; // up (+) or down (-) from level; the turn comes from the model's yaw
    };
    std::map<std::string, SceneCamera> cameras;
    std::string viewCamera;
    // The scene's wires (task 77, docs/WIRES.md): saved with the scene so a level and its wiring stay together. When
    // `hasWires` is set they are the wires of the game (they replace wires.json, which older projects keep using).
    bool hasWires = false;
    std::vector<Wire> wires;
    // The scene the editor has open (File > Open Scene, scenes/<scene>.scene.json; "" = none, the older way): the things
    // placed in the editor ("editor#..." keys) are that scene's and are saved in its file, not here. What scripts place
    // (and the edits to it) stays here, for every scene.
    std::string scene;

    // In the scripts folder itself, so the build copies it with the scripts and a shipped game keeps the edits.
    static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir) { return scriptsDir / "editor_placed.json"; }
    // Missing file: empty and true. A damaged one: false and why.
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
};

// What a group holds, in words for its Inspector line (BUILD 19 Dec: a model and two lamps read "1 model"): every kind
// it holds, "1 model, 2 lights"; "empty" when it holds nothing.
std::string groupContentsText(size_t models, size_t lights);

// A filter box's words against a row's text (any case): every word typed (split at spaces) is somewhere in it, in any order,
// so "road 01" finds SM_Env_Road_01 and "env road" finds it too (G922 on f6489df32: two words matched nothing). An empty
// filter lets every row through.
bool matchesEveryWord(const std::string& text, const std::string& words);

// A placement matrix (translate * turn by yaw, pitch, roll * scale) taken apart.
PlacedOverride decomposePlacement(const glm::mat4& m);
glm::mat4 composePlacement(const PlacedOverride& p);
// A matrix a placed copy can stand as: turned about +y only (no tilt or roll; any scale).
bool uprightPlacement(const glm::mat4& m);
// G899 (Move into Scene): a static box (its centre, half extents and turn) as a copy of a 1 m cube whose origin is the
// middle of its bottom (the editor's + Add > Cube); a tilted one (the pond's ramp) keeps its tilt as pitch and roll (row
// 22). False, and `out` untouched, when `turn` is no turn at all (zero length).
bool boxCopyPlacement(const glm::vec3& centre, const glm::vec3& halfExtents, const glm::quat& turn, PlacedOverride& out);

// Corner snapping (tester usability log 19 Dec row 16: Synty kit pieces had to be lined up by typing numbers). The 8
// corners of a local box (a model's bounds) under its placement matrix, in the world.
std::array<glm::vec3, 8> boxCorners(const glm::vec3& lo, const glm::vec3& hi, const glm::mat4& m);
// The move that puts one of `moving` on the nearest of `others`, when that pair is within `reach` metres; false (and
// `move` left alone) when no pair is that close. `at` gets the corner it lands on.
bool cornerSnap(const std::vector<glm::vec3>& moving, const std::vector<glm::vec3>& others, float reach, glm::vec3& move, glm::vec3* at = nullptr);

// Where a model's own origin, its pivot (what Move and Turn hold and typed X/Y/Z place), sits in its box `lo`..`hi` (G926:
// Synty road tiles turn about a corner, so typed positions didn't line up): across, "middle", "edge" or "corner" (a side or
// two sides of the box, within 5% of its size), "inside" or "outside"; "bottom " or "top " in front when it is on that
// face. "bottom corner", "bottom middle", "middle", "outside".
std::string pivotSpot(const glm::vec3& lo, const glm::vec3& hi);

// What an invisible collider is, from its shape (G930: "Invisible wall 1" was a 120 m floor slab): "Floor" or "Ceiling"
// for a flat slab (under or over `middle`, the middle of the level's invisible colliders), "Wall north" / "south" / "east"
// / "west" for an upright one on that side of `middle` (north is -z, east +x), "Block" for anything not thin.
std::string colliderName(const glm::vec3& centre, const glm::quat& turn, const glm::vec3& halfExtents, const glm::vec3& middle);

// The settle check (G924: props placed into each other burst out on Play): a turned box, the group it belongs to (a
// breakable's pieces share one, 0: its own) and whether it can move.
struct OverlapBox {
    glm::vec3 centre{0.0f};
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 half{0.5f};
    uint32_t group = 0;
    bool moves = false;
    bool resting = false; // asleep in the physics: it has settled where it is, so it bursts out of nothing on Play
};
// The pairs (i < j) that go into each other deeper than `depth` metres on every side (separating axes), where at least
// one can move and is not resting (a thing standing on a floor, rubble lying on rubble: the physics settled them; G924,
// f6489df32 check) and the two are not of the same group; in the order found, at most `most` of them.
std::vector<std::pair<size_t, size_t>> overlappingBoxes(const std::vector<OverlapBox>& boxes, float depth, size_t most = 200);
// The push that takes box `b` out of box `a`: along the axis they go into each other least (of the separating axes), away
// from `a`, by that depth plus `gap` metres. Zero when some axis already keeps them apart.
glm::vec3 pushApart(const OverlapBox& a, const OverlapBox& b, float gap);
// Eases overlapping boxes apart (Kees 19 Dec: a gentle settle, not the burst on Play): rounds of pushes on the pairs deeper
// than `depth`, a box that can't move holding still and two that can each taking half, until none is left or `rounds` run
// out. A group (a breakable's pieces) moves as one. Each box's move, in metres (zero for the fixed ones).
std::vector<glm::vec3> easeApart(std::vector<OverlapBox> boxes, float depth, float gap = 0.005f, int rounds = 12);

// What Play may change on screen and stopping Play puts back (G101: a script hid a thing in Play, and after F2 it
// stayed hidden, its eye crossed out and Shown unticked, so the next Save kept it hidden). start() takes each thing's
// Shown as Play begins; stop() answers the things whose Shown is different now, with what it was, for the editor to
// set back. Things made during Play are left alone (the game removes its own); things gone since are skipped.
class PlayRestore {
public:
    // Play began: each thing's Shown now.
    void start(std::map<uint32_t, bool> shown) { m_shown = std::move(shown); m_playing = true; }
    // shownNow(id, out): false when the thing is gone.
    std::vector<std::pair<uint32_t, bool>> stop(const std::function<bool(uint32_t, bool&)>& shownNow);
    bool playing() const { return m_playing; } // between start and stop

private:
    std::map<uint32_t, bool> m_shown;
    bool m_playing = false;
};

} // namespace khy
