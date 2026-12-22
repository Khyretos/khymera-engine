#pragma once
// Credit: see khy/Wfc.h.

#include "khy/ImpactFeedback.h"
#include "khy/JointLibrary.h"
#include "khy/CrowdShapes.h"
#include "khy/LiveWatch.h"
#include "khy/ui/Element.h"
#include "khy/AssetCatalog.h"
#include "khy/AssetIds.h"
#include "khy/AudioMixer.h"
#include "khy/BackgroundJobs.h"
#include "khy/EditorEdits.h"
#include "khy/SceneFile.h"
#include "khy/Interactions.h"
#include "khy/VehicleRig.h"
#include "khy/Prefab.h"
#include "khy/Module.h"
#include "khy/Uuid.h"
#include "khy/Vehicle.h"
#include "khy/VehicleFlex.h"
#include "khy/SceneLoader.h"
#include "khy/ScriptBehavior.h"
#include "khy/ScriptStateMachine.h"
#include "khy/ScriptCalls.h"
#include "khy/AutoCameraRange.h"
#include "khy/CameraDirector.h"
#include "khy/ScriptFx.h"
#include "khy/ScriptLights.h"
#include "khy/WorldButtons.h"
#include "khy/WorldSigns.h"
#include "khy/ScriptMusic.h"
#include "khy/ScriptStore.h"
#include "khy/ScriptTables.h"
#include "khy/ScriptProcess.h"
#include "khy/ScriptTimeline.h"
#include "khy/ScriptParts.h"
#include "khy/ScriptWires.h"
#include "khy/ScriptDormancy.h"
#include "khy/ScriptZones.h"
#include "khy/ScriptWeather.h"
#include "khy/ScriptCombat.h"
#include "khy/ScriptRagdoll.h"
#include "khy/ScriptGen.h"
#include "khy/ScriptWfc.h"
#include "khy/ScriptWorld.h"
#include "khy/VehicleDamage.h"
#include "khy/RulesScript.h"
#include "khy/EditorPanels.h"
#include "khy/TuneScript.h"
#include "khy/GameData.h"
#include "khy/VehicleKinds.h"
#include "khy/ScriptGameData.h"
#include "khy/ScriptVM.h"
#include "khy/VehicleModel.h"
#include "khy/ai/AiWorld.h"
#include "khy/ai/Crowd.h"
#include "khy/Mods.h"
#include "khy/ai/NavDebris.h"
#include "khy/ai/NavMesh.h"
#include "khy/ai/StuckWatch.h"
#include "khy/modules/ModelModule.h"
#include "khy/net/Protocol.h"

#include <filesystem>
#include <array>
#include <functional>
#include <future>
#include <thread>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "khy/SphereImpostors.h"

namespace khy {

struct MaterialTuning;
class VehicleWreck;

// Where Lua's video.record(asked) may write (security, 2026-11-28): a relative .webm under `project`, or
// "user://<name>.webm" under `recordings`; any other path, "..", or a link leading out gives "" and the reason.
std::filesystem::path videoRecordPath(const std::string& asked, const std::string& project, const std::string& recordings, std::string* why = nullptr);

namespace script_net {
struct BodySpawn; // ScriptBodySpawn.h / net/ScriptSpawns.h
} // namespace script_net
class CharacterIk;
class Equipment;
class DynamicMeshRenderer;
struct MaterialLook; // MaterialLibrary.h
class RigidWorld;
class RigidBodyModule;
class ScriptClock;
class ScriptTerrain;
class ScriptVoxels;
class ScriptWater;
struct NamedSpline; // khy/Spline.h: a path the editor drew (setPathWater)
class ScriptSight;
class ScriptSurf;
struct SurfSpray;
class ScriptBreakables;
class FellingWorld;
class ScriptTwoD;
class ParticleEffects;
class ParticleLibrary;

// Lua gameplay scripts in a game, Garry's Mod style (docs/SCRIPTING.md).
//
// Loads every *.lua in a folder (default "scripts/", or KHY_SCRIPTS_DIR),
// in name order, and reloads a file the moment it changes on disk: edit,
// save, see it in the running game. Each script's hooks, timers and
// everything it made (bodies, models, breakables, UI documents, scenes)
// are replaced on reload, not duplicated. Each script has its own globals.
//
// Realms, by file name: sv_*.lua runs only where the game's physics is the
// truth (offline, or hosting); every other script runs on every player's
// machine. Joining or leaving a game loads/unloads sv_ scripts. What sv_
// scripts spawn (physics bodies, breakables, balls) appears on every
// player's machine too, moving and breaking with the host's copy
// (NetModule spawns; docs/SCRIPTING.md "Multiplayer").
//
// Hooks the engine runs: "Init" (once, after the first load), "Think"
// (dt, every frame), "Tick" (dt, tick; fixed rate, before physics results
// are read), "Contact" (a table per physics contact, capped per frame),
// "Break" (id: a script breakable came apart), "CameraDone" (a camera.path
// reached its end), "NetMessage" (name, data,
// fromPlayer), "Shutdown".
//
// Bindings, each present only when its module is in the game:
//   khy.*        log, time, dt
//   physics.*    box/sphere spawn (drawn by this module), remove, position,
//                velocity, setVelocity, impulse, raycast, joint, motor,
//                jointValue, removeJoint                   (RigidBodyModule)
//   models.*     load, spawn, move, remove, tint, visible, play, event, clips,
//                bounds                                    (ModelModule)
//   breakable.*  box, ball, remove, broken, pieces, count
//                                                          (PhysicsModule, FEMFX)
//   ui.*         open, load, text, rml, class, property, show, close,
//                onClick                                   (UiModule, RmlUi)
//   scene.*      list, load, unload, spawnPoint            (ModelModule + assets/scenes/)
//   light.*      point, move, set, remove, count: lamps     (khy/ScriptLights.h)
//   fx.*         play, start, move, stop, count, names, define, wind: particle
//                effects by name (khy/ParticleLibrary.h, khy/ScriptFx.h)
//   net.*        role, isServer, connected, playerId, players, send
//                                                          (NetModule)
//   audio.*      impact(pos, material, intensity), materials   (AudioModule)
//   input.*      define(id, label, key), pressed, held, value  (InputModule)
//   camera.*     position, forward, target, fov (what the player sees);
//                path, hold, release, directing, shake: cutscenes
//                (khy/CameraDirector.h; hook "CameraDone" when a path ends)
//   terrain.*    create, height, normal, slope, ground, raise, lower, smooth,
//                flatten, paint, scatter, unscatter, layer, info, remove:
//                heightmap ground with trees and rocks
//                (khy/ScriptTerrain.h; collides through RigidBodyModule)
//   clock.*      start, set, pause, resume, stop, hour, time, isDay, sun,
//                dayLength: time of day; Dawn/Dusk/Hour hooks (khy/ScriptClock.h)
//   store.*      save, load, add, remove, keys: what outlives the session
//                (khy/ScriptStore.h; a file by default, see storeUrl)
//
// The panel (F1 panels in khy_demo) lists scripts with their CPU time and
// errors, has Reload, and a one-line Lua console that runs in the console's
// own environment or in any script's.
// A texture path saved on another machine (a baked wreck's absolute "/media/…/play-destruction/runtime/assets/synty/x.png", from
// the PC that baked it) as the relative paths it may be found under here, best first: what follows its last "/runtime/", then
// what follows its first "/assets/" (with the "assets/" kept), then what follows "/games/<name>/". Empty for a relative path.
std::vector<std::string> relocatedTexturePaths(const std::string& absolutePath);

// Runs the game's Lua scripts: loads, reloads and calls their hooks.
class ScriptModule : public Module {
public:
    // A box round a mesh's vertices, so a shadow cascade skips what it cannot see (renderShadow); lo > hi: unknown.
    struct MeshBox {
        glm::vec3 lo{ 1e30f }, hi{ -1e30f };
        // True once a point was added.
        bool valid() const { return lo.x <= hi.x; }
    };
    // The game's models/ folder, then the installed packs. Read on a worker thread from the moment the module starts
    // (a cache of 70 packs takes seconds); the first use waits for it, keeping the window answering.
    const AssetCatalog& catalog();
    // The same without waiting: nullptr while it is still being read (the editor's Assets list shows "Reading...").
    const AssetCatalog* catalogIfReady();
    void rescanCatalog();          // look again (a file was imported into the game's assets/)
    // Runs the Lua scripts in `scriptsDir` (relative to the game's folder).
    explicit ScriptModule(std::string scriptsDir = "scripts");
    ~ScriptModule() override;

    // The module's name in logs and the module list.
    const char* name() const override { return "Scripts"; }
    bool drawsOnGlTier() const override { return true; } // Lua runs anywhere; its 2D layer draws in renderOverDisplay there
    // The modules the scripts need started before them.
    std::vector<ModuleDependency> dependencies() const override;
    // Starts reading the asset packs in the background and sets the scripts up; the scripts run in afterInit.
    void init(Application& app) override;
    void afterInit(Application& app) override; // runs the scripts, once every module has started up
    bool loadingTips(LoadingTips& out) const override; // the game's game.json "loading" (the load screen's tips)
    // Moves the 2D toolkit's bodies, then calls the scripts' Tick hook.
    void fixedUpdate(const FixedUpdateContext& ctx) override;
    uint64_t stateHash() const override; // the 2D toolkit's bodies and rigid bodies (0 without them)
    // Calls Init on the first frame, adds the editor's placed models, then the scripts' per-frame work.
    void update(const UpdateContext& ctx) override;
    // While the game is paused (the editor's pause), draws again what an editor edit changed (buildDrawLists).
    void frameStart(const UpdateContext& ctx) override;
    // Hook "WindowClosed" (id) when the player closes an extra window (EventType::WindowClosed, G640).
    void onInput(const InputEvent& event) override;
    // Draws the scripts' batched shapes, terrain, voxels and water.
    void render(const RenderContext& ctx) override;
    // Draws the scripts' glass and effects (fx.*).
    void renderTranslucent(const RenderContext& ctx) override;
    // Draws the shadows of the scripts' batched shapes, terrain and voxels.
    void renderShadow(const ShadowRenderContext& ctx) override;
    // Draws the scripts' 2D layer over the 3D view (the GL tier draws it in renderOverDisplay).
    void renderOverlay(const RenderContext& ctx) override;
    // The GL tier's place for the 2D layer: the same picture, before the UI.
    void renderOverDisplay(const RenderContext& ctx) override;
    void renderUiOverlay() override; // the world-button prompt over a covering panel (task 166c)
    // The Scripts (Lua) window: the folder, memory, counts and each file's state.
    void renderUi() override;
    // Calls the scripts' Shutdown hook and lets go of everything they made.
    void shutdown() override;

    // Drives a vehicle.spawn vehicle, as vehicle.drive does. False when there is no such vehicle.
    bool driveVehicle(int vehicle, const VehicleInput& input);
    // Where a rider's hips, hands and feet go now: the vehicle's own interactions.json shapes ("seat", "hand_l",
    // "hand_r", "foot_l", "foot_r"; the editor moves them and the rider follows), else the guesses made at spawn.
    bool vehicleRiderPoints(int vehicle, VehicleRiderPoints& out);
    // KD gap 3: the same for a model with a vehicle rig (Animation Studio > Object > Vehicle; player.ride): the hips on
    // the rig's seat (its Sit shape), each hand on the grab shape of a stick (VehicleControl::hand) where the stick has
    // moved it now, the feet on "foot_l"/"foot_r". False when the copy has no rig.
    bool rigRiderPoints(ModelModule::InstanceId instance, VehicleRiderPoints& out);

    // The script engine.
    ScriptVM& vm() { return *m_vm; }
    // The state machines scripts made with fsm.* (the editor's State Machine panel lists and drives them).
    ScriptStateMachine& stateMachines() { return m_fsm; }
    // The same, read only.
    const ScriptStateMachine& stateMachines() const { return m_fsm; }
    // The game's own menu opened or closed (GameShellModule): hook "Menu"
    // (open). Runs while the game is paused, when Think doesn't.
    // World signs step aside at once (KD phone n111: the foreman's name tag stayed over the Pause menu): the paused
    // game no longer places them each frame, so the page is hidden here.
    void menuChanged(bool open) {
        m_signs.setCovered(open);
        if (open) m_signs.hide();
        if (m_vm) m_vm->callHook("Menu", open);
    }
    // A player setting changed in the menu (GameShellModule): hook "Settings" (key, "" after Defaults).
    void settingChanged(const std::string& key) {
        if (m_vm) m_vm->callHook("Settings", key);
    }
    // Runs one line in the Lua console, as typed there and Enter (the editor step console=<lua>; tests and pictures).
    void consoleRun(const std::string& line);
    // console.*: the developer console's Lua side and its lua / scene / reset_progress commands (khy/DevConsole.h).
    void bindConsole();
    bool hasVm() const { return m_vm != nullptr; } // false until init() has run
    // The scripts folder this module runs.
    const std::string& scriptsDir() const { return m_dir; }
    // The live editor's edits to models scripts placed (ED3, khy/EditorEdits.h):
    // the stable key of an instance ("" when no script placed it), the edits
    // so far (applied when the script spawns it again), and saving them to
    // editor_placed.json in the scripts folder.
    std::string placedKey(ModelModule::InstanceId instance) const;
    ModelModule::InstanceId placedInstance(const std::string& key) const; // 0: none now (its script not loaded)
    // Sets the editor's edit for the model placed under `key`.
    void setPlacedOverride(const std::string& key, const PlacedOverride& o) { m_placed.models[key] = o; }
    // Drops the editor's edit for `key` (the script's own place counts again).
    void forgetPlacedOverride(const std::string& key) { m_placed.models.erase(key); }
    // E10 nesting (Godot's node tree): a placed model hung under another by key. Children keep their own place in the
    // file and follow when their parent moves (the editor and models.move/aim both carry them). A parent that would
    // make a loop is refused (false). "" takes the child off its parent.
    bool setPlacedParent(const std::string& child, const std::string& parent);
    std::string placedParent(const std::string& key) const;
    std::vector<std::string> placedChildren(const std::string& key) const; // direct children, sorted
    bool placedIsUnder(const std::string& key, const std::string& ancestor) const; // ancestor somewhere above key
    // G293 (Kees's voice note E10: "how do you make a character grab an item, the inspector holding a clipboard?"): any
    // character holds a thing in a hand, with no script. The item rides the hand bone with its first grab point (Assets >
    // Where a hand holds it) in the palm, as player.hold puts it; grip edits show at once. `where`: "right hand" (also
    // "" and "right"), "left hand" ("left"), or the name of one of the character's slots (slots.*, a bone frame).
    // False and why when the character has no such hand or slot, or no skeleton. models.hold / models.letGo in Lua.
    bool holdIn(ModelModule::InstanceId character, ModelModule::InstanceId item, const std::string& where, std::string* why = nullptr);
    void letGo(ModelModule::InstanceId item); // it stays where it was
    ModelModule::InstanceId heldBy(ModelModule::InstanceId item) const; // 0: nothing holds it
    std::string heldWhere(ModelModule::InstanceId item) const;           // "": nothing holds it
    // The places `character` can hold things: "right hand", "left hand" (when its skeleton has them) and its slots.
    std::vector<std::string> holdPlaces(ModelModule::InstanceId character) const;
    // The same for placed models (editor_placed.json "held"): the child held by its parent at `where` ("" = only nested,
    // it keeps its own place). False and why when it has no parent or the parent can't hold it there.
    bool setPlacedHeld(const std::string& child, const std::string& where, std::string* why = nullptr);
    // Who holds a placed thing ("" when no one).
    std::string placedHeld(const std::string& key) const;
    // Moves `instance` to `to` and every placed child under it by the same change (recursively), keeping the
    // children's edits for Save when `keep` (the editor's moves; a script's move keeps none).
    void moveWithChildren(ModelModule::InstanceId instance, const glm::mat4& to, bool keep = false);
    // E9 scene cameras (Godot's Camera3D.current, Unity's main camera): a placed model the game looks from.
    // "" = none, the game's own camera as before. Saved with the scene.
    void setViewCamera(const std::string& key) { m_placed.viewCamera = key; }
    const std::string& viewCamera() const { return m_placed.viewCamera; }
    EditorOverrides::SceneCamera sceneCamera(const std::string& key) const {
        const auto it = m_placed.cameras.find(key);
        return it == m_placed.cameras.end() ? EditorOverrides::SceneCamera{} : it->second;
    }
    // Sets a placed camera's field of view and pitch (the Inspector's Camera section); the defaults remove its entry.
    void setSceneCamera(const std::string& key, const EditorOverrides::SceneCamera& c) {
        if (c.fovDegrees <= 0.0f && c.pitchDegrees == 0.0f) m_placed.cameras.erase(key);
        else m_placed.cameras[key] = c;
    }
    // Where a placed model looks from as a camera: its "view" part when it has one (+ Add > Camera), else itself; its
    // +z tipped by the camera's pitch. False when the key has no model now.
    bool sceneCameraShot(const std::string& key, glm::vec3& position, glm::vec3& target, float& fovDegrees) const;
    // The Terrain row (19 Dec): the editor's changes to terrain.create's settings (ScriptTerrain::settings()), saved with
    // the scene as "terrain". Empty values take the change away (the script's own number again). They count from the
    // next time the script makes the land: remakeTerrain().
    void setTerrainSetting(const std::string& key, const std::vector<float>& values) {
        if (values.empty()) m_placed.terrain.erase(key);
        else m_placed.terrain[key] = values;
    }
    const std::map<std::string, std::vector<float>>& terrainSettings() const { return m_placed.terrain; } // the changes kept now
    // Runs the script that made the terrain again, so the land is made anew with the settings as they are now
    // (only that script: the rest of the level stays). False with why when there is no terrain or it failed.
    bool remakeTerrain(std::string* why = nullptr);
    // Runs one script file again. When it made the land, the editor's brush strokes stay on it, saved or not (R46).
    bool reloadKeepingStrokes(const std::string& path);
    // Every editor edit kept so far (models, lights, groups, names, added models).
    const EditorOverrides& placedOverrides() const { return m_placed; }
    // The scene's wires go into the scene file with the placed models (EditorOverrides::wires).
    void setSceneWires(const std::vector<Wire>& wires) { m_placed.hasWires = true; m_placed.wires = wires; }
    // Surfaces (task 158-7, ScriptSurfaces.cpp): another texture in place of a
    // model's albedo textures, for one copy (a script's or the editor's model,
    // by its saved key) or every copy of its asset; kept by Save in
    // editor_placed.json and applied whenever such a model is placed. "" = its own.
    bool setSurfaceTexture(ModelModule::InstanceId instance, const std::string& file, bool everyCopy, std::string* why = nullptr);
    std::string surfaceTexture(ModelModule::InstanceId instance, bool* everyCopy = nullptr); // as stored ("" = none)
    // Paint (G448, khy/Paint.h): the copy's own colours and decal, kept like its texture above (decal stored by
    // storedTexturePath). An empty paint takes it off. False with `why` when the model has no paint slots.
    bool setSurfacePaint(ModelModule::InstanceId instance, const Paint& paint, bool everyCopy, std::string* why = nullptr);
    // What setSurfaceTexture / setSurfacePaint with the same everyCopy would replace: this copy's own, or the one every
    // copy has, never one for the other (undo puts it back in the same place, R50).
    std::string surfaceTextureOf(ModelModule::InstanceId instance, bool everyCopy);
    Paint surfacePaintOf(ModelModule::InstanceId instance, bool everyCopy);
    Paint surfacePaint(ModelModule::InstanceId instance, bool* everyCopy = nullptr); // as stored (empty = none)
    Paint resolvedPaint(Paint paint);                                                 // the decal as a file on this machine
    // models.paint / vehicle.paint: sets from the table at `arg` (when one), returns the paint table (ScriptSurfaces.cpp)
    int luaPaint(lua_State* L, ModelModule::InstanceId instance, int arg, const char* fn);
    std::string resolveTexture(const std::string& stored);     // the file on this machine ("" = not found)
    // A decal's texture name as the renderer takes it: a built-in as it is, else assets/decals/<name>.png found in
    // the game's folder, then the packs (resolveTexture); not found: the name, for the run folder's assets/decals.
    std::string decalTexturePath(const std::string& name);
    std::string storedTexturePath(const std::string& file);    // relative to the game's or the packs' folder when in one
    std::string packsFolder();                                 // where the packs are ("" = none installed)
    // The editor's look for a material (MaterialLibrary::setLook), kept in material_looks.json in the game's folder
    // and read at start. False with `why` when it couldn't be saved.
    bool setMaterialLook(const std::string& material, const MaterialLook& look, std::string* why = nullptr);
    std::string materialLooksFile() const; // material_looks.json in the project's (game's) folder
    // What a prop is made of, chosen in the editor (PropMaterials), kept in prop_materials.json in the same folder.
    bool setPropMaterial(const std::string& asset, const std::string& material, std::string* why = nullptr);
    // The Material Editor's saves (docs/EDITOR.md "The Material Editor"), in the same folder:
    // model_materials.json, the game's changes to its models' own materials (khy/ModelMaterialOverrides.h), laid over
    // each model as it loads; and materials.json, the game's library materials (MaterialLibrary), read at start.
    const ModelMaterialOverrides& modelMaterials() const { return m_modelMaterials; }
    bool saveModelMaterials(const ModelMaterialOverrides& overrides, std::string* why = nullptr);
    // Writes these library materials into materials.json (others already there are kept).
    bool saveGameMaterials(const std::vector<std::string>& ids, std::string* why = nullptr);
    std::string gameDataFile(const std::string& name) const; // `name` in the project's (game's) folder, "" = none
    // How every copy of `asset` differs from its material (khy::MaterialTuning: tougher, hollow, ...), saved to the same
    // prop_materials.json; breakables made after it take it.
    bool setPropTuning(const std::string& asset, const MaterialTuning& tuning, std::string* why = nullptr);
    // Generated by (task 158-8, ScriptGenPlace.cpp): what made a model a
    // generator placed: the generator, its seed and fingerprint, the command
    // that makes the same world, and the stage, rule, cell and room behind
    // this one piece. gen.place keeps it; C++ generators call markGenerated.
    struct GenOrigin {
        std::string generator;
        int version = 1;
        uint64_t seed = 0;
        std::string fingerprint; // the layout's, hex
        std::string command;     // ./khy gen ... that makes the same world
        std::string stage, rule, source;
        int cellX = 0, cellY = 0; // 1-based as Lua's; 0: none
        int node = 0;             // 1-based; 0: none
        std::string nodeKind;     // "room", "boss", ...
        int index = 0;            // which placement of the layout (1-based)
        // Where they are in the world, for the editor to outline: the cell's middle and size, the room's corners.
        bool hasCell = false, hasNode = false;
        glm::vec3 cellCentre{ 0.0f };
        float cellSize = 1.0f;
        glm::vec3 nodeLo{ 0.0f }, nodeHi{ 0.0f };
        bool hasWorld = false;                    // the whole layout's corners on the ground (gen.place)
        glm::vec3 worldLo{ 0.0f }, worldHi{ 0.0f };
        std::string blueprint; // the blueprint key it stands for (task 158-9): "e:0:3,4:n", "i:torch@3,4"; "" none
    };
    // Marks an instance as made by a generator.
    void markGenerated(ModelModule::InstanceId instance, GenOrigin origin);
    const GenOrigin* generatedBy(ModelModule::InstanceId instance) const; // null: no generator placed it
    size_t generatedCount(const std::string& fingerprint) const;          // pieces of that world still standing
    // Writes the editor's edits to editor_placed.json in the scripts folder (keeping the old file in the history); `where` gets the file.
    [[nodiscard]] bool savePlacedOverrides(std::string* where, std::string* error);
    // Writes only which scene is open into editor_placed.json, the rest of the file as it is on disk: opening another
    // scene after Don't Save must not write the unsaved edits (shadow desktop 19 Dec, Scenes 3).
    [[nodiscard]] bool rememberOpenScene(std::string* error);
    // Scenes made in the editor (ScriptEditorScenes.cpp; File > New / Open / Save Scene, game.json "startScene", Lua
    // scene.switch): the things placed in the editor belong to the open scene and are saved in
    // <project>/scenes/<name>.scene.json; what scripts place stays in editor_placed.json for every scene.
    bool openScene(const std::string& name, std::string* why = nullptr); // the open scene's things go, this one's come
    bool newScene(const std::string& name, std::string* why = nullptr);  // an empty scene, written at once, then opened
    bool saveOpenScene(std::string* where, std::string* why);            // the open scene's things into its file
    bool saveSceneAs(const std::string& name, std::string* where, std::string* why); // the things placed now become that scene
    // Back to the game's own world (no scene file): the scene's things go, and the things placed while no scene was open
    // (editor_placed.json's own) come back. Opening a scene keeps those aside, and editor_placed.json keeps them saved.
    bool closeScene(std::string* why = nullptr);
    // Play with unsaved changes in the open scene (R30): from keepSceneAside(true) on, the first scene.switch keeps what
    // stands in the open scene, saved or not, aside; bringSceneBack puts it back with the same keys, so the editor's undo
    // steps still find their things. False when no script switched (nothing was kept). Either call ends the keeping.
    void keepSceneAside(bool on);
    bool bringSceneBack();
    // The editor's say in a scene.switch: true when it asks about unsaved changes first and opens the scene itself.
    std::function<bool(const std::string& name)> sceneSwitchAsk;
    bool sceneKeptAside() const { return m_asideScene != nullptr; } // a script switched, and the scene from before is kept
    const std::string& openSceneName() const { return m_placed.scene; } // "" = no scene open (the older single file)
    std::filesystem::path sceneFileOf(const std::string& name) const;   // <project>/scenes/<name>.scene.json
    std::vector<std::string> projectScenes() const;                     // the project's scenes, by name, A to Z
    static bool validSceneName(const std::string& name);                // letters, digits, _ and -; not empty
    // A script's level content moved into the scene (G899, the editor's Move into Scene, EditorSceneMove.cpp): the editor
    // places its own copy of a script's model, and the script's model is "baked away": not drawn, no collider, its id kept
    // so the script still works. Found again on every run by its script, model file and where the script put it (cm), not
    // by spawn order: a script that spawns more or fewer things before it still finds the same model. Saved in
    // editor_placed.json "bakedModels". A script's static boxes go the same way through setBodyRemoved.
    static std::string bakedModelKey(const std::string& script, const std::string& modelFile, const glm::vec3& spawnedAt);
    std::string bakeKeyOf(ModelModule::InstanceId instance) const; // "" for a model no script spawned with models.spawn
    void setModelsBaked(const std::set<std::string>& keys, bool on); // every script model with one of these keys: away (on) or back
    // A static body's look (the real KD check, 19 Dec): KD lays Synty road tiles on a grey road box, so deleting the box
    // left the tiles, and the road, standing. A body's dressing is the script models lying flat on its top (no more than
    // kDressingTall high, their middle over its top, their bottom within a few cm of it) when together they cover at least
    // half of it: the editor deletes and moves them with the body, as one thing. Little things on a big ground box cover
    // too little of it to count. Only for a body turned about the up axis alone.
    static constexpr float kDressingTall = 0.3f; // m
    // Whether a model's world box lo..hi lies flat on the top of a box (middle, turn, half sizes).
    static bool liesFlatOn(const glm::vec3& centre, const glm::quat& turn, const glm::vec3& half, const glm::vec3& lo, const glm::vec3& hi);
    // The script models dressing static body `body` (see above); empty when there are none or they cover too little.
    std::vector<ModelModule::InstanceId> bodyDressing(uint32_t body) const;
    // The static body script model `instance` dresses (bodyDressing), 0 when none.
    uint32_t dressedBody(ModelModule::InstanceId instance) const;
    bool modelBakedAway(ModelModule::InstanceId instance) const { return m_bakedAway.count(instance) != 0; } // its copy is in the scene now
    // A script model its script moved, showed, hid, animated, held or nested after spawning it (models.move, aim, visible,
    // play, hold, setParent): its script drives it, so a copy in the scene would not follow. Move into Scene leaves it.
    bool modelDriven(ModelModule::InstanceId instance) const { return m_drivenModels.count(instance) != 0; }
    // A script model spawned more than kLevelSpawnSeconds of play after the scripts started: made by the game as it runs
    // (a crate's ring, a dropped thing), not the level, so a lightmap leaves it out (row 87 round 3: CB's legendary
    // crate ring was baked, and the game spawns it elsewhere or not at all).
    bool spawnedInPlay(ModelModule::InstanceId instance) const {
        const auto at = m_spawnClock.find(instance);
        return at != m_spawnClock.end() && at->second > kLevelSpawnSeconds;
    }
    static constexpr double kLevelSpawnSeconds = 5.0; // spawnedInPlay: what the scripts spawn before this is the level
    // Script lights (light.point) go the same way: found by their script and where it put them ("town1.lua light@120,410,-50",
    // cm), saved in editor_placed.json "bakedLights"; a baked-away light keeps its slot (the script's handle still works)
    // but stays off, light.set's "on" included. A light its script moved or changed (light.move, light.set) is driven.
    static std::string bakedLightKey(const std::string& script, const glm::vec3& placedAt);
    std::string lightBakeKey(int slot) const;                         // "" for a slot no light.point made
    void setLightsBaked(const std::set<std::string>& keys, bool on);  // every script light with one of these keys: off (on) or back
    bool lightBakedAway(int slot) const;                              // its copy in the scene shines instead
    bool lightDriven(int slot) const;                                 // its script moves or changes it after placing it
    // What one script file ("town1.lua") made that Move into Scene can take: its models and its static bodies, and the files
    // that made any, A to Z, with how many things each.
    struct ScriptContent {
        std::vector<ModelModule::InstanceId> models;
        std::vector<uint32_t> bodies;
        std::vector<int> lights; // light.point slots
    };
    ScriptContent scriptContent(const std::string& file) const;               // what that file made, still in the scene
    std::vector<std::pair<std::string, size_t>> scriptsWithContent() const;   // the files that made any, with how many things
    // A script model's look for the scene's copy under `key`, before it is placed: its texture (models.texture, or one chosen
    // in Surfaces), the paint chosen for it and the material colours it draws with now (models.color).
    void giveSurfaceTo(ModelModule::InstanceId from, const std::string& key);
    // Writes the things (things.json) and remembers it, so the live reload does not take the editor's own save for an outside edit.
    [[nodiscard]] bool saveThings(std::string* error);
    // One building model (task 158-9, khy/Blueprint.h, ScriptGenPlace.cpp): a world gen.place put down keeps
    // its generator's blueprint and the hand edits laid over it (<game folder>/blueprints/<generator>-<seed>.json,
    // read again each time it is placed, so they survive regenerating). The editor's plans and 3D view edit it.
    struct BlueprintWorld {
        blueprint::Document doc; // as the generator made it
        blueprint::Edits edits;  // the hand edits
        std::string fingerprint, source, file; // file: the edits file, relative to the game folder
        GenOrigin world;                        // the generator, seed and command (no piece's own story)
        glm::vec3 origin{ 0.0f };
        std::string group, fallback;
        std::map<std::string, ModelModule::InstanceId> pieces; // blueprint key -> the piece standing for it now
        // The blueprint document as it is now.
        blueprint::Document now() const { return blueprint::apply(doc, edits); }
    };
    const BlueprintWorld* blueprintWorld(const std::string& fingerprint) const; // null: no such world placed
    // The world a piece belongs to; null when no generator placed it.
    const BlueprintWorld* blueprintWorldOf(ModelModule::InstanceId instance) const;
    std::vector<std::string> blueprintWorlds() const; // fingerprints, in the order they were placed
    // One change (Remove, Restore, Wall, Door ...) to a world's blueprint: saved, and the 3D view follows at once
    // (the piece goes, or the new one stands). False (and why) for a key it does not know.
    bool editBlueprint(const std::string& fingerprint, const std::string& key, blueprint::Change change, std::string* why = nullptr);
    // The hand edits kept for a generator and seed (<game folder>/blueprints/...), whether or not the world is placed
    // (the World Blueprint view, task 174, edits worlds it only shows); empty when there are none.
    blueprint::Edits blueprintEditsOnDisk(const std::string& generator, uint64_t seed) const;
    // Writes those hand edits for a generator and seed; false when it can't.
    bool saveBlueprintEditsOnDisk(const std::string& generator, uint64_t seed, const blueprint::Edits& edits);
    // Runs the script that placed the world again: the generator makes it anew and the hand edits are laid over it.
    bool regenerate(const std::string& fingerprint, std::string* why = nullptr);
    // The level builder (task 158-4): models placed in the editor itself,
    // saved in editor_placed.json ("added" + their placement under "models")
    // and placed again at the start of every run. `asset` is what models.load
    // takes: a pack asset ("POLYGON_Town/SM_Prop_Crate_01") or a path in the
    // game's folder. 0 (and why) when it can't be loaded. `loaded`: the model
    // already in memory for that asset (Ctrl+D copies the picked model's own,
    // so a copy never reads its file again); 0 loads it by `asset`.
    // `wanted`: the instance id it had before (undo and redo put a removed model back under its old id, so earlier undo
    // steps and the Scene tree's "#N" still name it); 0 gives a new one. A key that had a UUID (task 234) gets it back.
    ModelModule::InstanceId addEditorModel(const std::string& key, const std::string& asset, const PlacedOverride& at, std::string* why = nullptr,
                                           ModelModule::ModelId loaded = 0, ModelModule::InstanceId wanted = 0);
    void removeEditorModel(const std::string& key); // the instance and everything saved for it (its UUID is kept for an undo)
    // The scene's streams (G781 step 4, khy/Spline.h "stream" paths) as flowing water owned by kPathWaterOwner: the old
    // ones go, one river per stream path; returns how many. The editor calls it when a stream changes; loadPathWater
    // reads the open scene's paths file (scenes opening and closing, the start).
    size_t setPathWater(const std::vector<NamedSpline>& paths);
    void loadPathWater(); // setPathWater with the open scene's paths file (paths/<scene>.paths.json)
    static constexpr const char* kPathWaterOwner = "scene paths"; // what the streams' water is released by
    std::string newEditorKey() const;                // "editor#N", never used in this run (a removed one may come back by undo)
    // True for a key the editor made ("editor#N"), not a script.
    bool isEditorKey(const std::string& key) const { return key.rfind("editor#", 0) == 0; }
    // Moves (erase) or copies every entry of an editor-placed thing ("editor#N") from one set of edits to another: its
    // asset, place, group, name, id, texture, paint, colours, icon and lock.
    static void takeEditorKeyed(EditorOverrides& from, EditorOverrides& to, bool erase);
    // Prefabs (task 158-5, khy/Prefab.h): <game folder>/prefabs/*.prefab.json,
    // a model with named parts (lights, effects, sounds, models, sockets,
    // origins). A copy is an ordinary model instance (models.move, the editor's
    // gizmo, Save all work on it); its parts follow it every frame and go with it.
    prefab::Library& prefabs();
    // A copy standing at `at`, owned by `source` (a script, or "editor"). 0 (and why) when it can't be made.
    ModelModule::InstanceId spawnPrefab(const std::string& name, const glm::mat4& at, const std::string& source, std::string* why = nullptr);
    void reapPrefabs(); // copies whose model is gone drop their parts now (ScriptPrefabs.cpp)
    const std::string* prefabOf(ModelModule::InstanceId instance) const; // its prefab's name; null: not a prefab copy
    // Every prefab copy's prefab name by its instance, at once (the scene tree names a few thousand rows a frame: prefabOf scans).
    std::unordered_map<ModelModule::InstanceId, std::string> prefabNames() const;
    // The prefab changed in memory (the editor): every copy makes its parts again.
    void prefabChanged(const std::string& name);
    // Only its parts' places changed (the editor's gizmo): the copies put them again, nothing made anew.
    void prefabPlacesChanged(const std::string& name);
    // Where a copy's part is now (false: no such copy or part).
    bool prefabPartWorld(ModelModule::InstanceId instance, const std::string& part, glm::mat4& out) const;
    // How many copies of each prefab stand now.
    size_t prefabCopies(const std::string& name) const;
    // Prefab components at run time (khy/Prefab.h "Components", ScriptPrefabBodies.cpp): a copy with a body stands in
    // the physics. While the editor is open, copies the editor placed hold still where they were put (a dynamic one
    // falls only in Play); when the editor comes back they go back there, as in other editors.
    // Leaving the editor (Play) notes what is shown; coming back puts it back as it was (G101).
    void setEditing(bool editing);
    // True while the editor is open (setEditing).
    bool editing() const { return m_editing; }
    // The physics body of a copy (RigidWorld::kNoBody: none), for the editor's collider outline and tests.
    uint32_t prefabBody(ModelModule::InstanceId instance) const;
    /// True when `body` is the physics body of a prefab copy (one the editor's + Add or prefab.spawn made): scripts may push it with physics.impulse, velocity and the rest.
    bool isPrefabBody(uint32_t body) const;
    // The copy whose body `body` is (0: none); `falls` says whether it is dynamic (falls in Play, held still by the editor now).
    ModelModule::InstanceId prefabCopyOfBody(uint32_t body, bool* falls = nullptr) const;
    // A body a script made with physics.box / physics.sphere / physics.ground: which file and line made it, its shape
    // and density (the editor's Inspector "Made by" and View source). false: no script made it.
    struct ScriptBodyInfo {
        std::string source; // the script file, as the script module names it
        int line = 0;       // the line that called physics.box, 0 when unknown
        bool sphere = false;
        float density = 0.0f;
        bool box = false;           // physics.box (not a sphere, capsule, wedge or hull)
        glm::vec3 color{ 0.8f };    // the colour it is drawn in
        uint8_t look = 0;           // script_net::BodySpawn::Look: solid, glass, hidden
    };
    // Fills out which script line made a physics body; false when no script made it.
    bool scriptBody(uint32_t body, ScriptBodyInfo& out) const;
    // The collision layers' names (game.json "collisionLayers"; "Default" when it has none), and their bit masks.
    const std::vector<std::string>& collisionLayerNames();
    uint32_t collisionMask(const std::vector<std::string>& names, uint32_t fallback); // unknown names are left out
    // What a body on `layers` collides with when it names nothing: every layer but the project's pairs that never touch
    // (game.json "layerPairsOff", Game settings > Layers).
    uint32_t defaultCollidesWith(uint32_t layers);
    const std::vector<std::pair<std::string, std::string>>& layerPairsOff(); // the project's pairs of layers that never touch
    // The layers the camera's see-through cuts open (game.json "seeThroughLayers", the editor's Camera page); empty: none.
    const std::vector<std::string>& seeThroughLayers();
    uint32_t seeThroughMask(); // their bits; 0 (nothing is cut) when none are named (Lighting::CameraCutout::layers)
    void collisionLayersChanged() { m_layerNamesRead = false; } // the editor wrote game.json
    // A built-in shape's model file (khy/ShapeMesh.h): writes <game>/<prefab.model> from prefab.shape. False and why.
    [[nodiscard]] bool writeShapeModel(const prefab::Prefab& prefab, std::string* why = nullptr);
    // The prefab's model file changed (a new shape size): every copy draws the new one, under the same instance id.
    void remakePrefabModel(const std::string& name);
    // Prefab files the scan just read whose built-in shape (kind, size, segments) differs from `before`, typed into
    // the file by hand: each gets its mesh made again, and a new kind its fitted collider (ScriptPrefabs.cpp).
    void remakeTypedShapes(const std::map<std::string, prefab::ShapeInfo>& before);
    // What models.load would take to load this instance's model again: its
    // pack asset, or its path inside the game's folder; "" when neither.
    std::string assetOf(ModelModule::InstanceId instance); // scans the catalog on first use
    std::string assetOfModel(ModelModule::ModelId model);  // the same for a model ("" when it is in no pack or game folder)
    // Interactions (task 158-6, khy/Interactions.h): <game folder>/interactions.json,
    // tags and grab, sit and use shapes per asset. A prefab copy's entry is
    // "prefab:<name>", else its model's (assetOf).
    interact::Table& interactions();
    // The entry for an instance; `key` (if given) gets the asset it is filed under, found or not.
    const interact::Entry* interactionsOf(ModelModule::InstanceId instance, std::string* key = nullptr);
    // The whole move of the animation this copy plays now (interact.play; identity when none): a rider on it follows.
    glm::mat4 objectWhole(ModelModule::InstanceId instance);
    // Runs or stops a part's own motion on a copy (interact.motor; the Animation editor's Object tab tries it): false
    // when the part (mesh name or id) has no motion, or physics moves the copy's shape.
    bool setObjectMotor(ModelModule::InstanceId instance, const std::string& part, bool on);
    // True when that part's motor runs on the copy.
    bool objectMotorOn(ModelModule::InstanceId instance, const std::string& part);
    // KD gap 3: one step of the copy's vehicle rig from the game's input axes (interact.rig, and the Object tab's Try):
    // null when it has no rig, or physics moves its shape already. stopObjectRig lets its parts go back.
    const vehicle::RigState* stepObjectRig(ModelModule::InstanceId instance, const std::map<std::string, float>& inputs, float dt, std::string* why = nullptr);
    // Stops an object's rig.
    void stopObjectRig(ModelModule::InstanceId instance);
    // True while an object's rig runs.
    bool objectRigOn(ModelModule::InstanceId instance) const;
    // The same for a model (by its asset); null when it has none.
    const interact::Entry* interactionsOfModel(ModelModule::ModelId model);
    // Tags per copy (task 158-10): one copy can carry its own tags instead of its asset's, filed in
    // interactions.json as "copy:<copyKey>" (the first tag "=" marks the list as this copy's own).
    // (interact::ownTagsEntry / tagsFor). copyKey: a generated piece's generator, seed and placement ("gen:wfc/7#12": the same seed makes
    // the same piece again), else the key a script placed it under ("level.lua#3"); "" for neither.
    std::string copyKey(ModelModule::InstanceId instance) const;
    // The tags that count for a copy: its own when it has them (`own` true), else its asset's.
    std::vector<std::string> tagsOf(ModelModule::InstanceId instance, bool* own = nullptr);
    // Loads a model as models.load does (a pack's asset, then a path in the game's folder); 0 and `why` when it can't.
    // twoSided: every static mesh gets its back faces too (khy::makeTwoSided), as its own copy of the model: an open
    // shell such as a parachute's canopy, seen from below, showed only the part whose outside faces the camera.
    ModelModule::ModelId loadAsset(const std::string& asset, std::string* why = nullptr, bool twoSided = false);
    // The same lookup as loadAsset (a pack's asset, then a path in the game's folder or the runtime folder), but the model's data stays in memory instead of going to the GPU (HLOD baking). False with `why` when not found.
    [[nodiscard]] bool loadAssetData(const std::string& asset, ModelData& out, std::string* why = nullptr);
    // The files a relative asset path can mean, in the order loadAsset tries them, each once and only those that
    // exist: a pack's copy, the game's folder, the scripts folder (KHY_SCRIPTS_DIR), "scripts/..." under the
    // scripts folder, the runtime folder. Empty for a name that is not a safe relative path.
    std::vector<std::filesystem::path> assetFiles(const std::string& name) const;
    // The editor's lock (Scene tree padlock): a locked model or light can't be
    // picked in the view or moved by the handles; kept by Save.
    // A static body deleted in the editor: its place and size in cm (the script makes it again every run).
    static std::string removedBodyKey(const glm::vec3& centre, const glm::vec3& halfExtents);
    // The bodies in `world` the saved body edits (removed, hidden, moved, sized by key) apply to: the static ones, less
    // `notTheScripts` (the prefab copies' bodies: a box moved into the scene has its script original's key, G984).
    static std::set<uint32_t> scriptStaticBodies(const RigidWorld& world, const std::set<uint32_t>& notTheScripts);
    // Deletes it (on) or brings it back: now, and after Save on every run.
    void setBodyRemoved(const std::string& key, bool on);
    void setBodiesRemoved(const std::vector<std::string>& keys, bool on); // many at once (G899 Move into Scene: a town's roads)
    // The editor's hide and move of a static body or a breakable, by key; saved with the other edits.
    bool bodyTakenOut(uint32_t body) const {
        for (const auto& [key, ids] : m_takenOut)
            for (const uint32_t id : ids)
                if (id == body) return true;
        return false;
    }
    uint32_t bodyBreakable(uint32_t body) const;             // the breakable this body is a piece of, 0 for none
    bool bodyInvisible(uint32_t body) const;                 // a script body made with visible = false
    std::string bodyKey(uint32_t body);                      // "" when it isn't a static body
    bool bodyHidden(const std::string& key) const { return m_placed.hiddenBodies.count(key) > 0; } // the Scene tree's eye is shut on it (saved)
    void setBodyHidden(const std::string& key, bool hidden); // shuts or opens that eye; a hidden one is not drawn (its physics stays, nothing wakes)
    void setBreakableCut(bool on, float y);                  // the editor's cut-away: breakable pieces higher than y are not drawn (their physics stays)
    // The editor's Isolate (G923, H): on, only these script bodies and breakables are drawn (their physics, and every
    // other one's, stays). Off draws them all again.
    void setIsolated(bool on, const std::set<uint32_t>& bodies, const std::set<uint32_t>& breakables);
    void moveBody(const std::string& key, uint32_t body, const glm::vec3& position, const glm::quat& rotation); // a static body moved in the editor, kept by Save
    // A static script box made this big in the editor (G930: the Inspector's Half size, the size handles), kept by Save;
    // false when it is not a box.
    bool sizeBody(const std::string& key, uint32_t body, const glm::vec3& halfExtents);
    glm::vec3 breakableShift(const std::string& key) const; // how far the editor moved a breakable from where it was made (0: not moved)
    void shiftBreakable(const std::string& key, const glm::vec3& shift); // moves a breakable (or one piece, G943) that far from where it was made, kept by Save
    // The pieces of breakable `from` hidden in the editor ("<from>/<piece>") are hidden on `to` too: Move into Scene's
    // copy of a house shows what its original showed (G943).
    void carryHiddenPieces(const std::string& from, const std::string& to);
    bool bodyUnseen(uint32_t body) const;                     // a script body that is never drawn
    bool placedLocked(const std::string& key) const { return !key.empty() && m_placed.locked.count(key) != 0; } // the Scene tree's padlock is shut on it
    // Locks or unlocks the model or light placed under `key`.
    void setPlacedLocked(const std::string& key, bool on) {
        if (on) m_placed.locked.insert(key);
        else m_placed.locked.erase(key);
    }
    // Entity ids (task 234, khy/Uuid.h, docs/UUIDS.md): the UUID of a model instance or a light. Placed things have a
    // stable one (saved ids in editor_placed.json, else derived from the project's id and the key); anything else
    // (a model C++ made, a spawn with no key) gets a random one for this run, which findEntity also answers.
    // "" for an instance or slot that does not exist.
    std::string entityId(ModelModule::InstanceId instance);
    // Of `instances`, the ones with an id that is the same on every run (a script's or the editor's copy, not one C++
    // made), in the same order: what a lightmap kept with the level can name (task 87).
    std::vector<ModelModule::InstanceId> stableCopies(const std::vector<ModelModule::InstanceId>& instances) const;
    // Lightmaps kept with the level (task 87, lightmaps/*.lightmap.json, written by the editor's Bake lightmap): reads the
    // ones for the open scene ("" = the game's own world) and draws their copies with them once all of them stand; the
    // copies drawn for the scene before go back to live light. Runs by itself when the scene changes; the editor calls
    // it after a bake or a clear.
    void loadSceneLightmaps();
    // The same for a light by its slot.
    std::string lightEntityId(int slot);
    // What an id stands for now.
    struct EntityRef {
        // What the id stands for: nothing (it is gone), a model copy, or a light.
        enum class Kind : uint8_t { None, Model, Light } kind = Kind::None;
        ModelModule::InstanceId instance = 0; // Model
        int slot = -1;                        // Light
        std::string key;                      // "level.lua#3", "editor#2", "" when none
        std::string source;                   // the script that placed it, or "editor"
        std::string id;                       // the text form, as given
        bool stable = false;                  // false: random for this run
    };
    // The thing with this id now (kind None when nothing has it).
    EntityRef findEntity(const std::string& id);
    // The project's own id (.khy/project.json; made on first use when the folder can be written).
    Uuid projectId();
    // The project's assets and their ids (khy/AssetIds.h), scanned on first use.
    AssetRegistry& assetIds();
    // The same for light.point lights, by slot.
    std::string lightKey(int slot) const;
    int lightSlot(const std::string& key) const; // -1: none now
    // The group a script light is filed under in the editor's Scene tree, beside models (19 Dec: a lamp and its lights move,
    // hide, lock and delete as one group): the editor's (Put in group, editor_placed.json "groups" under its key), else
    // light.point's own group="...". "" for none.
    std::string lightGroup(int slot) const;
    // Sets the editor's edit for the light placed under `key`.
    void setLightOverride(const std::string& key, const LightOverride& o) { m_placed.lights[key] = o; }
    // The editor's group for a model a script placed ("" takes it out), applied when the script places it.
    void setPlacedGroup(const std::string& key, const std::string& group) {
        if (group.empty()) m_placed.groups.erase(key);
        else m_placed.groups[key] = group;
    }
    // The editor's name for a model a script placed ("" takes it off), applied when the script places it.
    void setPlacedName(const std::string& key, const std::string& name) {
        if (name.empty()) m_placed.names.erase(key);
        else m_placed.names[key] = name;
    }
    // A model's own icon and colour in the editor (EditorOverrides::icons; both "" takes it off).
    void setPlacedIcon(const std::string& key, const EditorOverrides::ItemIcon& icon) {
        if (icon.icon.empty() && icon.colour.empty()) m_placed.icons.erase(key);
        else m_placed.icons[key] = icon;
    }
    // That icon and colour (null: it has none of its own, it shows its kind's).
    const EditorOverrides::ItemIcon* placedIcon(const std::string& key) const {
        const auto it = m_placed.icons.find(key);
        return it == m_placed.icons.end() ? nullptr : &it->second;
    }
    // A group renamed (or moved: "Trees" -> "Park/Trees"): every saved model in it or under it, and its info.
    void renamePlacedGroup(const std::string& from, const std::string& to) {
        auto moved = [&](const std::string& g) -> std::string {
            if (g == from) return to;
            if (g.size() > from.size() && g.compare(0, from.size(), from) == 0 && g[from.size()] == '/') return to + g.substr(from.size());
            return {};
        };
        for (auto& [key, g] : m_placed.groups)
            if (std::string n = moved(g); !n.empty()) g = n;
        std::map<std::string, EditorOverrides::GroupInfo> info;
        for (auto& [path, gi] : m_placed.groupInfo) {
            const std::string n = moved(path);
            info[n.empty() ? path : n] = gi;
        }
        m_placed.groupInfo = std::move(info);
    }
    // The editor's groups (their id, icon and script), by path.
    std::map<std::string, EditorOverrides::GroupInfo>& placedGroupInfo() { return m_placed.groupInfo; }
    // The game's packs (ENG-G14): their scripts run with the game's, a
    // pack's script replacing the game's of the same name. After a change
    // to mods().list, applyMods() saves it and loads and unloads scripts.
    Mods& mods() { return m_mods; }
    // tune.*: the game settings scripts declare (khy/TuneScript.h), which the Inspector edits; null before init.
    ScriptTune* tuning() { return m_tune.get(); }
    // editor.panel: the editor panels the game's scripts declared (khy/EditorPanels.h, G497).
    ScriptPanels& scriptPanels() { return m_scriptPanels; }
    // data.*: the game's data files (khy/GameData.h), which the editor's Data panel edits; null before init.
    GameData* gameData() { return m_gameData.get(); }
    // The game's kinds of vehicle from data/vehicles.json (G942, khy/VehicleKinds.h; vehicle.kinds and vehicle.spawnKind),
    // read again whenever the file changed on disk since the last ask. Empty without the file.
    const VehicleKinds& vehicleKinds();
    // Saves mods().list and loads and unloads scripts to match; false and `error` when it can't.
    [[nodiscard]] bool applyMods(std::string* error = nullptr);
    // The game's own folder: the one holding scriptsDir() (games/<game>
    // while you develop, games/<game> next to the executable when shipped).
    // Its models/ folder joins the asset catalog and its assets/scenes/ folder is
    // searched first by scene.list and scene.load.
    std::string gameFolder() const;
    void loadMaterialLooks(); // and prop_materials.json, materials.json, model_materials.json
    // The open project's folder, where the editor's saves and the project registry (.khy/) go: KHY_PROJECT_DIR when the
    // launcher or the editor opened a project, else gameFolder(). A compiled game (the Showcase) runs its scripts from
    // the build's runtime/scripts copy, but what the editor saves belongs in the project (R7 isolation).
    std::string projectFolder() const;
    // True when a copy in the scene (not `except`'s own) belongs to a prefab with a Follow camera: the editor adds one to a new player only when none does (G102).
    bool sceneHasFollowCamera(const std::string& except) const;
    // The scripts folder the editor's edit files (editor_placed.json, editor_anim.json, ...) are read from and saved to:
    // the project's own when the scripts run from a copy outside it, else scriptsDir().
    std::filesystem::path editsDir() const;
    // The Procedural animation page's saved settings (G351 EP-6): editsDir()/editor_procedural.json, the keys of
    // CharacterIk::settingFields(). Every body (CharacterIk) gets them once it is made, after the game's own code set it
    // up; read again when the file changes (developer builds).
    std::filesystem::path proceduralSettingsFile() const;
    // Gives every body the saved settings again (the page's "Back to saved").
    void reapplyProceduralSettings() { m_ikGiven.clear(); }
    // Where scene.load looks, in order: <game folder>/scenes, then the shared
    // assets/scenes/ folder (KHY_SCENES_DIR). Only folders that exist.
    std::vector<std::string> sceneFolders() const;
    // A file the game asks for by its path in the game's folder
    // ("models/axe.glb", "sounds/hit.wav", "scripts/hud.rml"): the highest
    // mounted pack's copy if one has it (ENG-G14), else `own` (the game's).
    std::filesystem::path gameFile(const std::string& dataPath, const std::filesystem::path& own) const;
    // For a document's files (UiModule::setPathResolver): a path in the game's
    // folder that a pack replaces, or one in a pack's folder that the pack
    // doesn't have (its rcss or images left to the game) -> the file to read.
    std::string uiFile(const std::string& path) const;
    // Loads every script file again (the live reload).
    void reloadAll();
    // A game's rounds (khy.restart, khy.restarts, khy.keep; once Chaos Buddies' own cb.restart, cb.match, cb.setup, now
    // every game's). A game's data files are data.load's (KD's engine data.*).
    // A new round: every script loads again at the start of the next frame, so all they made is made anew.
    void requestRestart() { m_restartWanted = true; }
    // How many restarts so far: 0 in the first round.
    int restarts() const { return m_restarts; }
    // A plain table kept across restarts (a round's setup: a map seed, a team count), as JSON text; "" before any.
    void keep(std::string json) { m_kept = std::move(json); }
    // What keep() was given, "" before any.
    const std::string& kept() const { return m_kept; }
    /// Reads the scene file (editor_placed.json) and things.json again if they changed on disk, now: things the file lost go away and things it has again appear. The editor calls it after History put a file back, because a paused game does not poll.
    void syncDataFiles() { reloadChangedData(); }
    // The scripts that show this RML file (ui.load), run again so their pages are made anew from it: the Code view
    // saves a page and the game shows the change (task 222). How many scripts ran again.
    int reloadScriptsShowing(const std::string& rmlFile);
    // The page and style sheet files the game shows, polled (developer builds, twice a second): a page saved by any tool runs the scripts
    // that show it again, a style sheet saved makes every page read its styles again, with no restart (task 74).
    void watchPages();
    // What the editor's Scripts view shows of each script file (docs/EDITOR.md
    // "Scripts and events"): whether it loaded, and what it made that is still there.
    struct ScriptSummary {
        std::string path;
        bool ok = false;     // ran without an error the last time it loaded
        size_t models = 0, lights = 0, bodies = 0, sounds = 0, emitters = 0;
        double cpuMs = 0.0;  // per frame, smoothed
    };
    // A summary of every script.
    std::vector<ScriptSummary> scriptSummaries() const;
    // The script that started a sound (audio.play) or an effect (fx.start); "" for none.
    std::string soundOwner(uint32_t voice) const;
    // The script that started an effect (fx.start); "" for none.
    std::string emitterOwner(uint32_t emitter) const { return m_fx.ownerOf(emitter); }
    // The scripts' own effect library (fx.*), null until a script used one.
    const ParticleLibrary* effectLibrary() const { return m_fxLibrary.get(); }

    int maxContactsPerFrame = 32;
    size_t maxCharactersPerScript = 64; // character.spawn
    size_t maxBodiesPerScript = 2000; // budget: a spawn loop can't take down the game
    size_t maxModelsPerScript = 2000;
    static constexpr size_t kMaxModelLimit = 50000; // the most models.limit allows one script
    size_t maxJointsPerScript = 2000;
    size_t maxBreakablesPerScript = 64; // FEMFX bodies are expensive (docs/OPTIMIZATION.md)
    size_t maxDocumentsPerScript = 16;
    size_t maxScenesPerScript = 64; // loaded at once, counting loads in flight: a streamed world holds a ring of cells
    // scene.loadAsync (ENG-F64): loads in flight per script, the worker threads they run on, and when a finished one is
    // handed over. With deterministicLoads (on under KHY_FIXED_DT, as for replays and bot duels) a load is handed over
    // exactly sceneLoadFrames frames after it was asked for, the main thread waiting for the worker if it must, so the
    // world changes on the same frame in every run; otherwise as soon as it is ready, one per frame.
    size_t maxSceneLoadsPerScript = 8;
    int sceneLoadThreads = 2;
    bool deterministicLoads = false;
    int sceneLoadFrames = 2;
    // How many scene loads are running.
    size_t sceneLoadsInFlight() const { return m_sceneLoads.size(); }
    size_t maxSoundsPerScript = 64; // playing at once (the mixer has 32 voices; the quietest give way)
    size_t maxNavObstaclesPerScript = 256;

    // Where store.* keeps what scripts save (docs/STORAGE.md urls), opened
    // on first use; KHY_SCRIPT_STORE overrides it. Set before init.
    std::string storeUrl = "sqlite:save/scripts.db";
    // Whose collection it is ("lua.<game>"); "" = the NetModule's game id,
    // or "game" without one.
    std::string storeGame;
    // Or: a store someone else owns (a server's), used instead of storeUrl.
    void useStore(storage::Store* shared) { m_sharedStore = shared; }
    // The scripts' saved-data store (store.*); null until it is made.
    ScriptStore* scriptStore() { return m_store.get(); }
    // terrain.*: the terrain a script made (khy/ScriptTerrain.h, docs/TERRAIN.md).
    ScriptTerrain* terrain() { return m_terrain.get(); }
    // world.*: the streamed world a script made (khy/ScriptWorld.h); the editor's World panel draws and steers it.
    ScriptWorld* world() { return &m_world; }
    // twod.*: the tilemaps, sprites, lights and bodies the scripts made (khy/ScriptTwoD.h); the 2D editor paints on them.
    ScriptTwoD* twod() { return m_twod.get(); }
    // The timelines the scripts made (timeline.create / load), for the editor's Timeline panel.
    ScriptTimeline* timelines() { return &m_timeline; }
    // The process diagrams the scripts run (process.*, khy/ScriptProcess.h).
    ScriptProcess& processes() { return m_process; }
    // The trigger areas (zone.* and the editor's Zones panel).
    ScriptZones& zones() { return m_zones; }
    // The wires between things (wire.*, docs/WIRES.md; the editor's Wires panel).
    ScriptWires& wires() { return m_wires; }
    ScriptParts& things() { return m_things; } // thing.* (khy/ScriptParts.h, docs/PARTS.md)
    // Where things are for the trigger areas this frame (kinds "player", "body", "agent"); also what the Zones panel shows.
    void collectZoneSubjects(std::vector<ZoneSubject>& out);
    // The behaviour trees the scripts made (bt.create), for the editor's Behaviour panel.
    ScriptBehavior* behaviors() { return &m_behavior; }
    // voxel.*: the voxel worlds scripts made (khy/ScriptVoxels.h, docs/VOXELS.md).
    ScriptVoxels* voxels() { return m_voxels.get(); }
    // The navmesh nav.build made (null before it), for a game's own C++ (an AiWorld).
    ai::NavMesh* navMesh() { return m_nav.get(); }
    // ai.*'s creatures (docs/SCRIPTING.md "Creatures"): a game's C++ adds its
    // player here as an actor (AiWorld::addActor / setTransform) so they see it.
    ai::AiWorld& aiWorld() { return *m_ai; }
    // clock.*: the time of day (khy/ScriptClock.h, docs/MOODS.md "Time of day").
    ScriptClock* clock() { return m_clock.get(); }
    // weather.* (khy/ScriptWeather.h): quiet until a script, or the editor, starts it.
    ScriptWeather& weather() { return m_weather; }
    // wfc.* (khy/ScriptWfc.h): Wave Function Collapse, and the problems scripts solved (the editor's view).
    ScriptWfc& wfc() { return m_wfc; }
    // gen.* (khy/ScriptGen.h): the world generators, and the runs scripts made (the World Blueprint view).
    ScriptGen& gen() { return m_gen; }
    // combat.* (khy/ScriptCombat.h): melee fighters, weapons and combos (docs/COMBAT.md).
    ScriptCombat& combat() { return m_combat; }
    // ragdoll.* (khy/ScriptRagdoll.h): powered ragdolls that take hits and get up (task 196).
    ScriptRagdoll& ragdolls() { return m_ragdolls; }

    // Whether a script file runs on this machine right now (realms above).
    static bool runsHere(const std::string& path, bool authority);
    // khy.option(name): the text of KHY_OPTION_<NAME> (developer builds) or nil, so a
    // test or comparison run can steer a game's scripts (docs/TEST_HARNESS.md).
    static void bindOptions(ScriptVM& vm);
    void bindGameData(ScriptVM& vm); // khy.restart, khy.restarts, khy.keep
    // profile.* (ScriptProfile.cpp): needs no module, so tests bind it on a bare VM.
    static void bindProfile(ScriptVM& vm);

    // button.*: buttons in the world (khy/WorldButtons.h). Where the
    // player's feet are, for "in reach" (the game sets it; without one, the
    // camera's target: the character a third-person camera follows).
    void setPlayerFeet(std::function<glm::vec3()> feet) { m_playerFeet = std::move(feet); }
    // The button in reach now (0: none). A game that also reads interact
    // for its own use (a push) leaves the press to the button then.
    int buttonInReach() const { return m_buttonFocus; }
    // The buttons in the world the player presses with interact (khy/WorldButtons.h).
    const WorldButtons& worldButtons() const { return m_worldButtons; }
    // sign.*: signs in the world (khy/WorldSigns.h), drawn over the picture.
    const WorldSigns& worldSigns() const { return m_signs; }
    // breakable.*'s rigid breakables (Jolt), null until a script made one
    // or without Jolt: a game's guns break them (khy/BulletDamage.h).
    ScriptBreakables* rigidBreakables() { return m_rigidBreakables.get(); }
    // A breakable moved into the scene (G906): the wreck file (game-relative) put back now, asleep, and kept by Save
    // (editor_placed.json "sceneWrecks") to be put back at every start. The new breakables' ids; empty with `why`.
    // `original` is the key of the script's breakable it stands for: while that one is still known (deleted by its key,
    // never taken out of the list), hook "BreakableHandover"(from, to, key) runs with {its id} and the new ids, so a game
    // that follows its breakables by id (KD's jobs) follows the scene's copy instead.
    std::vector<uint32_t> addSceneWreck(const std::string& file, const std::string& original, std::string* why = nullptr);
    // Takes those breakables away again and forgets the file (undo); the hook runs back: from the copy's ids to {the original}.
    void removeSceneWreck(const std::string& file);
    // The game's joint types (khy/JointLibrary.h): the standard seven plus <game>/joints.json, loaded when the scripts
    // start; breakable.joint* and the editor's Level > Joint types read and change this one list.
    JointLibrary& jointTypes() { return m_jointTypes; }
    // impact.hit in split screen (docs/IMPACT.md): player `player`'s (1..4) speed now, 1 or a hit-stop's speed. A game's
    // player code multiplies its animation and movement dt by it, so only the hitter and the one hit stop for a moment.
    float impactSpeed(int player) const { return m_impactViews.speed(player - 1); }
    // impact.*'s kinds of hit and scales (the same as impact.define / impact.scale), for the editor's Hit feel section.
    ImpactFeedback& impactFeedback() { return m_impact; }

    // Called by the UI click listener; runs at the next update.
    void queueClick(int document, const std::string& elementId);
    // A drag-and-drop finished on `target` (ui.onDrop, ENG-F43).
    void queueDrop(int document, const std::string& target, const std::string& dragged);

private:
    // A running script file: its path, when it was last written, and whether it loaded without an error.
    struct ScriptFile { std::string path; std::filesystem::file_time_type mtime; bool ok = false; };
    // netId: its NetModule spawn id when replicated (0 = local only).
    // shape: script_net::BodySpawn::Shape (box, sphere, capsule, hull); half: a box's half size, a ball's or capsule's
    // radius in x; halfHeight: a capsule's straight half; tris: a hull's triangles in body space (every 3 one face).
    // fadeGroup: physics.box's fadeGroup (0 none): met by the camera fade, the whole group fades; fade: how far it is
    // faded now (0 solid .. 1 as the camera fade says), eased by Lighting::seeThroughEase; fadeWhole: the same for all of
    // it, past you too (its group is one of Lighting::seeThroughGroups).
    struct Body { uint32_t id; std::string source; uint8_t shape; glm::vec3 half; glm::vec3 color; uint16_t netId = 0; std::vector<uint8_t> netDesc{}; uint16_t group = 0; uint32_t fadeGroup = 0; float fade = 0.0f; float fadeWhole = 0.0f;
                  uint8_t look = 0; float cloudy = 0.0f; float halfHeight = 0.0f; std::vector<glm::vec3> tris{};
                  int line = 0; float density = 0.0f; };  // line: the script line that made it (G40) // look: script_net::BodySpawn::Look
    // key: the script file and its how-manyth models.spawn ("level.lua#3"): the editor's stable id (khy/EditorEdits.h).
    struct ModelInstance { ModelModule::InstanceId id; std::string source; std::string key; };
    struct Joint { uint32_t id; std::string source; }; // physics.joint (RigidWorld::JointId)
    // character.spawn (RigidWorld::CharacterId). character.limbs: the model whose pose gives it limb wraps while it
    // stands (0: none), when it counts as standing, and whether its own input asks it to move (character.move).
    struct Walker {
        uint32_t id;
        std::string source;
        uint32_t limbsOf = 0;
        StandShape stand{};
        bool asks = false;
    };
    // A breakable.* object (FEMFX): its handle, the script that made it, whether it broke, and its multiplayer id and spawn data.
    struct Breakable { uint32_t handle; std::string source; bool broken = false; uint16_t netId = 0; uint16_t netKind = 0; std::vector<uint8_t> netDesc{}; };
    // A ui.load document: its id for the script, the document, and the script that loaded it; ui.scale's size for the
    // whole page, whether it also follows the player's Menu and HUD size, and the factor the page has now.
    struct Document {
        int id;
        ui::Document doc;
        std::string source;
        float scale = 1.0f;
        bool playerScale = false;
        float applied = 1.0f;
    };
    // A vehicle.spawn vehicle: its id for the script, the script, the physics vehicle, the models drawn for it and where a
    // rider's hips go (body space).
    struct ScriptVehicle {
        int id = 0;
        // Drawn between its last two physics ticks (CB 16 Dec, "the truck stutters back and forth when accelerating"):
        // it was drawn where the last tick left it, so on a screen faster than the 60 Hz tick it stood still for a frame
        // and jumped the next (characters already were: RigidWorld::characterDrawPosition). vehicleDrawn() keeps these.
        mutable glm::mat4 tickFrom{1.0f}, tickTo{1.0f};
        mutable bool tickSeen = false;
        std::string source;
        uint32_t vehicle = 0;
        ModelModule::InstanceId body = 0;
        std::vector<ModelModule::InstanceId> wheels;
        glm::vec3 seat{0.0f};
        // vehicle.spawn(instance): the placed model it was made from, hidden while the vehicle lives; moving it (the
        // editor's gizmo) moves the vehicle there.
        ModelModule::InstanceId from = 0;
        glm::mat4 fromAt{1.0f};
        std::string asset; // the interactions.json key of a vehicle spawned from a model's name
        std::string kind;  // vehicle.spawnKind: its kind in data/vehicles.json ("" for vehicle.spawn's own)
        std::vector<interact::Shape> guesses; // khy::vehicleRiderShapes of its model
        bool towed = false;   // a trailer (khy::VehicleDesc::towed): vehicle.drive only brakes it
        int towedBy = 0;      // vehicle.hitch: the vehicle pulling it (0: none)
        uint32_t hitch = 0;   // that hitch's RigidWorld::JointId
        glm::vec3 hitchAt{0.0f}, hitchTrailerAt{0.0f}; // its two points, each in its own vehicle's space
        // vehicle.drag: an anchor (kinematic, touches nothing) its drag point is held to by a soft spring, moved to
        // where the hands are each call (0: not dragged)
        uint32_t dragBody = 0, dragJoint = 0;
        int strappedTo = 0;   // vehicle.strap: the vehicle it is strapped onto (a mini loader on a trailer's deck, G443; 0: none)
        uint32_t strap = 0;   // that strap's RigidWorld::JointId (a fixed joint)
        // vehicle.spawn bedColor: its load bed's sides drawn (a model without them, a flat trailer made a debris loader):
        // the walls down over the deck's edge (bedSkirt), a rim along their tops and a post at each corner (bedRim's
        // colour); body space boxes, each with its colour.
        struct ShownBox {
            glm::vec3 center{0.0f}, halfExtents{0.0f}, color{0.5f};
            bool gate = false; // the tailgate's: folds down with the ramp
            bool tray = false; // on a tipper's tray: turns up with it (vehicle.tip)
        };
        std::vector<ShownBox> shownWalls;
        // vehicle.spawn ramp (G490, Kees 8 Dec 19:31 "always give it a ramp"; G672 any vehicle with a deck or bed, not only
        // trailers): a board stowed under the deck that slides out backwards and tips down to the ground while the
        // tailgate folds onto it (vehicle.ramp). Body space; 0 long: none. Out, it is a still body (a barrow or a car drives up it); the chassis loses its tailgate box meanwhile.
        struct Ramp {
            float length = 0.0f, width = 0.0f, thick = 0.05f, time = 1.5f;
            glm::vec3 color{0.45f};
            float rearZ = 0.0f, deckY = 0.0f, stowY = 0.0f, groundY = 0.0f; // the deck's back edge, its top, under it, the ground
            float t = 0.0f;                                                  // 0 stowed .. 1 down on the ground
            bool out = false;                                                // where it is going
            bool held = false;                                               // standing on its brakes (ramp out, unhitched)
            uint32_t body = 0;                                               // the still body while it is down
            glm::vec3 downAt{0.0f};                                          // where the vehicle stood when it went down
            // At `t`, in body space: the board's middle and turn (box half (width/2, thick/2, length/2)) and the
            // tailgate's fold about the deck's back edge
            glm::mat4 board(float at) const;
            glm::mat4 gate(float at) const;
        } ramp;
        // vehicle.spawn tray (G305, a tipper): its bed's floor and walls turn up about the bed's back edge (vehicle.tip),
        // the model's tray parts drawn with them. 0 tilt: none.
        struct Tray {
            float tilt = 0.0f;                  // degrees up when tipped
            float speed = 8.0f;                 // degrees a second
            float force = 0.0f;                 // kept for the game (vehicle.state); the turn is set, any load goes up
            float angle = 0.0f;                 // now
            bool up = false;                    // where it is going
            VehicleTray parts;                  // the boxes that turn and the hinge (khy/VehicleModel.h)
            ModelModule::InstanceId mesh = 0;   // the model's parts named tray, drawn turned (0: none found)
        } tray;
        float scale = 1.0f;                  // vehicle.spawn scale: its model drawn this size, its parts' places and sizes too
        // Its body as the engine took it apart (khy::VehicleModelParts, model space after any turn to face +Z) and that
        // turn (degrees about up: +90 its model's +X end to the front, -90 its -X end, 0 none). vehicle.state bodyMin,
        // bodyMax, turned: a game drawing its own parts on it (KD G305's dump tray) fits them in this frame.
        glm::vec3 bodyMin{0.0f}, bodyMax{0.0f};
        float turned = 0.0f;
        std::vector<VehicleDesc::Box> boxes; // its chassis as made; the tailgate's box is left out while the ramp is out
        int gateBox = -1;
        VehicleDamage damage; // vehicle.damage (G438): off until a script turns it on
        std::vector<std::vector<glm::vec3>> dented; // its body's vertices with the dents pressed in (model space), per mesh part
        int dentsApplied = 0;                       // of damage.hits, how many are in `dented` (or `metal`)
        // Task 200: its body cut finer where it was dented and the dents pressed in like metal (khy/VehicleFlex.h);
        // KHY_VEHICLE_METAL=0 dents its own vertices as before (`dented`).
        std::shared_ptr<DentedBody> metal;
        // Task 200 step 2: its shell on a cage that bends like sheet metal, its doors and bumpers bent loose and torn off
        // (khy/VehicleWreck.h). vehicle.damage(id, {cage, parts, solver}); made at its first hit. KHY_VEHICLE_WRECK=1 turns
        // it on for every vehicle with damage on (=springs / =femfx picks the cage's solver), =0 off for all.
        std::shared_ptr<VehicleWreck> wreck;
        bool wreckCage = false, wreckParts = false; // asked for by vehicle.damage
        std::string wreckSolver;                    // "femfx", "springs" or "" (FEMFX when the build has it)
        float bedLength = 0.0f;                     // vehicle.spawn bed (m): no door is looked for along it
        // Task 200: each wheel's tyre as drawn, squashed under its load (KHY_TYRE_FLEX=0 off, a number scales it).
        struct TyreDrawn {
            WheelShape shape;                            // the wheel model's measure (model units)
            bool measured = false;
            float squash = 0.0f;                         // model units it is drawn squashed (0: as made)
            glm::vec3 down{ 0.0f };                      // the way to the road then (wheel model space)
            std::vector<std::vector<glm::vec3>> positions; // the squashed vertices, per mesh part
        };
        std::vector<TyreDrawn> tyres;
    };
    std::vector<ScriptVehicle> m_scriptVehicles;
    VehicleKinds m_vehicleKinds;                          // data/vehicles.json as last read (vehicleKinds())
    std::filesystem::path m_vehicleKindsFile;             // the file it came from ("" none)
    std::filesystem::file_time_type m_vehicleKindsTime{}; // when that file was written
    /// One hit that cost a vehicle health (vehicle.hits).
    struct VehicleHit { int id; float speed, hurt; glm::vec3 point; };
    std::vector<VehicleHit> m_vehicleHits; // vehicle.hits(): the hits that cost health this frame (G438)
    int m_nextScriptVehicle = 1;
    std::vector<int> m_vehiclesWoke; // vehicle.woke(): the parked ones that woke this frame (script ids, G451)
    const ScriptVehicle* scriptVehicle(int id) const;
    // Where a vehicle's body is drawn this frame: between its last two physics ticks by the frame's fixed alpha
    // (KHY_VEHICLE_LERP=0: at the last tick, as before 16 Dec). The rider's seat and the wheels use it too.
    glm::mat4 vehicleDrawn(const ScriptVehicle& v) const;
    glm::vec3 vehicleHitchPoint(const ScriptVehicle& v); // its "hitch" shape, else the guess (model space)
    // Gives a page its ui.scale factor (only when it changed).
    void applyDocumentScale(Document& d) const;
    // A ui.onClick (or ui.onDrop, element "drop:<id>") handler: the document, the element, the Lua function's ref, and its script.
    struct ClickHandler { int document; std::string element; int ref; std::string source; };
    // A scene.load scene: its id, what it put in the world, its script, and where the player starts (position and yaw).
    struct Scene { int id; LoadedScene loaded; std::string source; glm::vec3 spawn; float spawnYaw; };

    // Registers every Lua library (khy.log and the rest, then each bind* below) on a new VM.
    void bindAll();
    // models.*: load, spawn, move and animate models (ScriptBindings.cpp).
    void bindModels();
    void bindAnim();       // anim.* (ScriptAnim.cpp)
    void fireAnimHooks();  // AnimEvent hooks from anim.* players
    // breakable.* on FEMFX: fracturing bodies from material presets (ScriptBindings.cpp).
    void bindBreakables();
    void bindCharge(); // charge.* (khy/ChargedStrike.h): a hold-to-charge strike's numbers
    // ui.*: load documents, set text, click and drop handlers (ScriptBindings.cpp).
    void bindUi();
    // scene.*: list, load and unload scene files (ScriptBindings.cpp).
    void bindScenes();
    void bindIds();        // scene.byId, asset.byId and friends (ScriptIds.cpp)
    // net.*: messages, net.call / net.handle and net.table between host and clients (ScriptBindings.cpp).
    void bindNet();
    // store.*: the game's saved key/value data, local or on the shared store (ScriptModule.cpp).
    void bindStore();
    void bindAudio(); // audio.sound/play/music/bus/duck (ScriptBindings.cpp)
    void bindNav(); // nav.* pathfinding (ScriptBindings.cpp)
    void bindCreatures();  // ai.* over script-spawned models (ScriptBindings.cpp)
    void bindCrowd();      // crowd.* DetourCrowd agents (ScriptBindings.cpp)
    void bindWindow();     // window.* monitors (ScriptBindings.cpp)
    // Moves the crowd agents on and puts their models where they walk, playing their walk or idle clip.
    void stepCrowd(float dt);
    void stepCreatures(float dt); // moves them, plays their clips, runs the ai hooks
    // A model copy is gone: its crowd agent walks on without it, and its ai entry, clips and facing are dropped.
    void forgetCreature(uint32_t instance);
    void bindCamera(); // ScriptCamera.cpp
    void bindImpact(); // impact.*: ScriptImpact.cpp
    // impact.*: the one-view hit-stop (real seconds left, the speed during it and the one to go back to), each view's
    // hit-stop, speed lines and shake (split screen), and the speed lines' pages (one per view).
    void updateImpact(float dt);
    void shakeViews(float dt); // the split-screen views' shakes, after gameplay filled Application::views()
    ImpactFeedback m_impact;
    JointLibrary m_jointTypes;
    float m_hitStopLeft = 0.0f, m_hitStopSpeed = 1.0f, m_hitStopRestore = 1.0f;
    ImpactViews m_impactViews;
    std::array<CameraDirector, ImpactViews::kMax> m_viewShake;
    std::array<ui::Document, ImpactViews::kMax> m_linesDocs;
    std::array<bool, ImpactViews::kMax> m_linesShown{};
    void bindNesting(); // models.parent/children/child/setParent, camera.use/using (ScriptNesting.cpp)
    void bindLocale();  // ScriptLocale.cpp: loc.*, subtitles.*, accessibility.*
    void bindSettings(); // ScriptSettings.cpp: settings.*, the shared Settings menu
    // Multiplayer copies of what sv_ scripts spawn (ScriptReplication.cpp).
    void bindReplication();
    void syncNetRole();                    // hosting / joining / leaving changed what's replicated
    bool replicates(const std::string& source) const; // an sv_ script's, while hosting
    void replicate(Body& b);               // host: tell the clients (no-op otherwise)
    // A body's colour, size or radius changed (physics.setColor, setSize, setRadius): its description follows, and a host tells the other players.
    void bodyLookChanged(Body& b);
#if KHY_ENABLE_JOLT
    // What the scene draws for a script body: its shape, size and look from the description (ScriptModule.cpp).
    static Body drawnBody(uint32_t id, const std::string& source, const script_net::BodySpawn& s);
#endif
    // The same for a breakable (host: tell the clients).
    void replicate(Breakable& b);
    void unreplicate(uint16_t netId);      // it's gone (host: everywhere)
    void bindRigidReplication();   // breakable.box on Jolt: sv_ boxes go to every player
    // Stops sending the Jolt breakables to other players.
    void unbindRigidReplication();
    void onNetSpawn(uint16_t id, uint16_t kind, const std::vector<uint8_t>& desc); // client: build the host's object
    // Client: the host's object `id` is gone: remove the copy made for it.
    void onNetDespawn(uint16_t id);
    void releaseScript(const std::string& source); // everything `source` made
    // Releases what every script made (each source in turn).
    void releaseAll();
    // Calls the Break hook once for each breakable that has split into pieces since the last frame.
    void checkBreaks();
    // Runs the click and drop handlers for the UI events heard since the last frame.
    void dispatchClicks();
    // Updates net.call, then runs the NetMessage hook for each message that came in.
    void dispatchNet();
    bool runCallAtomically(const std::function<bool()>& run); // ScriptCalls::Link::atomically
    // Loads new scripts in the game's folder and packs, unloads deleted ones; with `reloadChanged` (developer builds) reloads changed ones.
    void scanFolder(bool reloadChanged);
    // The game's graphs/*.graph.json run as scripts named graph:<file> (ScriptGraphs.cpp, docs/NODES.md); reloaded when saved.
    void scanGraphs(bool reloadChanged);
    void bindBasicPlay(); // play.* over a world with a score, a line of text and sounds (ScriptPlay.cpp)
    // Writes `[script] text` to the console and the log (an ERROR: line keeps file:line first for the Problems panel).
    void log(const std::string& source, const std::string& text);
    // The ui document with this id, or null.
    Document* document(int id);

    Application* m_app = nullptr;
    // rules.*: the game's rules (khy/RulesScript.h). Before m_vm: the VM's
    // unload hook still reaches them while it goes.
    std::unique_ptr<ScriptRules> m_rules;
    std::unique_ptr<ScriptTune> m_tune; // tune.*: the game settings (khy/TuneScript.h)
    ScriptPanels m_scriptPanels;        // editor.panel (khy/EditorPanels.h)
    std::unique_ptr<GameData> m_gameData;         // data.*: the game's data/ files (khy/GameData.h)
    std::unique_ptr<ScriptGameData> m_dataScript; // data.* on the VM, the tables it handed out
    std::unique_ptr<ScriptVM> m_vm;
    std::unique_ptr<ScriptCalls> m_calls;   // net.call / net.handle (after m_vm: they go first)
    std::unique_ptr<ScriptTables> m_tables; // net.table / net.watch
    // Inside a net.call handler: the net.sends that wait for it to succeed.
    std::set<std::string> m_warnedActions; // actions input.pressed and friends already warned about
    bool m_inTick = false;                 // the Tick hook is running: input.pressed reads the presses since the last tick
    bool m_inCall = false;
    std::vector<std::vector<uint8_t>> m_heldSends;
    bool m_callsOnline = false; // a client connected, last we looked
    std::unique_ptr<ScriptStore> m_store;
    storage::Store* m_sharedStore = nullptr;
    bool m_restartWanted = false; // khy.restart: every script loads again next frame
    int m_restarts = 0;           // khy.restarts
    std::string m_kept;           // khy.keep: JSON text
    std::string m_dir;
    EditorOverrides m_placed;                       // editor_placed.json
    EditorOverrides m_noScene;                      // the things placed with no scene open, kept aside while a scene is open
    bool m_editorKeysNoScene = true;                // the editor-placed things in m_placed are the no-scene world's (none open, or just read)
    void takeOutRemovedBodies(); // and hides and moves: every saved edit of bodies and breakables
    std::map<uint32_t, std::string> m_bodyHome;          // a static body -> its key, taken before any move
    std::set<uint32_t> m_hiddenBodyIds;
    std::map<std::string, std::vector<uint32_t>> m_sceneWrecks; // addSceneWreck: file -> the breakables it put back
    // hook "BreakableHandover"(from, to, key): two lists of breakable ids and the original's key; nothing when either is empty.
    void handOverBreakables(const std::vector<uint32_t>& from, const std::vector<uint32_t>& to, const std::string& key, bool intoScene);
    // A breakable as the editor's Scene tree names it: "Breakable 47 (shed_furniture.lua)".
    std::string breakableName(uint32_t id) const;
    bool m_isolateOn = false;             // setIsolated
    std::set<uint32_t> m_isolateBodies;   // the script bodies still drawn while isolated
    std::map<std::string, std::vector<uint32_t>> m_takenOut; // removed-body key -> the bodies out of the world
    float m_takeOutIn = 0.0f;                                 // s until the next look for newly made ones
    // A placed thing held in a hand: by whom and where.
    struct Hold {
        ModelModule::InstanceId character = 0;
        std::string where;
    };
    std::map<ModelModule::InstanceId, Hold> m_holds;                       // holdIn: item -> who holds it, where
    mutable std::map<ModelModule::ModelId, std::shared_ptr<Equipment>> m_holdRigs; // the palms of each character model, measured once
    bool holdFrame(ModelModule::InstanceId character, ModelModule::InstanceId item, const std::string& where, int& bone,
                   glm::mat4& inBone, std::string* why);
    const Equipment* holdRig(ModelModule::ModelId model) const; // m_holdRigs, made the first time
    void updateHolds(); // every frame: placed "held" entries, then each hold on its bone with the grip as it is now
    std::optional<Uuid> m_projectId;                // entityId's namespace (ScriptIds.cpp)
    std::map<std::string, std::string> m_retiredIds; // removeEditorModel: key -> its UUID, given back when an undo adds it again
    std::map<ModelModule::InstanceId, Uuid> m_transientIds; // random ids of things with no key, for this run
    std::map<Uuid, ModelModule::InstanceId> m_transientBack;
    std::unique_ptr<AssetRegistry> m_assetIds;
    bool m_addedPlaced = false;                     // the editor's own models placed (first update)
    SceneFile m_sceneRest;        // the open scene's file without the things placed now: its spawn, lights, mood, graphs, and
                                  // the things that could not be placed (an asset not installed), so a save keeps them
    std::string m_pendingScene;   // scene.switch: opened between frames
    void runSceneSwitch();        // m_pendingScene, at the start of an update
    struct AsideScene {           // the open scene as it stood when a script switched away from it during Play
        EditorOverrides things, noScene; // its editor-placed things; the no-scene world's kept aside with it
        SceneFile rest;                  // m_sceneRest
        bool noSceneKeys = false;        // m_editorKeysNoScene
    };
    std::unique_ptr<AsideScene> m_asideScene;
    bool m_keepSceneAside = false; // Play began with unsaved changes: the first switch fills m_asideScene
    size_t takeOutEditorThings();  // every editor-placed thing goes, with what the editor kept for it
    size_t placeEditorThings(const EditorOverrides& from, const char* where); // and these come, under their own keys
    void tickLightmaps(float dt); // the open scene's kept lightmaps, drawn once their copies stand (ScriptIds.cpp)
    std::vector<LightmapRecord> m_lightmapsToLoad;     // the open scene's kept lightmaps not drawn yet
    std::vector<ModelModule::InstanceId> m_lightmapped; // the copies drawn with one of them now
    std::string m_lightmapScene;                        // the scene they were read for
    bool m_lightmapsRead = false;                       // read once at all
    double m_lightmapWait = 0.0, m_lightmapTry = 0.0;   // seconds waited for their copies; till the next look
    // Row 87 round 3: each kept lightmap's copies by key (its places), by picture: a game whose project id is not the
    // editor's (a phone build without .khy/project.json) finds them by key when their ids don't match.
    std::unordered_map<std::string, std::vector<std::string>> m_lightmapKeys;
    void sceneOpened(const SceneFile& file); // moves the player to the spawn point and runs the SceneChanged hook
    // Live reload of the data files (developer builds): the scene file (editor_placed.json) and things.json, by modification time.
    std::filesystem::file_time_type m_placedMtime{}, m_thingsMtime{};
    // Notes when the scene file and things.json were last written (so reloadChangedData sees later changes).
    void noteDataFiles();
    // Uses the scene file or things.json again when it changed on disk (by hand, a merge, another tool).
    void reloadChangedData();
    // Static checks (khy/UiCheck.h): a script naming an id its page lacks, a page binding to something the game does not publish.
    // Each finding is logged as "file:line: text", so it is a row in the Problems panel with its location.
    void checkScriptPages(const std::string& scriptPath);
    // The same for one page's text: each binding to a value the game does not publish is logged with its line.
    void checkPageBindings(const std::string& pagePath, const std::string& markup);
    std::map<std::string, std::filesystem::file_time_type> m_pageMtimes; // a shown page or style sheet (canonical path) and when it was last written
    std::map<std::string, std::filesystem::file_time_type> m_levelsRead; // blockout levels the scripts read, and when they were written
    uint64_t m_partWiresSeen = ~0ull;                // ScriptParts::changes() when the wire list of model things was made
    std::set<std::string> m_partWireNames;           // model things that are wire things now
    // Makes model things (with no zone) wire things, so show, hide and toggle set the part's visible; only when the things changed.
    void syncPartWires();
    std::map<std::string, int> m_spawnCount;        // models.spawn calls per script since it (re)loaded
    // G899 Move into Scene (ScriptEditorScenes.cpp): where models.spawn put each script model (its bake key's place), the
    // ones baked away into the scene, and the ones their script drives after spawning them.
    std::unordered_map<ModelModule::InstanceId, glm::vec3> m_spawnedAt;
    std::unordered_set<ModelModule::InstanceId> m_bakedAway;
    std::unordered_set<ModelModule::InstanceId> m_drivenModels;
    // Row 87 round 3: play time (paused frames not counted) since the scripts started, and each script model's at its spawn.
    double m_playClock = 0.0;
    std::unordered_map<ModelModule::InstanceId, double> m_spawnClock;
    std::string bakeKeyOf(const ModelInstance& m) const; // (the public one finds m first)
    std::map<std::string, size_t> m_modelLimit;     // models.limit per script (else maxModelsPerScript)
    std::map<std::string, int> m_lightCount;        // and light.point calls
    // A light the editor placed: its lighting slot, the script that owns it, and its editor key.
    // at: where its script put it (the bake key's place, before an editor edit); baked: moved into the scene, kept off;
    // driven: light.move or light.set changed it since.
    struct PlacedLight {
        int slot;
        std::string source, key;
        std::string group{}; // light.point's group="..." (the editor's Put in group, saved under key, wins)
        glm::vec3 at{ 0.0f };
        bool baked = false, driven = false;
    };
    std::vector<PlacedLight> m_placedLights;
    // light.flash: lights that fade out and go by themselves (an explosion, a muzzle).
    struct Flash { int slot; std::string source; float intensity, seconds, age = 0.0f; };
    std::vector<Flash> m_flashes;
    // Fades the light.flash lights and removes the ones that burnt out or whose script went.
    void updateFlashes(float dt);
    void updateWalkerLimbs(RigidWorld& world); // character.limbs: capsule or limb wraps per stander
    // Prefab copies and the lights, emitters, sounds and models their parts made (ScriptPrefabs.cpp).
    struct LivePart { int light = -1; uint64_t fx = 0; uint32_t voice = 0; ModelModule::InstanceId model = 0; };
    // A prefab copy in the world and the parts it made.
    struct LivePrefab {
        std::string name, source;
        ModelModule::InstanceId instance = 0;
        std::vector<LivePart> parts;
        glm::mat4 placedAt{ 0.0f }; // where the parts were last put (they move only when it moves)
        int depth = 0;               // 0: placed by a script or the editor; 1+: inside another prefab (a Prefab part)
        // Components (ScriptPrefabBodies.cpp).
        uint32_t body = 0xffffffffu;       // RigidWorld::BodyId, kNoBody: none
        glm::vec3 bodyScale{ 0.0f };       // the copy's scale the body was made for (made again when it changes)
        glm::mat4 bodyAt{ 0.0f };          // where the body was last put from the model (held still or kinematic)
        bool simulating = false;           // the body moves the model (dynamic, not held by the editor)
        bool heldKinematic = false;        // a dynamic body the editor holds still, kinematic for now
        bool bodyRides = false;            // a script moved its kinematic body, which moves the model (put back for the editor)
        glm::mat4 editAt{ 1.0f };          // where the editor had it when Play started: put back when the editor returns
        std::vector<int> inside;           // trigger: what is in its area now (character ids, then -1 - body id)
        bool entered = false;              // trigger: something came in this frame
        int hitsLeft = -1;                 // breakable: hits to go (-1: not counted yet)
        bool started = false;              // script: its start(copy) ran
        bool animReady = false, animFailed = false; // player control: the animation set up (G105), or nothing to animate
        float animSpeed = 0.0f;             // player control: the speed the walk mixer follows (eased)
        std::string animJump, animJumpStart; // player control: the clips of the jump pose (empty: none)
        float animGround = 0.0f;            // player control: seconds on the ground in a row
        bool animLoop = false;              // player control: the in-air loop is playing
        float animAir = 0.0f;               // player control: seconds off the ground (0: on it)
        std::shared_ptr<float> animArms;    // player control: how far the arms are lowered in the air (G108; read by its pose modifier)
        float playerYaw = 0.0f;            // player control: the way it faces (radians about +y)
        bool playerReady = false;          // player control: Play started for it (its yaw read, where it was kept)
        bool playerSlid = false;           // player control without a body: it moved the model (put back for the editor)
        bool spinning = false;             // the Spin component turned it while the game ran (put back for the editor)
        bool moving = false;               // Move between two points moved it while the game ran (put back for the editor)
        float moverTime = 0.0f;            // seconds it has been moving since Play started
        bool cameraFollowing = false;      // follow camera: it has the camera (eased from the next frame on)
        bool layersSet = false;            // physics.setLayer gave its body layers of its own (kept when it is made again)
        uint32_t layers = 1u, collidesWith = ~0u;
        bool collected = false;            // pickup: a player touched it while the game ran (hidden until the editor is back)
    };
    // Pickups and the score (Kind = Pickup, no code, lessons G64): a player copy or a character that touches a pickup
    // collects it; the score shows at the top of the game and a player's "Win at score" ends the level.
    void pickupsAndScore();
    int m_score = 0;
    bool m_scoreWon = false;
    bool m_pickupsLive = false;       // a pickup was seen while the game ran: the editor puts them back on return
    ui::Document m_scoreDoc;          // the score line (made the first time there is a pickup)
    std::vector<LivePrefab> m_livePrefabs;
    // Prefab parts (a prefab in a prefab) are made after the loop that asked for them, so m_livePrefabs never grows
    // under a loop's feet: the copy that owns the part, which part, and how deep it is.
    struct NestedPrefab {
        ModelModule::InstanceId owner = 0;
        size_t part = 0;
        std::string name, source;
        glm::mat4 at{ 1.0f };
        int depth = 1;
    };
    std::vector<NestedPrefab> m_nestedPrefabs;
    // Makes the queued prefabs inside prefabs (at most 8 deep: deeper is a prefab inside itself).
    void spawnNestedPrefabs();
    // Chase (no code, lessons G96): it walks towards its target while the game runs. `at` is its pose, put back for the editor like a player's.
    void chaseTarget(LivePrefab& live, const prefab::Prefab& p, glm::mat4& at, float dt);
    // Player control and the follow camera of one copy while the game runs (prefab components, no code).
    void playerAndCamera(LivePrefab& live, const prefab::Prefab& p, glm::mat4& at, float dt);
    // Player control on a rigged model (G105): idle, walk, jog and sprint blended by speed, a jump pose in the air; clips the model lacks
    // are taken from the Universal Animation Library mannequin (assets/animations/UAL1_Standard.fbx) by bone name.
    void animatePlayer(LivePrefab& live, const prefab::Prefab& p, float speed, bool grounded, bool jumped, float dt);
    // The clips of `source` made for `target`'s skeleton, matched by bone name, travel taken out; the number of bones matched (0: none).
    int borrowClips(ModelModule::ModelId target, ModelModule::ModelId source);
    Camera m_cameraBeforeFollow; // the camera when a follow camera took it: put back when the editor returns
    prefab::Library m_prefabLib;
    double m_prefabScan = 0.0; // seconds to the next look for changed prefab files
    // Makes the lights, effects, sounds and models of a prefab copy's parts, where the copy stands.
    void makePrefabParts(LivePrefab& live);
    void updatePrefabBodies(float dt);           // ScriptPrefabBodies.cpp
    void holdPrefabBodiesPaused(); // paused: copies get their bodies and the bodies follow their models (G924, frameStart)
    void dropPrefabBody(LivePrefab& live); // removes a copy's physics body
    void makePrefabBody(LivePrefab& live, const prefab::Prefab& p); // builds a copy's body from its prefab's components
    void bindPrefabComponents(); // the Lua side of prefab components (ScriptPrefabBodies.cpp)
    // A game that never sets its camera (a Blank project): the camera looks through a + Add Camera (its "view" part),
    // or else frames everything in the scene, so Play shows what was made (ScriptPrefabBodies.cpp).
    void autoFrameCamera();
    // A game with no light at all (mood "none", no lamps) that has 3D shapes from + Add or physics.box: a sun with
    // shadows stands in, so a cube on a plane is shaded and casts a shadow. It goes as soon as the game has a light.
    void autoSun();
    bool m_autoSunOn = false;
    Light m_autoSunLight{};
    glm::vec3 m_ambientBeforeSun{ 0.0f };
    bool m_autoCameraSet = false;
    Camera m_autoCamera{};
    int m_autoCameraWait = -1; // how many things it framed
    AutoCameraRange m_autoCameraRange; // the far plane it raised to frame a scene, given back when the game takes the camera
    bool m_editing = false;
    PlayRestore m_playRestore; // Shown of every model as Play began (G101)
    std::vector<std::string> m_layerNames;
    std::vector<std::pair<std::string, std::string>> m_layerPairsOff;
    std::vector<std::string> m_seeThroughLayers;
    bool m_layerNamesRead = false;
    // prefab.behaviour(name, {start, update, entered}): a prefab's script (its Script component), by prefab.
    struct PrefabBehaviour { std::string source; int start = 0, update = 0, entered = 0; bool fromComponent = false; }; // fromComponent: the file is the prefab's own Script component
    std::map<std::string, PrefabBehaviour> m_prefabBehaviours;
    uint32_t layerMaskField(lua_State* L, int table, const char* key, uint32_t fallback); // a table field as a layer mask: a name, a list of names or a number
    // A layer mask at a stack index (a name, a list of names or a number); an unknown name is an error.
    uint32_t layerMaskAt(lua_State* L, int index, const char* fn);
    // A prefab that lost its Script component: its start/update stop and its camera.hold is given back (G102).
    void dropPrefabBehaviourIfScriptGone(const std::string& prefabName);
    // A prefab whose Script was taken off and is back (Undo, a file restored): its script file runs again so its behaviour is registered again.
    void loadPrefabScriptIfRestored();
    std::set<std::string> m_scriptDropped; // prefabs whose behaviour was dropped because their Script part went
    // Removes those parts again (and their wire things).
    void dropPrefabParts(LivePrefab& live);
    void registerPrefabThings(LivePrefab& live);   // the copy and its parts as wire things (ScriptPrefabs.cpp)
    // Takes the copy and its parts off the wire bus.
    void unregisterPrefabThings(LivePrefab& live);
    // The wire name of a prefab copy: "<prefab>#<instance>".
    static std::string prefabThingName(const std::string& prefabName, ModelModule::InstanceId instance);
    // Moves prefab parts with their copies, and remakes copies whose prefab file changed (developer builds, twice a second).
    void updatePrefabs(float dt);
    void bindPrefabs(); // prefab.* (ScriptPrefabs.cpp)
    // Interactions (ScriptInteractions.cpp).
    interact::Table m_interactions;
    double m_interactScan = 0.0;
    std::string m_interactionsSaid; // the interactions.json fault last logged (each fault is logged once, as an error)
    std::unordered_map<uint32_t, std::string> m_assetKeys; // model id -> asset key (assetOfModel)
    // The asset key of a model file (its pack asset when the catalog has the same file), empty when none.
    std::string findAssetKey(const std::string& path);
    // Reads the interactions file again when it changed (developer builds, twice a second).
    void updateInteractions(float dt);
    // editor_procedural.json: read at the start and when it changes (developer builds), given to each new body (ScriptAnim.cpp).
    void updateProceduralSettings(float dt);
    std::string m_ikFileText;                       // the file as last read ("": none)
    std::filesystem::file_time_type m_ikFileTime{}; // its time then
    bool m_ikFileRead = false;
    double m_ikScan = 0.0;
    std::vector<const CharacterIk*> m_ikGiven; // the bodies that have it
    // "body" shapes (interact::ShapeKind::Body): one kinematic box per shape, per copy of an asset that has them,
    // kept where the copy stands. Looked over again when the table or the number of copies changes; a moved copy
    // moves its boxes. Few copies have bodies, so the frame cost is a matrix compare each.
    struct AssetBodies {
        uint32_t instance = 0;
        std::vector<uint32_t> bodies; // RigidWorld::BodyId, one per body shape in the entry's order
        std::vector<glm::mat4> local; // each shape's place in the model's space
        glm::mat4 at{ 0.0f };         // the copy's matrix the boxes were last put at
    };
    std::vector<AssetBodies> m_assetBodies;
    uint64_t m_assetBodiesGen = 0;
    size_t m_assetBodiesCopies = 0;
    // Keeps one kinematic box per "body" shape on each asset copy that has them, where the copy stands.
    void syncAssetBodies(bool paused = false); // paused: a moved copy's colliders are put there, not driven (no physics step)
    // Removes all those boxes.
    void dropAssetBodies();
    void bindInteractions(); // interact.* (ScriptInteractions.cpp)
    // A thing's own animations playing (interact.play, G157 D): per copy, which one and how far in. Each frame poses
    // the copy's parts (khy/ObjectPose.h, its vertices in model space); a one-shot keeps its last key until stopped.
    struct PlayingObject {
        std::string anim;
        float time = 0.0f;
        float speed = 1.0f;
        bool loop = false;
        bool done = false;
        std::vector<std::string> motors; // parts whose motor runs (interact.motor): a drill's bit spinning
        float motorTime = 0.0f;          // seconds the motors have run
        std::shared_ptr<vehicle::Rig> rig; // its vehicle rig while driven (interact.rig): sticks and arm joints
    };
    std::unordered_map<uint32_t, PlayingObject> m_playingObjects;
    // The copy's key now (its animation, if any, with its running motors) and the animation's pivot.
    interact::ObjectKey objectKey(ModelModule::InstanceId instance, glm::vec3* pivot = nullptr);
    // Plays the object animations one frame.
    void updateObjectAnims(float dt);
    void bindSlots();        // slots.* (ScriptSlots.cpp, G135)
    void bindVehicles();     // vehicle.* (ScriptVehicles.cpp)
    // Puts each vehicle's body and wheels where the physics has them.
    void updateVehicles(float dt = 0.0f); // dt > 0: the frame's update (damage reads the contacts once)
    void updateVehicleDamage(RigidBodyModule& rb, float dt); // contacts and water into each damaged vehicle (G438)
    // The vehicle goes, and the model it was made from shows again.
    void dropVehicle(const ScriptVehicle& v);
    void stepRamp(ScriptVehicle& v, RigidBodyModule& rb); // vehicle.ramp on its way (ScriptVehicles.cpp)
    // Task 200: wheel `wheel`'s tyre drawn squashed under its load; the turn that lowers it onto the road (ScriptVehicles.cpp).
    glm::mat4 drawTyre(ScriptVehicle& v, size_t wheel, const VehicleWheelState& ws, const glm::mat4& wheelAt, const glm::mat4& tickToDrawn);
    // Takes out the vehicles a script made (null: every one).
    void releaseVehicles(const std::string* source);
    void bindInteractables(); // interact.add / set / remove / focus / look (task 208, ScriptInteractions.cpp)
    void applySurface(ModelModule::InstanceId instance, const std::string& key); // the saved texture, if any (ScriptSurfaces.cpp)
    void applyAssetSurfaces();                                                     // every instance's asset texture (start, C++ models)
    bool m_surfacesApplied = false;
    std::unordered_map<uint32_t, GenOrigin> m_genOrigins; // instance -> what generated it (ScriptGenPlace.cpp)
    void bindGenPlace();                                  // gen.place, gen.origin, gen.edit, gen.blueprint
    std::map<std::string, BlueprintWorld> m_blueprints;   // fingerprint -> world (task 158-9)
    std::vector<std::string> m_blueprintOrder;
    ModelModule::InstanceId spawnBlueprintPiece(BlueprintWorld& w, const std::string& key); // a hand-edited wall, door or item
    // Writes a blueprint world's hand edits to its file (logs when it cannot).
    void saveBlueprintEdits(const BlueprintWorld& w);
    Mods m_mods;
    std::vector<ScriptFile> m_files;
    std::vector<ScriptFile> m_graphFiles;      // graphs/*.graph.json that are running
    std::shared_ptr<class IPlayWorld> m_basicPlay;      // what play.* runs on when the game has no world of its own
    std::shared_ptr<class NodeLibrary> m_graphLibrary; // what they compile against (made when the first one is found)
    std::vector<Body> m_bodies;
    std::vector<Joint> m_joints;
    std::vector<Walker> m_walkers;
    std::vector<ModelInstance> m_models;
    std::vector<Breakable> m_breakables;
    std::vector<Document> m_documents;
    std::vector<ClickHandler> m_clickHandlers;
    std::vector<std::pair<int, std::string>> m_pendingClicks;
    // A ui drop waiting for the next dispatchClicks: the document, the target element and the dragged one.
    struct PendingDrop { int document; std::string target, dragged; };
    std::vector<PendingDrop> m_pendingDrops; // ui.onDrop's handlers live in m_clickHandlers as "drop:<id>"
    void heardClick(const ui::ElementEvent& event); // a click or a drop on any script document
    std::vector<Scene> m_scenes;
    // A scene.loadAsync under way: its ticket, scene, script, origin, callback and background job.
    struct SceneLoad {
        int ticket = 0;
        std::string name, source;
        glm::vec3 origin{ 0.0f };
        int callback = 0; // Lua ref, 0 = none
        uint64_t askedAt = 0;
        std::shared_ptr<BackgroundJobs::TypedTicket<PreparedScene>> job;
    };
    std::vector<SceneLoad> m_sceneLoads;          // scene.loadAsync's, oldest first
    std::unique_ptr<BackgroundJobs> m_loadJobs;   // made by the first scene.loadAsync
    int m_nextSceneLoad = 1;
    uint64_t m_sceneFrame = 0;                    // frames pumpSceneLoads has seen
    // Hands finished background scene loads to the world and their scripts (each frame, in update()).
    void pumpSceneLoads();
    // A scene name from scene.list() to its file (empty when there is none).
    std::filesystem::path sceneFile(const std::string& name) const;
    // An audio.play voice and the script that started it.
    struct Sound { uint32_t voice; std::string source; };
    std::vector<Sound> m_sounds;                 // audio.play's voices, by script
    std::vector<std::pair<uint32_t, std::string>> m_reverbZones; // audio.reverbZone's, by script (ENG-F42)
    std::vector<SoundHandle> m_soundFiles;       // audio.sound ids - 1
    std::unordered_map<std::string, int> m_soundIds;
    std::string m_musicSource;                   // the script that started the music
    std::unique_ptr<ai::NavMesh> m_nav;         // nav.build's
    // crowd.* (ENG-F73): made on the first crowd.add, on the navmesh of the moment.
    std::unique_ptr<ai::Crowd> m_crowd;
    // A crowd.add agent: its id, script, the model it moves and that model's clips.
    struct CrowdMember {
        ai::Crowd::AgentId id = 0;
        std::string source;
        uint32_t model = 0;    // a models.spawn instance it moves, 0 = none
        int walk = -1, idle = -1; // its clips
        bool walking = false;
        bool shared = false; // its model draws from a shared pose (ModelModule::setSharedPose)
        float yaw = 0.0f;    // where it walks (radians, 0 = +Z)
        float facing = 0.0f; // where the model faces in its own space (modelForward): UAL's mannequin -Z, Synty +Z
    };
    std::vector<CrowdMember> m_crowdMembers;
    std::string m_navSource;                    // the script that built it
    // A nav.obstacle and the script that placed it.
    struct NavObstacle { ai::NavMesh::ObstacleId id; std::string source; };
    std::vector<NavObstacle> m_navObstacles;
    uint32_t m_navRandom = 0x9E3779B9u;         // nav.random's sequence
    // nav.debris (G543): resting rubble as navmesh obstacles, rescanned every `every` s while on.
    struct NavDebrisScan {
        bool on = false;
        std::string source;           // the script that turned it on
        glm::vec3 from{0.0f}, to{0.0f}; // the box scanned
        float every = 0.5f, wait = 0.0f;
        ai::NavDebris::Settings settings;
        ai::NavDebris kept;
    } m_navDebris;
    void scanNavDebris(float dt); // nav.debris's look every `every` s: the loose bodies in the box into NavDebris::sync
    // nav.stuck (G543): one watch per script and key.
    std::unordered_map<std::string, ai::StuckWatch> m_stuckWatches;
    std::unordered_map<std::string, uint8_t> m_navAreas; // nav area names -> Recast area ids 1..62 (ENG-F70)
    std::unordered_map<uint8_t, float> m_navCosts;       // nav.cost's, kept across rebuilds
    std::unique_ptr<ai::AiWorld> m_ai = std::make_unique<ai::AiWorld>(1);
    // A creature's clips by animation name (ai.anims), and the one playing now.
    struct CreatureClips { std::unordered_map<std::string, int> byAnim; std::string playing; };
    std::unordered_map<uint32_t, CreatureClips> m_creatureClips; // ai.anims, by model instance
    std::unordered_map<uint32_t, float> m_creatureFacing;        // modelForward's yaw (radians), by model instance
    // camera.*: the cutscene director (run by Application after every update),
    // the script that started the shot, and what was shown last frame.
    CameraDirector m_director;
    std::string m_directorOwner;
    Camera m_shownCamera;
    bool m_cameraShown = false, m_cameraDone = false;
    // The camera shown last frame: the cutscene shot while one runs, else the game's camera.
    const Camera& shownCamera() const;
    ScriptLights m_lights; // light.*: lamps scripts placed (khy/ScriptLights.h)
    WorldButtons m_worldButtons;              // button.*
    WorldSigns m_signs;                       // sign.*
    std::map<uint32_t, std::string> m_signOwner; // sign id -> the script that placed it
    std::function<glm::vec3()> m_playerFeet;  // setPlayerFeet
    int m_buttonFocus = 0;                    // the button in reach this frame
    ui::Document m_buttonDoc;                 // its prompt
    std::string m_buttonShown;                // the prompt's text shown now
    std::string m_buttonPlain;                // the same as plain text ("E  Start target practice")
    std::string m_buttonCoveredBy;            // the panel over it now, logged once (task 166c)
    void drawButtonOverPanels();              // the prompt again over a developer panel that covers it (task 166b)
    // Finds the button.* in reach of the player, shows its prompt, and runs it on a press of its action; shows the sign.* signs.
    void updateButtons();
    // interact.add (task 208): things a script made usable, in the shared
    // InteractionModule; a model's ones follow it (ScriptInteractions.cpp).
    struct ScriptThing {
        int id = 0;
        std::string source;
        int ref = 0;                     // its `on` function
        ModelModule::InstanceId inst{};  // 0: it stays where it was put
        float grow = 0.0f;               // m added round the model's box
    };
    std::vector<ScriptThing> m_scriptThings;
    // Keeps interact.add things that follow a model where that model is.
    void updateThings();
    void releaseThings(const std::string* source); // null: every script's
    // A portal.* light portal and the script that placed it.
    struct Portal { int id; std::string source; };
    std::vector<Portal> m_portals; // portal.*: light portals scripts placed (ENG-F17)
    int m_nextPortal = 1;
    std::unique_ptr<ScriptTerrain> m_terrain; // terrain.*
    std::unique_ptr<ScriptVoxels> m_voxels;   // voxel.*
    bool m_mistOnTerrain = false;             // mist.ground(true): the ground mist lies on the terrain
    std::function<float(float, float)> mistGround(); // the terrain's height at (x, z), the mist's base height off it
    std::unique_ptr<ScriptWater> m_water;     // water.*
    std::unique_ptr<ScriptSight> m_sight;     // sight.* (G597): line-of-sight reveal of foes
    std::unique_ptr<ScriptSurf> m_surf;       // surf.* (G369)
    std::vector<SurfSpray> m_surfSpray;     // this frame's spray (G370), kept to save allocations
    bool seeThroughPieces(uint32_t breakable) const; // a breakable's pieces the camera's see-through may hide
    void easeSeeThrough(float dt); // each script body's camera-fade share (Body::fade) one step on, groups included
    void queuePiecePictures(bool scriptsDone); // the breakables' pictures so far, decoded and mip-mapped on workers (G474c)
    std::unordered_set<std::string> m_piecePicturesQueued; // stored picture names queuePiecePictures sent already
    size_t m_piecePicturesFrom = 0;                        // the breakables it has looked at (ScriptBreakables::itemCount)
    std::unique_ptr<ScriptBreakables> m_rigidBreakables; // breakable.* on Jolt (no FEMFX in the build or game)
    std::unique_ptr<FellingWorld> m_felling;             // felling.* (task 180): trees cut where an axe hits them
    // This module's namer in RigidBodyModule (addBodyNamer: overlap lines), 0 = none.
    uint32_t m_bodyNamer = 0;
    std::unique_ptr<ScriptTwoD> m_twod;       // twod.* (ENG-F19)
    std::unique_ptr<ScriptClock> m_clock;     // clock.*
    float m_clockSyncIn = 0.0f;               // a host's next clock sync (ENG-F82)
    float m_clockLogIn = 0.0f;                // KHY_CLOCK_LOG=1: the next "clock:" line (G857)
    bool m_clockWasSent = false;
    ScriptBehavior m_behavior;                // bt.* (khy/ScriptBehavior.h)
    ScriptStateMachine m_fsm;                 // fsm.* (khy/ScriptStateMachine.h)
    ScriptParts m_things;                     // thing.*: things made of parts
    ScriptWires m_wires;                      // wire.* (khy/ScriptWires.h, docs/WIRES.md)
    ScriptDormancy m_dormancy;                // dormancy.* (khy/ScriptDormancy.h, G430)
    ScriptZones m_zones;                      // zone.* (khy/ScriptZones.h, docs/ZONES.md)
    ScriptProcess m_process;                  // process.* (khy/ScriptProcess.h, docs/PROCESS.md)
    ScriptTimeline m_timeline;                // timeline.* (khy/ScriptTimeline.h)
    ScriptMusic m_music;                      // music.* (khy/ScriptMusic.h)
    ScriptWorld m_world;                      // world.* (khy/ScriptWorld.h)
    ScriptWeather m_weather;                  // weather.* (khy/ScriptWeather.h)
    ScriptWfc m_wfc;                          // wfc.* (khy/ScriptWfc.h)
    ScriptGen m_gen;                          // gen.* (khy/ScriptGen.h)
    ScriptCombat m_combat;                    // combat.* (khy/ScriptCombat.h)
    ScriptRagdoll m_ragdolls;                 // ragdoll.* (khy/ScriptRagdoll.h)
    struct WeatherStream {                    // the rain or snow emitters the weather keeps running
        std::string effect;
        std::vector<uint32_t> ids;
    };
    std::map<std::string, WeatherStream> m_weatherStreams;
    // fx.*: one particle pool and library for every script, made on first use.
    static constexpr size_t kFxParticles = 8000;
    std::unique_ptr<ParticleEffects> m_fxEffects;
    std::unique_ptr<ParticleLibrary> m_fxLibrary;
    ScriptFx m_fx; // which script started which emitter
    glm::vec3 m_fxWind{0.0f};
    // The shared particle library for fx.* (made on first use, colliding with the physics world when there is one).
    ParticleLibrary& fxLibrary();
    // Row "mesh and textured-card particle kinds" (ScriptFxLooks.cpp): the fx particles whose layer names a
    // model or a picture from the packs (ParticleSim::Look) drawn as pooled model copies, each frame after the
    // particles moved. A look that can't be loaded (no paid art in a public build) stays drawn as its kind.
    // KHY_FX_MESH_MAX: the most copies at once (512; past it the rest are drawn as their kind this frame).
    void syncFxLooks();
    void clearFxLooks(); // every pooled copy removed (shutdown)
    // One particle look drawn as a pack's model or picture card: the loaded model and its pooled copies.
    struct FxLookSlot {
        bool tried = false;                     // loaded (or failed) once
        ModelModule::ModelId model = 0;         // 0: can't be drawn here
        std::string textureOverride;            // a model's own texture swapped for this file ("" none)
        bool card = false;                      // a picture on a card that faces the camera
        glm::vec3 center{0.0f};                 // the model's middle, model space
        float extent = 1.0f;                    // its largest side, m
        std::vector<ModelModule::InstanceId> pool; // copies made so far; the first `used` show
        size_t used = 0;
    };
    std::vector<FxLookSlot> m_fxLooks; // per ParticleSim look, index - 1
    int m_nextId = 1;
    AssetCatalog m_catalog;
    bool m_catalogScanned = false;
    // The scan on its worker thread, with the lines to log once it is taken.
    struct CatalogScan {
        AssetCatalog catalog;
        std::vector<std::string> notes;
    };
    std::future<CatalogScan> m_catalogJob;
    std::thread::id m_mainThread;
    // Starts scanning the open project's asset packs on a worker thread (once).
    void startCatalogScan();
    // Waits for that scan, keeps its catalog and logs its notes.
    void takeCatalogScan();
    // A net.send message waiting for the NetMessage hook: its name, encoded data and sender.
    struct NetMessage { std::string name, data; int from; };
    std::vector<NetMessage> m_netInbox;
    net::NetPlayerState m_netState; // what net.setState last set (fields left out keep their value)
    bool m_authority = true;
    int m_netRole = 0; // NetModule::Role as last seen (0 = offline)
    // The script bodies' meshes and the breakables' piece buckets, to the GPU (update(), and frameStart() while paused).
    void buildDrawLists(float dt, const std::function<void(const char*)>& mark);
    bool m_drawListsStale = false; // an editor edit changed what is drawn: frameStart draws it again while paused
    std::unique_ptr<DynamicMeshRenderer> m_batch, m_glass; // solid bodies; glass ones (and hidden ones while shown)
    size_t m_batchIndices = 0, m_glassIndices = 0;
    // Solid bodies on a layer the camera's see-through may hide (Lighting::seeThroughLayers): drawn apart, marked.
    std::unique_ptr<DynamicMeshRenderer> m_batchSee;
    std::unique_ptr<DynamicMeshRenderer> m_batchSeeShadow; // the faded bodies that still cast (Lighting::seeThroughShadows off)
    size_t m_batchSeeShadowIndices = 0;
    MeshBox m_batchSeeShadowBox;
    size_t m_batchSeeIndices = 0;
    MeshBox m_batchBox, m_batchSeeBox; // see MeshBox
    // The breakables' pieces, one renderer per bucket (ScriptBreakables::meshBuckets: up to 128 pieces of one
    // breakable in one list), each sent to the GPU only when it changed: a piece breaking off a wall re-sends its
    // own bucket, not every standing wall (CB on heavy rubble, PC profile 2026-11-25; cloud 2026-11-26).
    struct PieceBucket {
        std::unique_ptr<DynamicMeshRenderer> mesh;
        size_t indices = 0;
        uint8_t list = 0; // 0 held, 1 loose, 2 glass, 3 resting
        uint8_t texture = 0; // ScriptBreakables::texturePath
        bool cut = false;    // G873: its picture's alpha cuts holes (a leaf card's material, m_cutPictures): drawn with kAlphaCutMark
        MeshBox box;         // round the bucket's vertices, for the shadow cascades
        // G472: a loose bucket of pieces in their own spaces (ScriptBreakables::instancedPieces): each run is drawn with its piece's matrix.
        struct Run { // ScriptBreakables::PieceRange
            uint32_t item = 0, chunk = 0, first = 0, count = 0;
            glm::vec3 centre{ 0.0f };
            float radius = 0.0f;
        };
        std::vector<Run> ranges;
        bool local = false;
    };
    // The draws of a local bucket's pieces the frustum touches (all when null), the matrices as the pieces are now.
    void pieceDrawsOf(const PieceBucket& b, const Frustum* frustum, std::vector<DynamicMeshRenderer::PieceDraw>& out) const;
    std::vector<DynamicMeshRenderer::PieceDraw> m_pieceDrawScratch;
    // The bind group of a material's picture (resolveTexture, Application::textureSet), found once per path.
    std::unordered_map<std::string, rhi::BindGroup> m_pieceTextures;
    // G873: the pictures of the models' cut-out materials (ModelMaterial::alphaTest, not opaque) that breakable pieces wear
    // (modelLook): a bucket drawn with one has its holes cut. KHY_OPTION_PIECE_ALPHA_CUT=off: none is cut (before).
    std::unordered_set<std::string> m_cutPictures;
    ModelMaterialOverrides m_modelMaterials; // model_materials.json (loadMaterialLooks, saveModelMaterials)
    std::unordered_map<uint64_t, PieceBucket> m_pieces;
    bool m_showHidden = false; // physics.showHidden / the panel: draw invisible bodies, faintly
    double m_time = 0.0, m_scanTimer = 0.0;
    float m_dt = 0.0f;
    bool m_inited = false;
    uint32_t m_promptSerial = 0; // InputModule::promptSerial() last told to scripts (InputStyle hook)
    std::vector<std::string> m_console;
    char m_consoleInput[512] = {};
    std::string m_consoleTarget = "console"; // which script's globals the console line runs in
    std::unordered_map<std::string, double> m_cpuLast, m_cpuMs; // per script: total at last frame, smoothed ms/frame
    watch::Scope m_watch; // the scripts' AI world and crowd, for the editor's Crowd panel (declared last: goes first)
};

} // namespace khy
