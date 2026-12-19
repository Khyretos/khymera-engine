#pragma once

#include "khy/AssetCatalog.h"
#include "khy/Breakables.h"
#include "khy/Capabilities.h"
#include "khy/Module.h"
#include "khy/Picking.h"
#include "khy/PlayBlocks.h"
#include "khy/ProceduralAnim.h"
#include "khy/Ragdoll.h"
#include "khy/RigidWorld.h"
#include "khy/SceneFile.h"
#include "khy/TouchGestures.h"
#include "khy/VoxelTets.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ThumbnailModule.h"

#include "khy/ui/FormPanel.h"
#include "khy/ui/PlayPalette.h"
#include "Walker.h"

#include "khy/InputEvent.h"
#include "khy/VirtualPad.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {
class GameShellModule;
class InputModule;
class ParticleEffects;
class ParticleLibrary;
}

namespace khy_sandbox {

using khy::ui::FormPanel;
using khy::ui::PlayPalette;

// A mini level editor / toy box over whatever asset packs are on disk:
// browse them, place pieces on a snapping grid, select / move / rotate /
// duplicate / delete them (one or many: Shift+click adds to the
// selection), move / rotate / scale them with the gizmo, undo / redo every
// edit, save and load the level as a khy.scene (SceneFile.h: the format
// khy_demo and every game loads), and play with them — ragdoll
// characters, turn props into breakable physics objects, throw balls at
// everything.
//
// It opens in Play mode (docs/PLAY_TO_MAKE.md "Simple"): no panels, just a
// row of big pictures to drag people and things out of, a bat to bonk
// them with (they ragdoll) and a "Build" button that opens the full editor
// described above. F2 switches between the two; KHY_SANDBOX_MODE=build
// starts in the editor.
//
// Play mode works the same with a finger (one finger is the mouse; two
// turn and pinch-zoom the view, and drop whatever the first was dragging)
// and with a gamepad: left stick moves a cursor, A presses (hold and move
// to drag), B cancels, LB/RB or the D-pad jump along the palette, Y stands
// everyone up, right stick turns the view, triggers zoom.
// "Look" (the magnifier in Play mode) opens the node graph inside a thing,
// a palette block (its recipe: the bat is a graph) or, on the ground, the
// level's own graph: docs/PLAY_TO_MAKE.md "Intermediate", PlayScripting.cpp.
//
// KHY_SANDBOX_REPLAY=file plays timed touches and gamepad input into it
// (tests/sandbox_replays/; format in loadReplay()).
//
// Deliberately written against engine building blocks only (AssetCatalog,
// ModelModule, DebugDrawModule, Picking, IRagdollPhysics, PhysicsModule),
// so it doubles as the reference for how a game uses them. The physics
// parts are optional: without FEMFX it is still a working level editor.
class SandboxModule : public khy::Module {
public:
    SandboxModule();
    ~SandboxModule() override;
    const char* name() const override { return "Sandbox"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void renderUi() override;
    void renderTranslucent(const khy::RenderContext& ctx) override; // flames, smoke, sparks
    void frameStart(const khy::UpdateContext& ctx) override;        // Walk mode's mouse while paused
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;

    // Scan a folder of packs (also used by the "Use this folder" field).
    void openAssetFolder(const std::string& folder);
    // Saves the level as a khy.scene; loads a khy.scene or an older
    // "khy-sandbox-layout" file. False (and the reason in the status line)
    // on failure; nothing in the level changes when a load fails.
    bool saveLayout(const std::string& path);
    bool loadLayout(const std::string& path);
    // The level as a scene / replaced by one (what save and load use).
    khy::SceneFile toScene() const;
    void fromScene(const khy::SceneFile& scene);
    // Engine debug panels (Physics, Camera, Stats...) hidden behind one
    // toggle (F1) so the sandbox's own UI stays readable.
    void setEnginePanels(std::vector<khy::Module*> panels);
    // Edit a game's level: `sandbox games/my_game [level]`. Call
    // before init(). The game's own models/ join the Assets panel (as the
    // pack "game", like in the game itself) and the level is
    // <game>/scenes/<level>.scene.json (default "level"), loaded at start
    // when it exists and saved there. Empty folder = the usual sandbox.
    void setGame(const std::string& folder, const std::string& level = "");

    // Play: the Simple-mode palette only. Build: the full editor.
    enum class Mode : uint8_t { Play, Build };
    void setMode(Mode mode);
    Mode mode() const { return m_mode; }

private:
    // Shoot throws a FEMFX ball; Gun, Fire and Melt are Toys.cpp's.
    enum class Tool : uint8_t { Select, Place, Shoot, Bat, Look, Gun, Fire, Melt };
    // How Play mode is seen (Kees, 2026-09-28): flying around the world
    // with the camera, or walking in it as a person.
    enum class View : uint8_t { Fly, Walk };
    enum class Gizmo : uint8_t { Move, Rotate, Scale };
    enum class Handle : uint8_t { None, X, Y, Z, Ring, Scale };

    struct Object {
        uint32_t id = 0;
        std::string uuid;         // its UUID (khy/Uuid.h): kept in the scene file, made when the object is
        std::string asset;        // catalog name, e.g. "SM_Prop_Crate_01"
        std::string pack;         // the pack it came from (names repeat across packs)
        glm::vec3 position{0.0f}; // bottom-center of its bounds
        float yawDegrees = 0.0f;
        float scale = 1.0f;       // uniform, around the bottom-center
        khy::SceneObject::Collision collision = khy::SceneObject::Collision::Mesh; // in the games that load the level
        khy::ModelModule::ModelId model = 0;
        khy::ModelModule::InstanceId instance = 0;
        bool character = false;
        bool animal = false;      // an Animal block: moved by the AI, not a collider or a ragdoll
        std::string texture;      // texture variant path, "" = the model's own
        uint32_t fractureSeed = 0; // this object's own seed, mixed with the world's (khy::fractureSeed); 0 = its id
        int breakMaterial = -1;    // khy::BreakKind it was made breakable with (saved in layouts)
        // Ragdoll (characters)
        khy::IRagdollPhysics::RagdollHandle ragdoll = 0;
        khy::RagdollDesc ragdollDesc;
        khy::RagdollSkinBinding binding;
        // A shove they are trying to stand through (play.stagger): the
        // ragdoll above runs on joint motors toward the pose they had.
        khy::ActiveRagdoll active;
        glm::vec3 staggerFrom{0.0f};          // pelvis (world) when shoved
        std::vector<glm::mat4> standPose;     // their bones (model space) when shoved: what they get up into
        // Looking at something (play.lookAt), a layer on the playing clip.
        khy::LookAt look;
        bool looking = false;
        uint32_t lookThing = 0;               // 0 = lookPoint, or you if that isn't finite
        glm::vec3 lookPoint{0.0f};
        // Jolt collision (a static box of its bounds) so ragdolls land on it.
        khy::RigidWorld::BodyId collider = khy::RigidWorld::kNoBody;
        // Breakable (props): a FEMFX tet volume voxelized from the prop's
        // own mesh; the prop's vertices are glued to it (embedding) and
        // drawn deformed every frame the physics is awake.
        uint32_t proxy = 0;                   // its khy::Breakables physics handle
        bool autoBreak = false;               // made breakable by Play mode (khy::guessBreakKind), not saved
        bool autoTried = false;               // Play mode looked at it already
        // Play mode, props that don't break (a cone, a ball): a Jolt body
        // (the mesh's convex hull) that rolls and tumbles, drawn where Jolt
        // has it. Back in Build it is put where it was placed.
        khy::RigidWorld::BodyId body = khy::RigidWorld::kNoBody;
        glm::vec3 bodyCenter{0.0f};           // the body's origin = the placed prop's centre
        float bodyMass = 0.0f;                // kg
        bool bodyTried = false;
        // A "fixed" block (a door): no loose body, not made breakable in
        // Play mode. A door swings on its hinge (play.open / play.close),
        // and is shut again in Build mode.
        bool fixed = false;
        khy::DoorSwing door;
        float downFor = 0.0f;                 // seconds an animal has lain ragdolled (it gets up again)
        // Fire and heat (Toys.cpp): seconds left burning, how charred it
        // is, how melted (0..1), and the drawn vertices melting starts from.
        float burning = 0.0f;
        float charred = 0.0f;
        float heat = 0.0f, melted = 0.0f;
        uint32_t fire = 0;                    // its flames (ParticleLibrary emitter)
        std::vector<std::vector<glm::vec3>> meltFrom, meltNormals; // world space, per mesh part
        glm::vec3 meltCenter{0.0f};
        float meltFloor = 0.0f;
        // Node graphs (PlayScripting.cpp)
        khy::NodeGraph graph;                 // what this one thing does
        std::string script;                   // its own Lua file (in scriptFolder()), run instead of the graph
        std::string owner;                    // the graph that brought it out ("" = placed by hand, saved)
    };

    // What undo/redo restores: the saved part of each object.
    struct ObjectState {
        uint32_t id;
        std::string asset, pack, texture;
        glm::vec3 position;
        float yawDegrees, scale;
        khy::SceneObject::Collision collision;
        uint32_t fractureSeed;
        int breakMaterial;                    // -1: not breakable right now
        khy::NodeGraph graph;
        std::string script;
        std::string uuid;
    };
    using Snapshot = std::vector<ObjectState>;

    // An asset by name, from `pack` if given, else the loaded scene's
    // packs first, else any pack.
    const khy::CatalogAsset* resolve(const std::string& name, const std::string& pack = {}) const;
    khy::ModelModule::ModelId loadAsset(const std::string& name, const std::string& pack = {});
    glm::mat4 objectTransform(const khy::ModelData& model, const glm::vec3& position, float yawDegrees, float scale = 1.0f) const;
    glm::mat4 objectTransform(const Object& o) const;
    void applyTransform(Object& o);
    // Jolt, when present: the floor, and a static box per placed piece
    // (people excluded: they're what gets knocked over).
    khy::RigidWorld* rigidWorld() const;
    void syncCollider(Object& o);
    void dropCollider(Object& o);
    Object* spawnObject(const std::string& asset, const glm::vec3& position, float yawDegrees, uint32_t id = 0, const std::string& pack = {});
    void removeObject(uint32_t id);
    void clearAll();
    Object* find(uint32_t id);
    void worldBounds(const Object& o, glm::vec3& mn, glm::vec3& mx) const;

    // Selection: m_selected is the primary (inspector, gizmo pivot for
    // one object); m_selection holds every selected id, primary included.
    bool isSelected(uint32_t id) const;
    void select(uint32_t id, bool additive);
    void clearSelection();
    std::vector<Object*> selectedObjects(); // editable ones (not ragdolls or live breakables)

    // Undo / redo: a snapshot of the level before each edit.
    Snapshot snapshot() const;
    void pushUndo();
    void restore(const Snapshot& s);
    void undo();
    void redo();

    // Gizmo (move along X/Y/Z, rotate around Y, uniform scale).
    bool gizmoPivot(glm::vec3& pivot, float& size) const;
    Handle hoverHandle() const;
    void beginDrag(Handle h);
    void updateDrag();
    void drawGizmo();
    void rotateSelection(float degrees);
    void deleteSelection();
    void duplicateSelection();

    void lightsUi();

    khy::Ray mouseRay() const;
    // Ground-or-stack point under the mouse (ignores `ignoreId`).
    bool placementPoint(glm::vec3& out, uint32_t ignoreId) const;
    uint32_t pickObject() const;

    void beginPlacing(const std::string& asset, float yawDegrees, uint32_t movingId = 0, const std::string& pack = {});
    void cancelPlacing();
    void commitPlacement(bool keepPlacing);

    void ragdoll(Object& o, const glm::vec3& push);
    void standUp(Object& o);
    bool makeRagdoll(Object& o);        // builds and creates o.ragdoll from the current pose
    bool stagger(Object& o, const glm::vec3& push);
    void updateStaggers(float dt);
    void lookAt(Object& o, uint32_t thing, const glm::vec3& point);
    void lookAway(Object& o);
    bool isDown(const Object& o) const { return o.ragdoll && (!o.active.valid() || o.active.state() == khy::ActiveRagdoll::State::Fallen); }
    void makeBreakable(Object& o);
    void updateAutoBreakables();
    void restoreProp(Object& o);
    void updateBreakables();
    void throwBall();

    // Toys.cpp: hitting anything anywhere, the gun, fire and melting,
    // animals that tumble, props that roll, and Walk mode.
    struct Aim {
        bool hit = false;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
        uint32_t thing = 0;   // the sandbox object hit (0 = the ground or nothing)
        float distance = 0.0f;
    };
    // The gun, the torch (Fire) and the heat gun (Melt): a model each,
    // found in the packs on first use (none: drawn as lines).
    struct ToolModel {
        khy::ModelModule::ModelId model = 0;
        khy::ModelModule::InstanceId instance = 0; // the one in your hands
        khy::LongAxis axis;
        bool tried = false;
    };
    khy::Ray aimRay() const;                   // the mouse, or the crosshair while walking
    Aim aimAt(const khy::Ray& ray, float maxDistance = 200.0f) const;
    // What happens where something is hit at `point` with velocity `push`
    // (m/s): people and animals tumble from that body part, props are
    // pushed there (Jolt) or take the blow there (FEMFX: dents, cracks).
    void strike(uint32_t thing, const glm::vec3& point, const glm::vec3& push, uint32_t sound); // sound: a khy::AudioMaterialTable id
    void knockOver(Object& o, const glm::vec3& push, const glm::vec3* point);
    bool makeAnimalRagdoll(Object& o);
    void standAnimalUp(Object& o);
    void bodyBounds(const Object& o, glm::vec3& mn, glm::vec3& mx) const; // where it is now (moved, tumbling, ragdolled)
    void updateDynamicProps();
    void makeDynamic(Object& o);
    void dropDynamic(Object& o);
    void fireGun();
    void useFire(float dt, bool held);
    void ignite(Object& o);
    void updateFire(float dt);
    void useMelt(float dt, bool held);
    void updateMelt(float dt);
    void meltShape(Object& o);
    void initToys();
    void shutdownToys();
    void updateToys(float dt);
    void renderToys(const khy::RenderContext& ctx);
    void toysUi();                         // Walk mode's crosshair and what E picks up
    // Walk mode: the person, their tools lying around, picking them up.
    void setView(View view);
    void updateWalker(float dt);
    void useTool(bool pressed, bool held, float dt);
    void dropTool(Tool tool, const glm::vec3& at);
    bool pickUpNearby();
    void drawHeldTool();
    void setCaptured(bool on);
    bool escWouldCancel() const;           // Esc puts something down first (no pause menu then)
    void resetToys();                      // Build mode: nothing burning, melted or rolled away
    void prepareMelt(Object& o);
    void applyTint(Object& o);
    // The boxes a person's or animal's body is made of (world space):
    // the ragdoll's while it is one, else what it would be.
    bool partBoxes(const Object& o, std::vector<std::pair<glm::mat4, glm::vec3>>& out) const;
    ToolModel* toolModel(Tool tool);       // nullptr for the bat (m_bat) and tools without one
    void loadBat();
    // Where a held tool is (Walk mode), its business end and which way it points.
    bool heldToolPose(Tool tool, glm::mat4& model, glm::vec3& tip, glm::vec3& direction);

    void applyLook();                   // overlay + variants from the Look settings
    const khy::CatalogPack* packOf(const std::string& asset, const std::string& pack = {}) const;
    void lookUi();
    void assetBrowserUi();
    void assetGridUi();
    void inspectorUi();
    void folderNotFoundUi();
    void folderKeyboardUi();

    // Play mode (Simple): the palette, dragging blocks into the world,
    // picking placed things up again, and the bat.
    void updatePalette();                       // Play mode's row of pictures (PlayPalette, RmlUi)
    void palettePressed(const std::string& id); // a picture was pressed
    // "Play my level" (docs/PLAY_TO_MAKE.md): the level as a game. You walk
    // about in it (when there is Jolt), its graphs start again from "When
    // the game starts" with the score at 0, and the palette shows only Stop.
    // Stop (or Esc) puts everything back as it was made.
    void startPlaying();
    void stopPlaying();
    // Every graph runs again from the start (the level's and the things'),
    // with the score at 0; what the recipes brought out goes.
    void restartGraphs();
    // Where a thing's own Lua files are: the game's scripts/ folder, else
    // scripts/ next to the level file. scriptPath: one of them, refused
    // (empty) when the name tries to leave that folder.
    std::string scriptFolder() const;
    std::string scriptPath(const std::string& name) const;
    // Look's "Write Lua" on a thing: its graph as a Lua file, which it runs from then on.
    void writeThingLua(uint32_t thing);
    void updateThingScripts();       // loads, reloads and unloads things' own Lua files
    bool m_scriptsDirty = true;
    bool m_playing = false;
    Snapshot m_playFrom;
    View m_viewBeforePlay{};
    // Its thumbnail PNG once on disk; mark: what to show until then.
    std::string paletteImage(const khy::CatalogAsset* asset, std::string* mark = nullptr);
    void padCursorUi();
    void modeSwitchUi();
    bool mouseOverUi() const;      // over a panel, the palette or an ImGui window, even mid-drag
    bool typingInUi() const;       // a text field has the keyboard
    void placeBlock(size_t block); // start placing (the ghost follows the mouse)
    void swingBat();
    void updateBat(float dt);
    void standEveryoneUp();

    // Node graphs (PlayScripting.cpp): the play blocks in Lua, recipes
    // (the bat's graph), each thing's own graph and the level's, the
    // editor, and the events that drive them.
    struct PlayGraphs;
    void initGraphs();
    void updateGraphs(float dt);
    void shutdownGraphs();
    void graphUi();                            // the score and what graphs say
    void openThingGraph(uint32_t thing);       // 0 = the level's graph
    void openRecipe(const std::string& block);
    bool graphEditorOpen() const;
    void closeGraphEditor();
    void openLookFromEnv(); // KHY_SANDBOX_LOOK, after the level has loaded                   // keeps what was made
    bool graphEditorKey(khy::Key key);      // Esc, Delete: true if the editor took it
    bool graphEditorPadButton(khy::PadButton button, bool down);
    bool graphEditorPadSticks(float dt, const glm::vec2& rightStick, float zoom); // true: the editor took them
    void graphsToScene(khy::SceneFile& scene) const;
    void graphsFromScene(const khy::SceneFile& scene);
    bool graphEditorContains(const glm::vec2& point) const;
    bool lookAvailable() const;                // Lua is built in and the editor has an RmlUi context
    std::string blockOf(const std::string& asset) const;
    std::vector<std::string> playBlockIds() const;
    // Events for graphs and scripts, fired at the next update.
    void queueHit(uint32_t target, const glm::vec3& point, const glm::vec3& push);
    void queueClicked(uint32_t thing, const glm::vec3& point);
    void queuePlaced(uint32_t thing, const glm::vec3& point);
    void queueFellOver(uint32_t thing);
    void queueStoodUp(uint32_t thing);
    // `other` bumped into or landed on `thing` (kWalkerThing: you, walking).
    void queueTouched(uint32_t thing, uint32_t other, const glm::vec3& point);
    // Play mode: things whose boxes start to overlap (a ball on the
    // trampoline, a person at the goal) fire "Touched" both ways, once
    // until they part again.
    void updateTouches();
    std::vector<std::pair<uint32_t, uint32_t>> m_touching; // (low id, high id), sorted: touching last frame
    // Blocks from files (docs/PLAY_TO_MAKE.md "Blocks from files"): every
    // JSON/YAML file in `folder`, added to (or replacing) the palette's.
    void loadBlockFiles(const std::string& folder);
    // Animals (PlayBlockKind::Animal) live on the AI core (khy::ai) once
    // their recipe adds them: in Play they move themselves, in Build they
    // stay where they are put. People are what they see.
    void updateAnimals(float dt);
    void animalNoise(const glm::vec3& at, float loudness); // the bat's whoosh: animals hear it
    const khy::PlayBlock* blockFor(const std::string& asset) const;
    khy::NodeGraph builtInRecipe(const std::string& block) const; // its block file's, else the engine's
    // Swings the bat so its sweet spot passes through `target` (the foot of
    // whoever is there, or a spot on the ground).
    // `exact`: swing at that height through that spot (a click on a
    // thing: hit where it was clicked), else at shoulder height.
    bool swingBatAt(const glm::vec3& target, const glm::vec3* exact = nullptr);

    // Touch and gamepads (Play mode).
    void updatePad(float dt);
    void padButton(khy::PadButton button, bool down);
    void buildPadButton(khy::PadButton button, bool down);
    void pointerButton(bool down);        // a left mouse press/release at the cursor
    void warpPointer(const glm::vec2& p); // moves the real mouse (SDL fakes it where it can't)
    void dropFingerDrag();                // a second finger landed: let go of what the first was dragging
    bool loadReplay(const std::string& path);
    void updateReplay(float dt);

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::ModelModule::InstanceId m_groundInstance = 0; // the plain ground square you see (init)
    khy::ThumbnailModule* m_thumbs = nullptr; // optional: the Assets panel shows a list without it
    khy::DebugDrawModule* m_debug = nullptr;
    khy::IRagdollPhysics* m_ragdolls = nullptr;
    bool m_hasFemfx = false;
    bool m_canBreak = false; // FEMFX, or rigid pieces on Jolt without it (khy/Breakables.h)
    std::unique_ptr<khy::Breakables> m_breakables;
    bool m_autoBreakables = true;      // Play mode makes props breakable by what they're called (panel toggle)

    // Assets
    std::string m_assetFolder;
    std::vector<std::string> m_searched;
    khy::AssetCatalog m_catalog;
    std::string m_filterPack, m_filterCategory;
    std::string m_search;
    std::string m_folderInput;
    std::string m_gameFolder;          // setGame(): a game whose level this edits ("" = none)
    std::string m_gameLevel;
    float m_fps = 60.0f;  // smoothed, for the Sandbox panel
    int m_assetPage = 0;
    bool m_keyShift = false; // the on-screen keyboard's next letter is a capital // the Assets panel shows one page of pictures
    std::vector<const khy::CatalogAsset*> m_filtered;
    bool m_filterDirty = true;
    std::string m_status;
    std::vector<std::string> m_moodNames; // for the Mood picker, listed once

    // Level
    std::vector<Object> m_objects;
    uint32_t m_nextId = 1;
    uint32_t m_selected = 0;
    std::vector<uint32_t> m_selection;
    uint32_t m_hovered = 0;
    std::vector<Snapshot> m_undo, m_redo;
    static constexpr size_t kMaxUndo = 100;

    // Gizmo drag state
    Gizmo m_gizmo = Gizmo::Move;
    Handle m_hoverHandle = Handle::None, m_drag = Handle::None;
    glm::vec3 m_dragPivot{0.0f};
    float m_dragSize = 1.0f, m_dragStartParam = 0.0f, m_dragStartMouseY = 0.0f;
    struct DragStart { uint32_t id; glm::vec3 position; float yaw, scale; };
    std::vector<DragStart> m_dragStart;
    bool m_dragMoved = false;

    // Moving several objects with G: the others follow the primary.
    std::vector<DragStart> m_groupMove;

    // Level settings saved with the scene
    glm::vec3 m_spawn{0.0f, 0.0f, 6.0f};
    float m_spawnYaw = 180.0f;
    std::vector<khy::SceneLight> m_pointLights; // drawn as markers, lit in slots 2-3
    int m_selectedLight = -1;
    std::string m_levelName = "Sandbox level";
    std::string m_levelDescription = "Built in the sandbox";

    // Placement
    Tool m_tool = Tool::Select;
    std::string m_placeAsset, m_placePack;
    std::vector<std::string> m_scenePacks; // the loaded scene's pack preference
    float m_placeYaw = 0.0f;
    float m_placeScale = 1.0f;
    bool m_duplicating = false;        // placing fresh copies (Esc takes them away again)
    uint32_t m_movingId = 0;           // re-placing an existing object
    khy::ModelModule::InstanceId m_ghost = 0;
    khy::ModelModule::ModelId m_ghostModel = 0;
    glm::vec3 m_ghostPos{0.0f};
    bool m_ghostValid = false;
    float m_snap = 0.5f;
    float m_rotateStep = 45.0f;

    // Look (texture variant for new objects, world grid overlay)
    int m_variant = 0;                 // index into the pack's textureVariants
    int m_overlay = 1;                 // 0 = none, else overlayTextures[m_overlay - 1]
    float m_overlayTile = 2.0f;
    float m_overlayStrength = 1.0f;

    // Physics toys
    int m_breakMaterial = 0;           // khy::BreakKind index (khy/Breakables.h)
    int m_patternOverride = 0;         // 0 = the material's own pattern, else FracturePattern + 1
    float m_chunkScale = 1.0f;         // multiplies the material's chunk size
    int m_detailCells = 160;           // voxel budget per prop (6 tets per cell)
    float m_toughness = 1.0f;          // multiplies the material's fracture threshold
    uint32_t m_worldSeed = 1;          // the world's fracture seed (see khy::fractureSeed)
    std::string m_lastBreakStats;
    float m_ballSpeed = 18.0f;
    std::vector<uint32_t> m_balls;     // oldest first; capped (see throwBall)
    std::string m_layoutPath = "sandbox.scene.json";
    std::vector<khy::Module*> m_enginePanels;
    bool m_showEnginePanels = false;

    // Play mode
    Mode m_mode = Mode::Play;
    std::vector<khy::PlayBlock> m_blocks;
    std::vector<std::vector<std::string>> m_blockAssets; // per block: its assets that are on disk
    uint32_t m_lookPick = 0;         // turns through the character looks
    bool m_dropOnRelease = false;    // placing by dragging: letting go of the mouse drops it
    khy::BatSwing m_swing;
    khy::ModelModule::ModelId m_batModel = 0;
    khy::ModelModule::InstanceId m_bat = 0;
    khy::LongAxis m_batAxis;
    std::vector<uint32_t> m_swingHits; // characters this swing already knocked over

    // Touch and gamepads
    khy::TouchGestures m_touches;        // only to know when a second finger lands
    glm::vec2 m_padCursor{-1.0f};        // where the gamepad's cursor is (window points); x < 0: not placed yet
    double m_padLastUsed = -1e9;         // seconds; the cursor is drawn while a pad is in use
    bool m_padPressing = false;
    std::vector<glm::vec2> m_paletteCells; // centres, left to right, from the last palette drawn
    PlayPalette m_palette;
    PlayPalette m_buildBar; // G265: Build mode's big touch buttons (Move, Rotate, Scale, Copy, Delete, Undo, Play) in the same RmlUi row, for a finger
    void buildBarPressed(const std::string& id);
    // G265 slice 2: the bar's buttons as data (games/sandbox/build_bar.json, a game's own build_bar.json, or
    // KHY_SANDBOX_BUILD_BAR); the built-in list when none reads. Each button: an action ("do"), label, word, icon, colour.
    struct BuildButton {
        std::string action, label, word, icon, colour;
    };
    std::vector<BuildButton> m_buildButtons;
    std::string m_buildHint, m_buildHintPicked;
    std::string m_buildNote;        // "Saved!" after the Save button, until the next press or a few seconds
    double m_buildNoteUntil = 0.0;  // steady seconds
    void loadBuildBar();
    // Build mode's panels (RmlUi): the asset pictures, the tools and
    // settings, and the way back to Play.
    FormPanel m_assetsPanel{ "assets", "left: 10dp; top: 10dp; width: 300dp;" };
    FormPanel m_toolsPanel{ "sandbox", "right: 10dp; top: 10dp; width: 340dp;" };
    FormPanel m_modePanel{ "mode", "left: 50%; top: 8dp; width: 200dp; margin-left: -110dp; text-align: center;" };
    std::unordered_map<std::string, bool> m_thumbOnDisk; // thumbnail PNGs known to be written
    struct ReplayStep {
        float time = 0.0f;
        int line = 0;
        std::string kind, what;          // "finger" down/move/up, "pad" attach/axis/button
        std::string name;                // pad axis or button name
        uint64_t finger = 0;
        float x = 0.0f, y = 0.0f, value = 0.0f;
    };
    std::vector<ReplayStep> m_replay;
    size_t m_replayNext = 0;
    float m_replayTime = 0.0f;
    khy::VirtualPad m_replayPad; // the replay's gamepad

    // Toys (Toys.cpp)
    khy::GameShellModule* m_shell = nullptr;
    khy::InputModule* m_input = nullptr;
    std::unique_ptr<khy::ParticleEffects> m_fx;
    std::unique_ptr<khy::ParticleLibrary> m_effects;
    float m_gunCooldown = 0.0f;
    float m_toolTime = 0.0f;               // seconds the Fire / Melt tool has been held on
    uint32_t m_toolFx = 0;                 // the flame or heat shimmer at the tool's tip
    std::unordered_map<uint32_t, glm::vec3> m_lastHitPoint; // where the bat last hit each thing (for its recipe)
    ToolModel m_toolModels[3];
    View m_view = View::Fly;
    Walker m_walker;
    bool m_captured = false;               // Walk mode: the mouse turns the view
    bool m_recapture = false;              // the pause menu let the mouse go: take it back after
    int m_walkCell = 0;                    // Walk mode on a pad: the palette cell LB/RB point at
    static constexpr uint32_t kWalkerThing = 0xffffff00u; // you, to the animals' AI
    static constexpr size_t kMaxTouchThings = 600;        // more and Touched stays quiet (pairs grow as n*n)
    struct Pickup { Tool tool; glm::vec3 position; khy::ModelModule::InstanceId instance = 0; };
    std::vector<Pickup> m_pickups;         // Walk mode: tools lying in the world
    std::vector<std::string> m_cellIds;    // the palette's cells, left to right (Walk mode's LB/RB)
    std::string m_walkCharacter;           // "" = the mannequin
    int m_characterChoice = 0;             // pause menu: 0 = mannequin, else m_walkPeople[i - 1]
    std::vector<std::string> m_walkPeople;
    bool m_dynamicProps = true;            // Play mode: props that don't break roll and tumble (Jolt)
    bool m_swallowFire = false;            // the click that grabbed the mouse isn't a shot
    uint32_t m_swingThing = 0;             // what the bat was aimed at, and where
    glm::vec3 m_swingPoint{0.0f};
    float m_heatFxTime = 0.0f;

    std::unique_ptr<PlayGraphs> m_graphs;
    bool m_graphsDirty = true;          // things came or went: graphs to (un)load
    bool m_graphTouch = false;          // a two-finger gesture on the graph editor
    glm::vec2 m_tapStart{0.0f};         // a press with the hand: a tap is a click
    uint32_t m_tapThing = 0;
};

} // namespace khy_sandbox
