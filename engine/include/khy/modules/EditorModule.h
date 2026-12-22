#pragma once
// Credit: see khy/Wfc.h.

#include "khy/AutoTile.h"
#include "khy/Blueprint.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"
#include "khy/EditorData.h"
#include "khy/EditorEdits.h"
#include "khy/EditorProps.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/ProjectHistory.h"
#include "khy/HeldKeys.h"
#include "khy/HitboxView.h"
#include "khy/Log.h"
#include "khy/Module.h"
#include "khy/TerrainBrush.h"
#include "khy/Timeline.h"
#include "khy/City.h"
#include "khy/ai/BehaviorTree.h"
#include "khy/Mood.h"
#include "khy/UiProfile.h"
#include "khy/VirtualPad.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>


namespace khy {
namespace prefab {
struct Prefab;
}
namespace interact {
struct Entry;
}

class RigidBreakables;
class AnimationSet;
class ScriptTerrain;
class ScriptTimeline;
class ScriptTwoD;
class ScriptWorld;
class ScriptBehavior;

struct AnimEdits;
struct ModelData;
struct ModelLoadOptions;
struct ItemDef;        // khy/Inventory.h
struct ClipViewState;  // the clip viewer's (EditorClipUi.cpp)
struct ClipEdit;       // khy/AnimEdits.h
struct GraphViewState; // the node graph view's state (EditorGraphUi.cpp)
struct AnimViewState;  // the Animation panel's (EditorAnimUi.cpp)
struct MachineViewState; // the State Machine panel's (EditorMachineUi.cpp)
struct LookViewState;    // the Lighting panel's (EditorLookUi.cpp)
struct WeatherViewState; // its Weather view's (EditorWeatherUi.cpp)
struct WfcViewState;     // its Wave Function Collapse view's (EditorWfcUi.cpp)
struct LightsViewState;  // its Lights and Bounce light views' (EditorLightsUi.cpp)
struct CodeState;        // the Code tab's open files (EditorCodeUi.cpp)
struct WatchViewState;   // effects, sounds, scripts and events (EditorWatchUi.cpp)
struct UiTabState;       // the UI tab's (EditorUiTab.cpp)
class RigidWorld;
struct ClothViewState;   // the Cloth panel's (EditorClothUi.cpp)
class ScriptModule;
struct ThingsViewState;  // the Things panel's (EditorThingsUi.cpp)
struct MediaState;       // the sound preview and the table view (EditorMediaUi.cpp)
struct LevelViewState;   // the Level panel's (EditorLevelUi.cpp)
struct WiresViewState;   // the Wires panel's (EditorWiresUi.cpp)
struct SurfViewState;    // the Surf spot panel's (EditorSurfUi.cpp, G369)
struct HouseViewState;   // the House kit panel's (EditorHouseUi.cpp, G433)
struct TownViewState;    // the Town layout panel's (EditorTownUi.cpp, G899 follow-up)
struct PathsViewState;   // the Paths panel's (EditorPathsUi.cpp, G781)
struct ZonesViewState;   // the Zones panel's (EditorZonesUi.cpp)
struct DocsViewState;    // the Docs panel's (EditorDocsUi.cpp)
struct CrowdViewState;   // the Crowd panel's (EditorCrowdUi.cpp)
struct HairViewState;    // the Hair panel's (EditorHairUi.cpp)
struct Mood;

// The live editor (ED2 to ED4 and the phase 1 shell, docs/EDITOR.md):
// opening a project is
// playing it, and the editor opens on top of the running game. F2 (or
// KHY_EDITOR=1) shows a menu bar (undo, redo, save; play, pause and step;
// panels; saved layouts) and two dockable panels: an outliner of what the
// game is made of right now (the camera and the look, lights, models,
// physics bodies, light probes and portals, the modules) and an inspector
// of the one picked there. Every control has an icon and a tooltip
// (khy/EditorUi.h). The inspector edits live, with undo: models scripts
// placed (kept by Save in the scripts folder's editor_placed.json and used
// again on the next run), lights, the camera's field of view and the
// exposure (those three live only for now). Lua's editor.* does the same
// from the console. Every game has it in developer builds (Application adds
// it); shipping builds drop it with the other developer panels
// (khy/DevTools.h).
class EditorModule : public Module {
public:
    // The editor hears the keys and mouse while it edits; the game does not (G142).
    bool hearsInputWhileEditing() const override { return true; }
    // The module's name in logs and the module list.
    const char* name() const override { return "Editor"; }
    // The modules the editor needs started before it.
    std::vector<ModuleDependency> dependencies() const override;
    // Sets the editor up when the application starts.
    void init(Application& app) override;
    // F2 opens and closes the editor (dev builds); a file dropped on the window while it is open is imported.
    void onInput(const InputEvent& event) override;
    // Per-frame work before the game updates (notes, and on the first frame the KHY_EDITOR_* start-up picks).
    void frameStart(const UpdateContext& ctx) override;
    // Draws the whole editor UI for this frame.
    void renderUi() override;
    // Keeps the panel layout and preferences, and lets go of the input it claimed.
    void shutdown() override;
    // An error switched the editor off: unsaved code is kept as at a normal close, and the window closes again without asking.
    void switchedOff() override;

    // True when the editor is open.
    bool open() const { return m_open; }
    // What the editor last said to the person (the mouse tests and the live link read the words): the status line in the menu
    // bar and the red "new errors" note. `serial` counts up with every new note, so a test sees one that repeats an old text;
    // `showing` is whether it is on screen now.
    struct Note {
        std::string text;
        uint32_t serial = 0;
        bool showing = false;
    };
    // The menu bar's status line, as the person last saw it.
    Note lastStatus() const;
    // The red "new errors" note.
    Note lastToast() const;
    // The last dozen notes of both kinds, oldest first.
    const std::vector<std::string>& recentNotes() const { return m_notes; }
    // Opens or closes the editor.
    void setOpen(bool open);

    // The outliner's rows (also what tests and a text dump read).
    struct Item {
        // Effect: a particle emitter playing now, or one that stopped whose
        // particles are still in the air; Particles: a pool of particles (what
        // the effects play into, and what code sprays into it directly);
        // Sound: a voice playing now; Script: a Lua file; Event: a hook event
        // (task 158, EditorWatchUi.cpp).
        enum class Kind : uint8_t { Camera, Look, Light, Model, Body, Probes, Portal, Effect, Particles, Sound, Script, Event, Mesh, Soft, Module } kind = Kind::Camera;
        uint32_t id = 0;   // a light's slot, an instance's or body's id, a portal's index, a module's index (the watch kinds: EditorWatchUi.cpp)
        std::string label; // what the row says
    };
    // The list of things in the scene, for the outline.
    std::vector<Item> outline() const;
    // What a row is called now. The mood row names the mood that is loaded,
    // so a row picked before a mood switch (the game's own, KHY_MOOD, the
    // Lighting panel's cards) still says the right one; other rows keep the
    // label they were picked with.
    static std::string rowTitle(const Item& item, const Mood& mood);
    // Whether the Animation Studio's stage copy may stay in the scene: only while editing. Play (F5, the editor closed)
    // and game input (Ctrl+G) take it away, so the game never shows it (Kees 2026-11-28: two riders on the bike in Play),
    // as Unreal's Persona preview and Unity's preview scene are never in Play.
    static bool studioCopyStays(bool editorOpen, bool gameInput) { return editorOpen && !gameInput; }
    // The LOD panel's words and counts (EditorLodUi.cpp, task 125): a level's name ("full", "L1".., "card" at or past
    // cardLevel = ModelModule::impostorLevel()), and how many of `levels` sit at each, [0] full .. [cardLevel] card.
    static std::string lodLevelName(int level, int cardLevel);
    // How many of `levels` sit at each level: [0] full .. [cardLevel] card.
    static std::vector<size_t> lodHistogram(const std::vector<int>& levels, int cardLevel);
    // How far lod.flyAway has gone back after `seconds` (metres): slow at first, then faster, about 300 m at 5 s.
    static float lodFlyDistance(float seconds);
    // Which labels the scene view writes: each at `at` (its centre top, pixels) with `size`, in order, skipping one that
    // would overlap one already kept (so a level seen from above stays readable). Returns the kept indices.
    static std::vector<size_t> lodLabelsThatFit(const std::vector<glm::vec2>& at, const std::vector<glm::vec2>& size, float pad);
    // The inspector's properties for an item (khy/EditorProps.h): every value
    // with what it means, its unit and range, and how to change it.
    std::vector<editor::Prop> props(const Item& item) const;
    // The same as text rows ("Sun: Strength", "2.40"), for dumps and tests.
    struct Field {
        std::string name, value, tip;
    };
    // The fields of an item, for the inspector.
    std::vector<Field> inspect(const Item& item) const;

    // Named panel layouts, kept in the user's settings folder
    // (KreativeKompas/editor-layouts/NAME.ini). Save takes the layout now
    // on screen; load applies at the start of the next frame.
    // Undo and redo of the inspector's edits; save writes what can be saved
    // (the placements of models scripts put down: editor_placed.json).
    UndoStack& undoStack() { return m_undo; }
    // Undoes the last edit; false when there is nothing to undo.
    // The Assets banner (m_builderNote) then says what was undone, not the edit's old words (usability log 19 Dec row 42:
    // "Deleted Invisible wall 1... Save keeps it deleted" stayed after Ctrl+Z brought it back).
    bool undo() {
        const std::string label = m_undo.undoLabel();
        if (!m_undo.undo()) return false;
        // A delete taken back says the thing is back (G931: "Undone: Delete ..." read as if it had gone).
        m_builderNote = label.rfind("Delete ", 0) == 0 ? "Restored " + label.substr(7) + ": it is back (Ctrl+Y deletes it again)."
                                                        : "Undone: " + label + " (Ctrl+Y does it again).";
        return true;
    }
    // Redoes the last undone edit; false when there is nothing to redo.
    bool redo() {
        const std::string label = m_undo.redoLabel();
        if (!m_undo.redo()) return false;
        m_builderNote = "Done again: " + label + ".";
        return true;
    }
    // Saves every unsaved edit; `message` says what was written or what went wrong.
    bool save(std::string* message = nullptr);
    // Moves (tints, hides) a model a script placed, as the inspector does: live,
    // one undo step, kept by save(). Returns its key ("" when no script placed it).
    std::string placeModel(uint32_t instance, const PlacedOverride& after);

    // What the activity bar can show in the side bar.
    enum class Activity : uint8_t { Scene, Files, Search, Systems, Assets, Tools, Count };
    // What the middle of the screen shows. Scene is the running game; Tool is a view's tool (EditorViews.cpp).
    enum class Tab : uint8_t { Scene, Welcome, Settings, Code, Graph, Ui, Tool, Projects, Manual, Count };
    // The views (workspaces) on the left icon bar, one per job: each shows only its own panels (docs/manual/editor.md "Views").
    enum class Workspace : uint8_t { Scene, Code, Graph, Procedural, Animation, Assets, Ui, Count };
    // What the side bar shows now.
    Activity activity() const { return Activity(m_prefs.activity); }
    // What the middle of the screen shows now.
    Tab tab() const { return m_tab; }
    // The view (workspace) that is open now.
    Workspace workspace() const { return m_view; }
    // Switches to a view. `tool` (an editor_windows id such as "###Wfc", "" for the view's own page) picks what
    // the middle of a Graph or Procedural view shows.
    void openView(Workspace v, const char* tool = nullptr);
    // The AI tools (task 236, khy/AiTools.h, live link open_at / highlight / suggest / accept): the lists they fill are
    // what a panel draws; these three are how they reach the Code tab. showCodeAt opens the file and puts the view on
    // line:col; codeText reads an open file's text (unsaved edits included); setCodeText replaces it (left unsaved).
    bool showCodeAt(const std::string& path, int line, int col, std::string* error = nullptr);
    // The same, read only (the engine's own C++, e.g. the markup of a page the engine makes: G600).
    bool showCodeReadOnlyAt(const std::string& path, int line, std::string* error = nullptr);
    // An open file's text, unsaved edits included; false when it is not open.
    bool codeText(const std::string& path, std::string* text) const;
    // Replaces an open file's text (left unsaved); false when it is not open.
    bool setCodeText(const std::string& path, const std::string& text);
    // Import a file into the game's assets/ (task 66): it joins the Import window's list (EditorImportUi.cpp). Any thread.
    // dropped: a file dropped on the window from the file manager is copied at once (the Import window only when it can't).
    // A file to import: from the Import button's dialog, or `dropped` on the window from the file manager at `at` (window
    // points; a model dropped on the scene view is placed there).
    void queueImport(const std::string& path, bool dropped = false, glm::vec2 at = glm::vec2(-1.0f));
    // The shell's commands (palette, menus, shortcuts, editor.command in Lua).
    const editor::Commands& commands() const { return m_commands; }
    // Runs a shell command by its id (as the palette does); false for an unknown id.
    bool runCommand(const std::string& id);
    // The editor's saved preferences (layout, side bar, view).
    const editor::Prefs& prefs() const { return m_prefs; }
    // The selection, by the outliner row's label when it was picked ("" for
    // none). Panels compare it to see whether something else was picked since.
    std::string selectedLabel() const { return m_hasSelection ? m_selected.label : std::string(); }
    const Item* selectedItem() const { return m_hasSelection ? &m_selected : nullptr; } // what is picked, or none
    // One component (a label of + Add component: "Rigid body", "Spin", ...) on the copy's prefab, undoable; false says why.
    bool addComponent(const Item& item, const std::string& label, std::string* why = nullptr);
    // What + Add does (the live link's "add"): a thing at the middle of the view, picked, one undo step; 0 when it was not added.
    uint32_t addFromLink(const std::string& what) { return addThing(what); }
    // The selection as the Inspector title and the status bar show it now
    // (rowTitle: the mood row follows a mood switch).
    std::string selectedTitle() const;
    // The status bar's last message (what Delete, Save, Duplicate... said), for the live link's ping: `serial` grows by one
    // with each new message, `showing` while it is on screen. Tests read it instead of a picture of the bar.
    struct Toast {
        uint64_t serial = 0;
        std::string text;
        bool showing = false;
    };
    // The status bar's last message and whether it shows (the live link's ping sends the same as "status").
    Toast toast() const;
    // Picks the first scene row whose label contains `text` (any case).
    bool select(const std::string& text);

    // The scene view (phase 2, docs/EDITOR.md "The scene view"): click to
    // pick, handles to move, turn and scale the selection, a free camera.
    // While the editor is open the mouse over the scene view is the
    // editor's (Edit mode); Game input hands it, and the keys, to the game.
    enum class Tool : uint8_t { Select, Move, Rotate, Scale };
    // The scene view's tool now (Select, Move, Rotate, Scale).
    Tool tool() const { return m_tool; }
    // Picks the scene view's tool.
    void setTool(Tool tool) { m_tool = tool; }
    // True while the scene view draws from the editor's own camera.
    bool freeCamera() const { return m_freeCam; }
    // On: the scene view draws from the editor's own camera, starting where the game's is.
    void setFreeCamera(bool on);
    // The editor's own camera (where it is and where it looks).
    const editor::FlyCamera& flyCamera() const { return m_fly; }
    // True while the mouse and keys over the scene view go to the game (Game input).
    bool gameInput() const { return m_gameInput; }
    // On: the scene view's mouse and keys go to the game (stops flying and dragging).
    void setGameInput(bool on);
    // Picks what is under a point of the scene view (in the editor's UI
    // points, as ImGui counts them), as a click does: true when something was
    // there (the selection is cleared when nothing is). A model is met by its triangles (in its pose now), its box only
    // narrowing which to test. listAll false (the hover outline, every mouse move) stops at the nearest model met and
    // leaves the models behind it out of m_underMouse (Tab lists them: a click or Tab passes true).
    bool pickAt(float x, float y, bool listAll = true);
    // Where the ray through a point of the scene view meets the world: the first physics surface, else the ground plane
    // (y 0). False when it meets neither (looking up into the sky with nothing there).
    bool groundAt(float x, float y, glm::vec3& at);
    // Moves the free camera (turning it on) so the selection fills the view (F).
    bool frameSelection();
    // Moves the free camera (turning it on) over what stands round where the game looks, straight down (Numpad 7,
    // KHY_EDITOR_VIEW=top): a level's plan, to judge how its pieces are turned (task 162f).
    bool topView();
    // The selection's box in the world (lights: a metre around them); false for things with no place.
    bool selectionBounds(const Item& item, glm::vec3& lo, glm::vec3& hi) const;
    std::string whyNotFramed(const Item& item) const; // why Frame in View is greyed for it, in plain words ("" = it can be)

    // The node graph view (phase 3, docs/EDITOR.md "The node graph view").
    // Opens every graph of a file (the first one shows; the picker has the
    // rest), or a built-in example by its block id ("bat", "door"); "" or
    // "new" starts an empty graph. Shows the Graph tab. False and why.
    bool openGraph(const std::string& fileOrExample, std::string* error = nullptr);
    // Writes the shown graph: back to its own .graph.json, or (a recipe,
    // a level's or an example) as a copy in the game's graphs/ folder.
    bool saveGraph(std::string* message = nullptr);
    // The shown node graph's name ("" for none).
    std::string graphName() const;
    // How many nodes the shown graph has.
    size_t graphNodeCount() const;
    // The checker's findings on the shown graph: errors, warnings (hints not counted).
    std::pair<int, int> graphProblemCounts() const;

    // The Animation and State Machine panels (phase 3, docs/EDITOR.md "The
    // Animation panel"): live players and machines in the bottom panel, the
    // scene still in view above. show* brings the panel up and picks the
    // first one whose name has `name` in it (any case; "" keeps the pick).
    // False when none does.
    bool showAnimation(const std::string& name = std::string());
    // Brings up the State Machine panel on the first machine with `name` in its name.
    bool showStateMachine(const std::string& name = std::string());
    // What they show now: "Player: move" (the picked player and its layer 0
    // state), "guard: Patrol.Walk" (the machine and where it is); "" for none.
    std::string animationShown() const;
    // The machine shown and its state, as above ("" for none).
    std::string machineShown() const;
    // The bottom panel taller (about half the window) or back to its usual third.
    void setTallPanel(bool tall);
    // Shows that player (true) or machine (false) as soon as one by that name exists (the next few seconds).
    void watchFor(bool animation, const std::string& name);
    // The clip viewer (phase 3, docs/EDITOR.md "The clip viewer"): a
    // character's clips played on it frame by frame, with notes, trims,
    // bone fixes and joint limits (khy/AnimEdits.h). Shows the panel and
    // picks the first character whose name has `player` in it (any case; ""
    // keeps the pick) and its clip as the game names it (AnimPlayer::findClip).
    bool showClips(const std::string& player = std::string(), const std::string& clip = std::string());
    // "Player: Walk_Loop frame 17/32"; "" for none.
    std::string clipShown() const;
    // "Player" or "Player:Walk_Loop": shows it once it exists (KHY_EDITOR_CLIP).
    void watchForClip(const std::string& spec);
    // The clip edits changed since they were saved; saving them (save() does too).
    bool clipEditsDirty() const;
    // Saves the clip edits; `message` says where or why not.
    bool saveClipEdits(std::string* message = nullptr);
    // The Lighting panel (phase 3, docs/EDITOR.md "The Lighting panel"): the
    // moods, the sky dome with the sun, the clock's day, the sky, fog and
    // colour look. Shows it, switched to `mood` when given ("golden_hour"),
    // with a tab in front ("sky", "fog", "colour", "life") or another view ("weather", "lights", "bounce").
    bool showLook(const std::string& mood = std::string(), const std::string& tab = std::string());
    // Saves the mood's changes to the game's own copy of it (save() does too).
    bool saveMood(std::string* message = nullptr);
    // KHY_EDITOR_LOOK: "golden_hour:fog", ":colour" or "1": shows that a few frames from now (after the game set its own mood).
    void watchForLook(const std::string& spec);
    // The Lighting panel with its Mood (0), Weather (1), Lights (2) or Bounce light (3) view in front.
    void showLookView(int view);
    // The Weather view (docs/EDITOR.md "The Weather view"), changed to `type` over `seconds` when given
    // (starting the weather from the editor when the game runs none). False for an unknown type.
    bool showWeather(const std::string& type = std::string(), float seconds = 0.0f);
    // KHY_EDITOR_WEATHER: "storm", "rain:20" (over 20 seconds) or "1": shows it a few frames from now.
    void watchForWeather(const std::string& spec);
    // The Wave Function Collapse view (task 162, docs/WFC.md "In the editor"): the problems the
    // game's scripts solved, run again step by step, their pieces editable.
    bool showWfc();
    // The Voxels view (task 164, docs/VOXELS.md "In the editor"): the voxel worlds the game's
    // scripts made, their costs and every setting, changed live.
    bool showVoxels();
    bool showEffects(); // the Effects tool (task 158-37): a particle effect's layers edited as data, played, saved
    bool effectsUnsaved() const;             // the Effects tool holds changes
    bool effectsSave(std::string* message);  // writes them to editor_effects.json
    bool soundUnsaved() const;               // the open sound graph holds changes
    bool soundSave(std::string* message);    // writes it to its file
    bool showSoundGraph(); // the Sound Graph tool (task 158-38, docs/SOUND_GRAPH.md): a sound built from nodes, played and saved
    // The Terrain panel (task 63, docs/EDITOR.md "The Terrain panel"): a brush for the land the scripts made with terrain.create.
    bool showTerrain();
    // Keeps the terrain brush work in the game's folder (terrain_editor.kkterrain); false with `message` saying why.
    bool terrainSave(std::string* message = nullptr);
    // The Timeline panel (task 64, docs/EDITOR.md "The Timeline panel"): the timelines the scripts made, on a track view.
    bool showTimeline();
    // Writes the timelines changed in the panel to their JSON files; false with `message` saying why.
    bool timelineSave(std::string* message = nullptr);
    // The Behaviour panel (task 65, docs/EDITOR.md "The Behaviour panel"): the behaviour trees the scripts made, as nodes with their live state.
    bool showBehaviour();
    // The City panel (task 93, docs/CITY.md and docs/EDITOR.md "The City panel"): paint a city's population and street directions, grow roads, drag them, style the blocks.
    bool showCity();
    // The 2D panel (task 67, docs/EDITOR.md "The 2D panel"): paint, erase, fill and rectangle the tilemaps the scripts made (twod.tilemap, twod.tiled), mark solid tiles, see lights, sprites and occluders.
    bool showTwoD();
    // The World panel (task 72, docs/EDITOR.md "The World panel"): the streamed world's cell map, load regions, data layers.
    bool showWorld();
    // Writes the city to city/<name>.json in the game's scripts folder (the name box); false with `message` saying why.
    bool citySave(std::string* message = nullptr);
    // Reads city/<name>.json back; false with `message` saying why.
    bool cityLoad(std::string* message = nullptr);
    // The World Blueprint view (task 174, EditorWorldBlueprintUi.cpp, docs/EDITOR.md "World Blueprint"): one generated
    // world as its room graph, its grid plan and its 3D world (colliders, navmesh) side by side; a pick or an edit in
    // one pane shows in the other two; a stage slider builds it step by step; Rebuild, Playtest, Copy as command / Lua.
    bool showWorldBlueprint();
    bool showCityPlans(); // the City plans window (task 158-9b)
    void worldBlueprintPlayStages(); // the stage slider runs from the first stage to the last, one step at a time
    bool worldBlueprintPickWall();   // picks the scene's picked generated wall in the view (else a wall of the middle room)
    bool worldBlueprintRemovePicked(); // takes the view's picked wall out of the blueprint (all three panes and the scene follow)
    bool worldBlueprintPlaytest();   // the world in the scene (placed if it is not), the player at its spawn, the game played
    bool showEvents(); // the events graph: who runs each hook event, who listens (EditorEventsUi.cpp)
    void lodFlyAway(); // the scene camera flies back for 5 s: the panel's bars and history show detail dropping (EditorLodUi.cpp)
    void lodDropSooner(); // bias 0.25 and the levels written in the scene: what the levels look like (EditorLodUi.cpp)
    bool showLod();    // the levels of detail panel: switches, savings, copies per level (EditorLodUi.cpp, task 125)
    bool showRagdolls(); // EditorRagdollUi.cpp
    bool showWeaponStyles(); // the Weapon Styles view: a fighter held in a key of its style, its hands posed (EditorWeaponStyleUi.cpp)
    bool weaponStyleHands(); // the Weapon Styles view open and the scene camera close on its fighter's hands; false: no fighter with a style
    bool showKit();    // the Kit panel: a pack's kit tags as the generators read them, read-only (EditorKitUi.cpp, task 171)
    bool showProcess(); // the Game process window: a game as a diagram in our own shapes, checked live, watched while it plays (EditorProcessUi.cpp, task 209f)
    bool processUnsaved() const;             // the diagram holds changes
    bool processSave(std::string* message);  // writes it to the file in its path box
    bool processAction(const char* action); // "new", "open", "save", "undo", "redo", "tidy", "kids", "up", "fit"
    bool showDependencies(); // the Dependencies window: a khy::dep graph laid out, checked live, fixed in a click (EditorDependenciesUi.cpp, task 214)
    bool dependenciesAction(const char* action); // its palette commands ("openBroken", "fixFirst", "kids", ...)
    // The Cloth panel (phase 3, docs/EDITOR.md "The Cloth panel"): every cloth of the
    // worlds a game shows (khy/LiveWatch.h), tuned live. Shows it, picking the first
    // cloth whose name has `name` in it once one exists (KHY_EDITOR_CLOTH; "" any).
    void showCloth(const std::string& name = std::string());
    // Cloth tunes changed since they were saved; saving them to editor_cloth.json (save() does too).
    bool clothEditsDirty() const;
    // Saves the cloth tunes to editor_cloth.json; `message` says where or why not.
    bool saveClothEdits(std::string* message = nullptr);
    // The Hair panel (docs/EDITOR.md "The Hair panel"): every hair of the worlds a game shows, tuned live.
    // Shows it, picking the first hair whose name has `name` in it once one exists (KHY_EDITOR_HAIR; "" any).
    void showHair(const std::string& name = std::string());
    // The Docs panel (task 62), on `name`: an engine function, table or hook (a word it doesn't know goes into the search).
    // The Zones panel (task 98), on the first zone with `name` in its name.
    void showZones(const std::string& name = std::string());
    // The Wires panel (task 77).
    void showWires();
    // The Level panel (task 78): a blockout level in four views.
    void showLevel();
    // The Project Health panel and the History (time travel) panel (EditorProjectUi.cpp, task 233).
    void showHealth();
    void showHistory(const std::string& relative = {});
    // The Things panel (tasks 99-101): things and their parts, edited from their descriptions.
    void showThings();
    // Opens the Docs panel on `name` (an engine function, table or hook; unknown words are searched).
    void showDocs(const std::string& name = std::string());
    // An empty panel's next step (R6, coordinator 2026-11-25: every empty panel says what to do next): a centred
    // "Show me how" button that opens the Docs panel on `function`, with the recipes that use it.
    void showMeHow(const char* function);
    // File > Import Starter Kit: the kit `kit` ("3d_base", "2d_base", one of the person's own) added to the open project; the
    // status bar says what happened and, when the kit needs modules this game does not run yet, to open the game again.
    void importKit(const std::string& kit);
    // A panel only a demo fills: a centred line naming the demo, and that the demos are a separate download.
    void demoNote(const char* demo);
    // Help > Manual (Shift+F1): the offline manual next to the program (runtime/manual/index.html, built from docs/ by
    // tools/docs_site/offline_manual.py) in the web browser; without it, the manual's first page in the Code view's
    // Markdown preview; without that, the docs site. What it opened, for the log and the tests.
    std::string openManual();
    // The AI assistant (task 227c, EditorAssistantUi.cpp, docs/ASSISTANT.md): a chat in the right side bar with your own
    // model, which makes the game with you through the engine's tools (tools/agent/khy_assistant.py, one run per turn).
    void showAssistant();
    bool assistantDrop(const std::string& path, const glm::vec2& at); // a file let go over the Assistant panel: attached
    // Puts text in the chat's box (not sent) and shows the chat with the keyboard in the box: Ctrl+L in the Code view.
    void assistantDraft(const std::string& text);
    bool assistantWorking() const; // a task is running (not waiting for a yes or no)
    // Shows a manual page in the Manual tab by its docs path ("docs/LEVEL.md", "docs/manual/editor.md#2d"). False when the
    // program has no such page.
    bool openManualPage(const std::string& docPath);
    // The AI tools in the panels (task 236, EditorAiUi.cpp): the suggested edits and the Ctrl+I / Ctrl+L asks above the
    // Code view's text, and the pulses on controls.
    void codeAiStrip(const std::string& path, const std::string& text, int cursor, int selFrom, int selTo);
    // Per-frame work of the AI tools: their pulses, suggestions and asks.
    void aiTick();
    bool m_aiAskOpen = false, m_aiAskFocus = false;
    std::string m_aiAskPath;
    int m_aiAskLine = 1, m_aiAskEnd = 1;
    // Is a file open in the Code view (the Edit menu's AI items need one)?
    bool hasCodeFile() const;
    int m_aiKeyAsk = 0; // the Edit menu asked: 1 change the lines (Ctrl+I), 2 ask about them in the chat (Ctrl+J)
    char m_aiAskBuf[512] = {};
    // The assistant's chat, docked lower right (or the whole window when it runs on its own).
    void assistantPanel();
    void dockAssistantBack(unsigned lastDock); // a floating assistant back in its dock at the lower right (EditorAssistantUi.cpp)
    void dockAssistantBeside(int dir);          // G141: a column of its own beside the game, at gui::Dir::Right or Left, the whole height
    // The assistant in a window of its own (Kees 2026-11-24: "it can float as its own window"): Pop out starts this
    // program again with KHY_EDITOR_PAGE=assistant, which shows only the chat and works on this editor over its live
    // link. assistantWindow draws that program's one window; true while it is that program.
    bool assistantWindow();
    static bool assistantAlone(); // this program is the popped-out chat (KHY_EDITOR_PAGE=assistant): no menus or bars
    // Pop out: starts the chat in a window of its own (KHY_EDITOR_PAGE=assistant).
    void popOutAssistant();
    // Saves, starts this program again on `project` and closes this window (the assistant's "Restart now"). False and why.
    bool restartEditor(const std::filesystem::path& project, std::string* why);
    bool reopenEditor(const std::filesystem::path& project, std::string* why); // the same without saving: every file is read again
    void sayStatus(const std::string& text, float seconds = 6.0f);             // a line in the status bar
    bool saveAllCode(std::string* message);  // every code tab with unsaved changes
    std::string unsavedWork();               // what else is unsaved, in words ("" : nothing)
    // Every kind of work the editor can hold unsaved besides the placed things and the code tabs (EditorUnsaved.cpp):
    // what each is called, whether it holds changes, and how it is saved. A new panel with its own changes goes in here.
    std::vector<UnsavedKind> unsavedKinds();
    // Saves the scene, every kind above and the code tabs, before closing, switching project or restarting. False and why.
    bool saveEverything(std::string* why);
    // An undo step whose doing, undoing and redoing all leave `unsaved` set: a panel in the shared undo list whose work
    // has a file of its own (the 2D maps, the city, the streamed world).
    void pushUnsaved(UndoStack::Step step, bool* unsaved);
    // A script's scene.switch during Play takes the open scene away: with unsaved changes in it, it is kept aside while
    // the game has the window (or the keys) and put back when the editor returns, its undo steps with it (R30).
    void keepUnsavedScene(bool playing);
    bool graphUnsaved() const;
    bool uiPagesUnsaved() const;
    // The installer screen (EditorInstallerUi.cpp): a download's first start (KHY_INSTALLER=1) shows it instead of the editor.
    [[nodiscard]] bool installerActive();
    // Draws the installer screen; true while it is shown.
    [[nodiscard]] bool installerScreen();
    [[nodiscard]] bool startScreenActive(); // the start screen: started on its own or with a folder to open (EditorStartUi.cpp)
    // Draws the start screen; true while it is shown.
    [[nodiscard]] bool startScreen();
    // Sends what was said (typed, or `audio`: a .wav the speech server transcribes) as the next turn.
    void assistantStart(const std::string& said, const std::string& audio, const std::string& shown = {}); // shown: what the chat lists instead of `said`
    // F1: the Docs panel on the word at the Code view's cursor, or on the picked node's function in the Node Graph view.
    void docsHelp();
    void showCrowd(const std::string& name = std::string()); // the Crowd panel, picking the first AI world or crowd with `name` in it
    // Hair tunes changed since they were saved; saving them to editor_hair.json (save() does too).
    bool hairEditsDirty() const;
    // Saves the hair tunes to editor_hair.json; `message` says where or why not.
    bool saveHairEdits(std::string* message = nullptr);

    // The editor's audit of a running game (KHY_EDITOR_DUMP=file, task 158):
    // every scene tree row by group, with its first inspector values, as
    // text. What a test or the PC job reads to see what a demo shows.
    std::string dumpScene() const;

    // The names of the saved layouts.
    static std::vector<std::string> layouts();
    // Saves the window layout under a name.
    bool saveLayout(const std::string& name) const;
    // Loads a saved layout; false when it does not exist.
    bool loadLayout(const std::string& name);

private:
    static ui::Icon iconOf(const Item& item); // the kind's icon (the same in the Scene tree, the Inspector and search)
    static ui::Icon nodeKindIcon(Item::Kind kind); // the kind's icon itself (one table for every panel)
    // What a thing shows, everywhere (Kees 2026-11-26: an added camera had a box): its own icon and colour if it has
    // them, else for a model what its prefab is (a camera, a light, a shape, an empty), else its kind's icon.
    ui::Icon shownIcon(const Item& item, uint32_t* tint = nullptr, bool* ownColour = nullptr) const; // ownColour: picked, shown as is
    // The icon picker (EditorIconPickerUi.cpp): search, colour, a 6 x 4 grid, paging.
    bool iconPicker(const char* id, std::string& icon, std::string& colour, uint32_t kindTint, bool& done);
    void iconEditor(const char* id, bool group, const std::string& key, uint32_t kindTint); // with undo
    static bool parseHexColour(const std::string& hex, glm::vec3& out); // "#rrggbb" to 0-1 RGB; false when it is not one
    // The Inspector's top line: the ID, small, and its copy button at the far right, so the name has room (Kees 2026-11-26).
    static void idAtRight(const std::string& shown, const std::string& what, const char* copyTip, const std::string& copied);
    // The Inspector's icon: a right-click (or a click) on it opens the icon picker.
    void inspectorIcon(ui::Icon icon, uint32_t tint, bool exact, bool group, const std::string& key);
    float inspectorIconSize() const; // the Inspector's big icon beside the name, in pixels
    static std::string hexColour(const glm::vec3& c); // 0-1 RGB to "#rrggbb"
    void menuBar();
    // The shell (EditorShellUi.cpp).
    void registerCommands();
    void chrome();     // activity bar and status bar, before the dock space
    void playControls();
    // Play: the editor steps aside and the game has the whole window, mouse and keys; F2 brings the editor back.
    bool m_playedBefore = false; // Play has run once this session: the next Play starts the game over (EditorPrefs::playRestarts)
    void playGame();
    void startPlaying(); // the game really runs: unpaused, and past its title menu (Ctrl+G and F5; b62 "Ctrl+G play" left it paused)
    void playHint(); // "Playing: F2 for the editor", for a few seconds after playGame()
    uint64_t m_playHintUntil = 0; // SDL ticks (ms)
    // How far the strip over the game is squeezed so its last button still shows: 0 whole, 1 without the hint, 2 also
    // without most words, 3 icons only, 4 Plans without its name, 5 the view toggles folded into one menu (G935: 150% text
    // on a 1080p screen). Measured as drawn; back to 0 when the width or what it shows changes.
    int m_barLevel = 0;
    uint64_t m_barKey = 0;
    // Still too long when squeezed all the way (G1018, Kees 21 Dec: "you should be able to scroll the toolbar to the left
    // or the right"): the strip grows a scroll bar, and the wheel over it scrolls it sideways.
    bool m_barScrolls = false;
    bool m_openCameraSettings = false; // View > Camera Settings: the toolbar opens its popup on the next frame
    // The title bar's play controls and its right group (layout toggles, window buttons) as last drawn: the search box
    // gives way so the window's close button always shows (G935: at 150% text it was pushed off the right edge).
    float m_titlePlayW = 0.0f;
    float m_titleRightW = 0.0f;
    void activityBar();
    void statusBar();
    void sideBar(const std::vector<Item>& items);
    std::vector<Activity> sideLists() const;          // what the side bar lists in this view, one tab each
    std::string sideWindow(Activity activity) const;  // that tab's window id (the first one is kSideBar's)
    Activity m_sideFocus = Activity::Count;           // a tab to bring forward once it is there
    bool m_sideShown = false;                         // the tabs have been made: the remembered one is in front
    unsigned m_sideDock = 0;                          // the left column's dock, for a tab not docked yet
    Activity m_sideInFront = Activity::Scene;         // the tab drawn last (it keeps its name in a narrow column)
    void sceneTree(const std::vector<Item>& items);
    void filesView();
    // The Project panel's file browser (EditorFilesUi.cpp): tiles, previews, drag into the scene, a menu per kind, the
    // Inspector on a file.
    std::string fileKind(const std::string& path) const;
    ui::Icon fileKindIcon(const std::string& path) const;                 // the icon a tile shows when it has no picture
    const std::vector<std::string>& fileHead(const std::string& path);   // a text file's first lines, for its preview
    std::string filePlaceable(const std::string& path) const;            // what a drop on the scene places ("" = can't)
    bool filePicture(const std::string& path, glm::vec2 lo, glm::vec2 hi, ui::Icon fallback, uint32_t tint); // its picture in a box
    void fileHoverPreview(const std::string& path);   // the preview while the mouse rests on a file
    void fileDragSource(const std::string& path);     // a model or prefab dragged towards the scene view
    void fileMenuItems(const std::string& path);      // the right-click menu for the file's kind
    void fileTiles(const std::string& root, const std::vector<std::pair<std::string, bool>>& entries); // a folder as tiles
    void inspectFile(const std::string& path);        // the Inspector shows this file
    void folderMenuItems(const std::string& dir, bool onRow = true); // a right-click on a folder's row, or (onRow false) on the Project panel's empty space
    void duplicateInProject(const std::string& path); // a file or folder copied beside itself ("name copy"); one undo step
    bool fileInspector();                             // the Inspector on a file; false when none is picked
    std::string fileProjectRoot() const; // the open project's folder (KHY_PROJECT_DIR, else the game's)
    // The scenes (EditorScenesUi.cpp): File > New / Open / Save Scene, the scene's name in the menu bar and title.
    void sceneMenuItems();
    void sceneBadge();                 // the open scene's name in the menu bar, * when it has unsaved changes
    void scenePopups();                // the Save changes? and name popups, and the window's title
    void aboutPopup();                 // Help > About: logo, name, motto and version (EditorShellUi.cpp)
    void sceneRequest(const std::string& action, const std::string& target, bool keepStart = false); // "open", "new", "saveas"; keepStart: game.json's startScene stays
    void sceneRun();                   // the asked open, new or save as, now
    void sceneChangedUnderUs();        // another scene opened: the undo steps and the selection go
    // G899 Move into Scene (EditorScenesUi.cpp): a script's models and static boxes become the scene's own things (editor
    // copies: delete, move, swap and save them like anything placed here), and the script's own are baked away (unseen, no
    // collider, kept for the script). One undo step. What the script drives (moves, shows, animates), tilted boxes, glass,
    // other shapes and the game's C++ models stay with their maker; `note` says how many and why. Returns how many moved.
    size_t moveIntoScene(const std::vector<Item>& items, std::string* note);
    size_t moveScriptIntoScene(const std::string& file, std::string* note); // everything one script file ("town1.lua") made
    // "prefab:scene_box", made once: a white 1 m cube with a collider; another friction or bounce than the defaults (0.6, 0.1)
    // gets a prefab of its own ("scene_box_f20_b10": friction 0.2), so an icy box stays icy in the scene.
    std::string sceneBoxPrefab(float friction, float bounce, std::string* why);
    // "prefab:scene_light_...": a light prefab (its one part the light) per colour, strength, reach, shadows and falloff, made
    // once each: the scene's copies of a script's lights (light.point).
    std::string sceneLightPrefab(const Light& light, std::string* why);
    // Scenes as tabs over the Scene view (Kees 19 Dec 16:21 NL: "multiple tabs with multiple scenes open ... right click a
    // scene, open it in a new tab or open it in the current tab"): the world holds one scene at a time, so a tab is a
    // scene one click away; clicking it opens that scene (Save / Don't Save / Cancel first when this one has changes).
    void sceneTabs();                                            // the tab row in the Scene view panel (EditorScenesUi.cpp)
    void openSceneIn(const std::string& scene, bool newTab);     // open a scene in the current tab or in a new one
    std::string sceneViewTitle() const;                          // "Scene view [town1] *": the panel's tab names the open scene
    std::string projectSceneOf(const std::string& path) const;   // "town1" for <game>/scenes/town1.scene.json; "" for any other file
    void sceneTabsRemember();                                    // the tabs and recent scenes to <game>/.khy/scene_tabs.json
    void sceneTabsRecall();                                      // ... and back, once per game
    void gameLevelsItems();                                      // game.json "levels" as submenus: open, Play from here, built by
    void playFromLevel(const std::string& name);                 // play from one of them ("" = the game's usual start)
    std::string m_playLevel;                                     // the level Play starts in ("" = the game's usual start)
    std::vector<std::string> m_sceneTabs;                        // the scenes open as tabs, in their order
    std::vector<std::string> m_recentScenes;                     // the scenes opened last, newest first (File > Open Recent Scene)
    std::string m_sceneTabsGame;                                 // the game the tabs were read for
    bool m_sceneNewTab = false;                                  // the asked open goes into a tab of its own
    bool m_sceneRenamed = false; // Save Scene As: the open scene has another name, its things and undo steps are the same
    std::string m_sceneAction, m_sceneTarget, m_sceneProblem, m_scenePopup, m_sceneSeen, m_gameTitle, m_titleShown;
    bool m_sceneKeepStart = false; // the asked open leaves game.json's startScene alone (a Studio interaction scene is for trying, not the game's start)
    char m_sceneName[64] = {};
    void projectPanel(); // the Project panel: filesView in its own dockable window
    void searchView(const std::vector<Item>& items);
    void systemsView();
    void centre();     // the tabs and toolbar over the scene view, and the pages
    void welcomePage();
    void settingsPage();
    void projectsPage(); // every demo and game; double-click opens one (EditorProjectsUi.cpp, task 227)
    void codePage();
    // The Code tab (158-19): open a text file of the game in a tab (false: unreadable or not text), save the shown one, and whether any has unsaved edits.
    bool openCode(const std::string& path, std::string* error = nullptr);
    bool openCodeReadOnly(const std::string& path, std::string* error = nullptr); // shown, never saved (the engine's own source)
    // Opens a file by what it is: node graphs in the Graph tab, models, images and sounds in the Assets view (the browser is
    // filtered to its name), everything else as text in the Code tab. False when nothing could open it.
    bool openByKind(const std::string& path, std::string* error = nullptr);
    bool saveCode(std::string* message = nullptr);
    bool codeDirty() const;
    CodeState& code() const;
    // The UI tab (task 158-12, EditorUiTab.cpp): the game's RmlUi pages in a
    // viewport outline, their elements, styles and files; add, move, size, save.
    glm::vec4 uiTabViewport(const glm::vec4& area) const; // where the game draws in it
    void uiTabPage(const glm::vec4& area);
    void uiToolbar();
public:
    bool saveUi(std::string* message = nullptr); // the UI tab's changes into their .rml files
    void setGameUiShown(bool shown);             // "Show game UI" (UiModule::setHidden)
    // Whether the game's own UI is shown ("Show game UI").
    bool gameUiShown() const;
    // The pictures under a project's assets/ that the 2D tab's Tile picture offers (EditorTwoDTools.cpp). G78: read again
    // for another project, when the editor wrote files into it (m_projectFilesSerial: import, drop, + Add, Refresh), or
    // when asked (`again`: the list was opened, for a file copied in by hand). True when it read the folder.
    struct ProjectPictures {
        std::filesystem::path folder; // the project folder it last read
        uint32_t serial = ~0u;        // m_projectFilesSerial when it last read
        std::vector<std::string> files; // relative to the project folder, sorted
        int pick = -1;                  // the picked one in files, -1 for none
        // Reads assets/ again when needed (see above); the picked file stays picked by name. True when it read.
        bool refresh(const std::filesystem::path& project, uint32_t filesSerial, bool again = false);
    };
private:
    void graphPage();
    void graphAskOpen(); // save the changed graph before another is opened?
    void graphToolbar();
    void graphCanvas();
    void graphLuaPanel(float width);
    void graphIssueStrip();
    bool graphInspector(); // the inspector while the Graph tab shows: the picked node
    bool graphStep(const std::string& id);     // KHY_EDITOR_RUN steps for the graph view
    void graphVariablesUi(GraphViewState& g);  // the graph's variables: add, rename, retype, delete
    void graphBlockPinsUi(GraphViewState& g);  // the pins of the opened own block: add, rename, retype, delete
    void groupInspector(); // a group of one's own picked in the Scene tree: name, icon, id, script (158-40u)
    void gameSettingsInspector(); // the inspector with nothing picked: the game and its settings (tune.*, gap G6)
    void gameDataInspector();     // under it: the game's data/ files (data.*) as rows, one file at a time
    GraphViewState& graphView() const;
    void animationPanel();
    void applyTallPanel();
    void watchForAnimation(const std::string& name);
    void animList(float height);
    void animSide();
    bool animInspector(); // the picked state of the Animation panel
    AnimViewState& animView() const;
    void machinePanel();
    void effectsPanel(); // EditorEffectsUi.cpp
    void effectsTick();
    void soundGraphPanel(); // EditorSoundUi.cpp
    void soundGraphTick();
    void machineCanvas(float width);
    void machineSide();
    void machineDocStep(MachineViewState& v); // KHY_EDITOR_MACHINE_STEP
    bool machineUnsaved() const;            // the open saved machine holds changes
    bool machineSave(std::string* message); // writes it to its file (the Save button and Ctrl+S)
    void machineDocTick(); // once a frame: runs KHY_EDITOR_MACHINE_STEP
    void machineDocSide();    // a saved machine open for editing (158-36): Save, Revert, Undo, add a state or a transition
    void machineDocInspect(); // the picked state or transition of it: rename, animation, start state, delete
    bool machineInspector(); // the picked state or transition of the State Machine panel
    MachineViewState& machineView() const;
    void clipPanel();
    void clipFrame(); // the pick, the playhead and the pose on the character, every frame
    void clipList();
    void clipTimeline();
    void clipSide();
    bool clipInspector(); // the picked bone, fix or note of the clip viewer
    void inspectClip();
    bool clipOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the bones in the scene view; true: a click picked one
    // The view cube (Kees 9 Dec 21:43): the world's axes in the scene view's top-right corner; a click on one looks from
    // that side (front, back, left, right, top, bottom) in a flat, near-orthographic view. True: it took the click.
    bool viewCubeOverlay(gui::DrawList dl, const glm::mat4& view, const glm::vec4& rect);
    // G704: the boxes the game's own HUD draws inside `rect` (window points; text, pictures, bars, fields, boxes with
    // a background), read again every quarter second. Empty while the game UI is hidden or there is none.
    const std::vector<glm::vec4>& gameHudBoxes(const glm::vec4& rect);
    void loadClipEdits();
    // The project's clip edits as the game plays them (read on first use); null when there are none.
    std::shared_ptr<const AnimEdits> liveClipEdits();
    // Shows `clip` of `player` in the Clip Viewer, paused at `seconds`, with `bone` picked (its tip to aim when `aim`).
    void showClipsAt(const std::string& player, const std::string& clip, float seconds, const std::string& bone, bool aim);
    void setClipEdits(const AnimEdits& edits);
    void clipEditStep(const std::string& label, const AnimEdits& before); // live, and one undo step
    // The project's clip edits, read first if need be (the Clip Viewer's, which the Animation Studio's events lane edits too).
    const AnimEdits& clipEditsNow();
    // Changes one clip's edit with `apply` (its events kept sorted; a clip left with nothing is dropped): live, one undo step.
    void changeClipEdit(const std::string& clip, const std::string& label, const std::function<void(ClipEdit&)>& apply);
    void pickClip(int clip);
    void pickBone(int bone);
    void clipFrameBone(int bone); // G169: the camera flies to a bone of the Clip Viewer's character
    void clipLeftView();          // G169: the Clip Viewer no longer shown lets go of the pose and its bone overlay
    bool docsInTheMiddle() const; // G169: the Docs panel is docked in the game's own node (beside the Scene view)
    void docsToTheBottom();       // ... moved to the bottom panel (asked for in a view whose middle is a page or a tool)
    void addClipFix();
    // The turning handle on the picked bone (task 54): rings that turn it about its own axes, making or changing a fix.
    // The picked bone's handle (bone rotation): rings at its joint, or, aiming, a move handle at `tip` (the bone turns
    // about its joint to point at it). True: shown.
    bool clipBoneHandle(gui::DrawList dl, const glm::vec4& rect, const glm::mat4& boneWorld, const glm::vec3& tip);
    int clipFixHere(bool make);                         // the picked bone's fix whole at the frame shown, or -1 (make: add one)
    void clipWarpTab();                                  // the clip viewer's Warp tab (task 46b)
    void clipMatchTab();                                 // the clip viewer's Matching tab (task 46d)
    bool clipFindWarp();                                 // Find vault windows on the shown clip (and the step clip.warp=find)
    bool clipWarpStep(const std::string& arg);           // the step clip.warp=frontLedge:4-20 (pictures, tests): a window moved
    bool clipTurnStep(const std::string& arg);          // the step clip.turn=z:25 (pictures, tests): as a drag of the handle
    ClipViewState& clipView() const;
    void lookPanel();
    void lookGallery();
    void lookDome();
    void lookSun();
    void lookDay();
    void lookSide();
    void lookBeforeOff(); // the Lighting panel's "Before" off: the changed mood is back in the game
    void lookStep(const std::string& label, const Mood& before, const Mood& after);
    void lookFinish(const char* label, const Mood& start, const Mood& now, bool activated, bool released, bool changed);
    LookViewState& lookView() const;
    void lookMoodView();
    void weatherPanel();
    void wfcPanel(); // EditorWfcUi.cpp
    void worldBlueprintPanel(); // EditorWorldBlueprintUi.cpp
    // The City plans window (task 158-9b, EditorCityPlansUi.cpp): a BlueprintHost's buildings' inside walls from above.
    void cityPlansPanel();
    void cityPlansTick();
    void cityPlansStep(const std::string& cmd);
    bool cityPlansChange(int id, const std::string& key, blueprint::Change change);
    bool m_showCityPlans = false;
    std::shared_ptr<struct CityPlansState> m_cityPlans;
    bool m_showWorldBlueprint = false;
    void voxelsPanel(); // EditorVoxelUi.cpp
    void terrainPanel(); // EditorTerrainUi.cpp
    void terrainOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    ScriptTerrain* scriptTerrain() const;
    void terrainBegin(ScriptTerrain& st, float flattenHeight);
    void terrainDab(ScriptTerrain& st, const glm::vec3& at, float seconds);
    void terrainEnd(ScriptTerrain& st, const std::string& label = ""); // the stroke as one undo step ("" names it by the brush)
    // The Terrain row (19 Dec, Kees: "a script icon that says terrain ... adjust some parameters, the position, the size,
    // the mountains"). EditorTerrainUi.cpp.
    std::string terrainOwnerOf(uint32_t body) const; // the script that made the land whose ground `body` is ("" none)
    bool terrainScript(const Item& item, Item& script, std::string& tip) const; // the tree's script mark for that row
    void terrainInspector();                          // its generator's settings in the Inspector, and Make again
    bool terrainRemake(std::string* message = nullptr); // the land made again with the settings as they are now
    void terrainRemakeWhenDue();                      // a while after the last change, once the mouse is up
    // runCommand's terrain.set=size:300, terrain.clear=size|all, terrain.remake, terrain.brush=cuthole:x:z:radius[:strength
    // [:layer]] (one stroke, the brush's own code), terrain.save: the same as the row and the panel, for BUILD's checks.
    bool terrainStep(const std::string& step);
    void timelinePanel(); // EditorTimelineUi.cpp
    void timelineTick();
    ScriptTimeline* scriptTimelines() const;
    void timelineCommit(const char* label);
    void timelineRender(std::string* message);
    void behaviourPanel(); // EditorBehaviourUi.cpp
    void behaviourTick();
    ScriptBehavior* scriptBehaviors() const;
    void worldPanel(); // EditorWorldUi.cpp
    void worldTick();
    void worldStep(const std::string& step);
    ScriptWorld* scriptWorld() const;
    bool worldSave(std::string* message = nullptr);
    bool worldLoad(std::string* message = nullptr);
    void worldApply(); // a world a script just made gets this panel's work again: this session's, else the saved file's
    void worldKeep();  // remembers it for that
    bool worldBake(const std::string& name, float ratio);
    void worldShowHlod(const std::string& name, bool show);
    void worldEdit(const char* label, const std::function<void()>& change);
    void twodPanel(); // EditorTwoDUi.cpp
    bool twodTools(); // EditorTwoDTools.cpp: Tile picture, New tilemap and Dungeon sections (a game with no script can start here); true when it changed the maps
    void twodTick();
    void twodStep(const std::string& step);
    ScriptTwoD* scriptTwoD() const;
    void twodBegin();
    void twodCommit(const char* label);
    bool twodPaint(int x, int y, uint16_t tile);
    bool twodFill(int x, int y, uint16_t tile);
    bool twodRect(int x0, int y0, int x1, int y1, uint16_t tile);
    bool twodSave(std::string* message = nullptr);
    void cityPanel(); // EditorCityUi.cpp
    void cityTick();
    void cityCommit(const char* label);
    void cityStep(const std::string& step);
    void behaviourRename(const std::vector<int>& path, const std::string& name);
    void behaviourBlackboardStep(const std::string& key, const std::optional<ai::Blackboard::Value>& before, const std::optional<ai::Blackboard::Value>& after);
    void eventsPanel(); // EditorEventsUi.cpp
    void lodPanel(); // EditorLodUi.cpp
    void pathTracePanel(); // EditorPathTraceUi.cpp (task 68b): the path-traced reference view
    bool showPathTrace();  // opens the Path traced panel
    bool togglePathTrace(); // the reference view on or off; true when it is on now
    // code.waitServer (pictures, task 52): the timed KHY_EDITOR_RUN steps wait (their frames stop counting) until the
    // open file's language server has loaded, at most two minutes. Steady-clock milliseconds when it began, -1 none.
    int64_t m_stepWaitSince = -1;
    void lodBuildPicked();    // lod.build: the picked model's levels now (task 125)
    bool lodBakePickedCard(); // lod.bakeCard: its impostor card into <game>/impostors, used at once
    std::string m_lodNote;    // what the last bake said
    void kitPanel(); // EditorKitUi.cpp
    void dependenciesPanel(); // EditorDependenciesUi.cpp
    void processPanel();      // EditorProcessUi.cpp
    void lodOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // each model's level over it
    void pathTraceOverlay(gui::DrawList dl, const glm::vec4& rect); // "Path traced  n / N samples" while the reference view is on
    void ragdollPanel(); // EditorRagdollUi.cpp
    void weaponStylePanel(); // EditorWeaponStyleUi.cpp
    void turnPreview(const std::string& path, const std::function<ModelLoadOptions()>& options, float maxFonts = 24.0f); // EditorFilesUi.cpp
    void assetStudioPanel(); // EditorAssetStudioUi.cpp: the Assets view's middle (the browser and the picked model)
    void proceduralAnimPanel(); // EditorProceduralAnimUi.cpp: the body's layers over the clip, their settings and code
    void weaponStyleLook(uint32_t body, bool hands); // the scene camera on a fighter's hands, or on all of it
    bool weaponStyleDirty() const;           // the shown style changed since its last save
    bool weaponStyleSave(std::string* message); // writes it (the Save button and Ctrl+S)
    bool weaponStyleCheck(); // weaponstyles.check: a hand pose and a moved joint measured on the drawn bones (a paused game too)
    void weaponStyleOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the picked point marked in the scene
    WfcViewState& wfcView() const;
    void weatherSide();
    void weatherSample(); // the live graphs' history, every frame
    WeatherViewState& weatherView() const;
    void lightsPanel();
    void giPanel();
    // The Lights view's lamp reach, the Bounce light view's probes and portals, in the scene view.
    void lookOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    LightsViewState& lightsView() const;
    void clothPanel();
    void zonesPanel();
    void zonesOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // every trigger area as lines in the scene view
    void zonesStep(ZonesViewState& v, ScriptModule& scripts); // KHY_EDITOR_ZONES_STEP (EditorZonesUi.cpp)
    ZonesViewState& zonesView() const;
    bool zonesDirty() const;
    void zonesTouch(const char* label); // before a change to the zones: remembers them; the undo step is made once it is over
    void zonesFlush();                   // makes that step (a drag or a typed word is one step)
    bool saveZones(std::string* message = nullptr);
    void wiresPanel();
    // View > Surf spot (G369): a game's surf spot edited live, saved to surf/<name>.surf.json, with a preview.
    void surfPanel();
    // Opens the surf view.
    void showSurf();
    // The surf view's state.
    SurfViewState& surfView() const;
    // View > House kit (G433): the engine's house generator (khy/HouseKit.h): its parameters, a plan per storey, the
    // livable check; saved to houses/<name>.house.json for house.plan{file = "<name>"}.
    void housePanel();
    // The Town layout panel (EditorTownUi.cpp): a layout file's lots (the houses' plan, seed and place) edited, their
    // ground drawn in the scene view (a click there picks one; true: the click was taken) and moved by the scene's gizmo.
    void townPanel();
    bool townOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the lots' grounds; true: a click picked one
    TownViewState& townView() const;       // the panel's state, made on first use
    bool townUnsaved() const;              // the open layout's lots differ from its file
    bool townSave(std::string* message);   // writes them (the Save button and Ctrl+S)
    void townStep(const std::string& label, const std::string& before); // one undo step: the lots before (as text) and now
    // The Paths panel (EditorPathsUi.cpp, G781, docs/PATHS.md): roads and tracks drawn as curves over the scene (click the
    // ground to add points; drag points, handles and width knobs), baked into road models with their own colliders. The
    // paths are kept beside the scene (paths/<scene>.paths.json, khy/Spline.h) and read again when another scene opens.
    void pathsPanel();
    void pathsTick();                     // once a frame: the open scene's paths read when it changed; KHY_EDITOR_PATHS_STEP
    bool pathsOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the paths drawn; true: a press was theirs
    PathsViewState& pathsView() const;    // the panel's state, made on first use
    void pathsSync();                     // reads the open scene's paths when the scene is not the one read
    std::string pathsSceneName() const;   // the open scene ("" the game's own world)
    void pathsStep(const std::string& label, const std::string& before); // one undo step: every path before (as text) and now
    void pathsStepRun(PathsViewState& v); // KHY_EDITOR_PATHS_STEP: one step every 60 frames (proof runs)
    bool pathsDirty() const;              // drawn since the last read or save
    bool savePaths(std::string* message = nullptr); // writes them beside the open scene (Save does it too)
    void pathsSceneSavedAs(const std::string& scene); // Save Scene As: the new scene takes the paths along
    bool pathPointPicked() const;         // a path's point is picked (Del deletes it)
    bool deletePathPoint();               // that point out of its path, one undo step
    void showPaths();                     // opens View > Paths
    void startPathAt(const glm::vec3& at); // the ground's right-click > Start a path here: a new path with its first point there
    bool bakePathRoad(size_t index, std::string* message = nullptr); // Bake road: the path's road mesh placed in the scene, solid
    // Bake all roads: the paths' roads together, so where two meet the narrower one gives way (no overlap, no z-fight).
    bool bakePathRoads(const std::vector<size_t>& which, std::string* message = nullptr);
    // A row of props along a path (Along it): copies of the row's asset placed as ordinary scene models, the row's earlier
    // copies swapped out; remove = only take them away. One undo step.
    bool placePathProps(size_t path, size_t row, bool remove, std::string* message = nullptr);
    // What stands still under (x, z) (khy::GroundHeight): ground, box roads and floors, for baked roads and props.
    std::function<bool(float, float, float&)> pathGround() const;
    bool levelGroundUnderPath(size_t index, std::string* message = nullptr); // the land under it made flat across (a terrain edit)
    // Opens View > House kit.
    void showHouse();
    // The House kit panel's state.
    HouseViewState& houseView() const;
    // KHY_EDITOR_RUN steps for the House kit's changes by hand: house.pick=storey:a:b, house.grow=a|b, house.open, house.close,
    // house.door, house.nodoor, house.kind=k, house.undo (EditorHouseUi.cpp).
    bool houseStep(const std::string& id);
    void wiresOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // each wire as a line between its things in the scene view
    void wiresStep(WiresViewState& v, ScriptModule& scripts); // KHY_EDITOR_WIRES_STEP (EditorWiresUi.cpp)
    WiresViewState& wiresView() const;
    bool wiresDirty() const;
    void wiresTouch(const char* label); // as zonesTouch, for the wires
    void wiresFlush();
    bool saveWires(std::string* message = nullptr);
    void levelPanel();
    void healthPanel();
    // KHY_EDITOR_RUN steps of the two panels: health.open=H030, history.file=, history.restore=.
    bool projectStep(const std::string& id);
    void historyPanel();
    // Puts a file back as one kept version was; one undo step. False (and why in the status) when it cannot.
    bool restoreVersion(const project::snapshots::Version& v);
    /// Brings one thing the file had (a placed model, a light) back into it; one undo step (History panel, task 233).
    bool restoreThing(const std::string& relative, const std::string& pointer, const std::string& fromTime = {});
    void syncSceneFiles(); // writes the scene files after a restore so they match the project
    void fixProjectIds(); // Project Health's Fix ids: gives missing or doubled ids new ones
    /// Puts the project's text files back to a saved restore point; one undo step.
    bool restoreProjectPoint(const std::string& pointId);
    // The file open in the Code tab ('' when none).
    std::string currentCodeFile();
    void levelStep(LevelViewState& v); // KHY_EDITOR_LEVEL_STEP (EditorLevelUi.cpp)
    LevelViewState& levelView() const;
    // Opens the game's levels/<name>.level.json in the Level panel (shown and brought to the front): a level picked in
    // the Project panel or the scene tree's level list (G549).
    void openLevel(const std::string& name);
    // The Code view's own text size, a step up or down (0: back to 100%), kept in the editor settings (G546).
    void codeZoomBy(float step);
    bool levelDirty() const;
    bool saveLevel(std::string* message = nullptr);
    bool importLevelMap(const std::string& path);
    // The Level panel's Bake mesh: the level joined and cut (khy::bakeLevel) written to <game>/levels/<name>.obj.
    bool bakeLevelMesh(std::string* message = nullptr);
    // G934 Bake into scene: Bake mesh, then the open scene gets the baked model where the brushes stand (a placed model
    // named "Level <name>", solid with its exact shape in interactions.json), replacing the copy an earlier bake put there.
    bool bakeLevelIntoScene(std::string* message = nullptr);
    void thingsPanel();
    void thingsStep(ThingsViewState& v, ScriptModule& scripts); // KHY_EDITOR_THINGS_STEP (EditorThingsUi.cpp)
    ThingsViewState& thingsView() const;
    bool thingsDirty() const;
    bool saveThings(std::string* message = nullptr);
    void docsPanel();
    void docsStep(DocsViewState& d); // KHY_EDITOR_DOCS_STEP (EditorDocsUi.cpp)
    DocsViewState& docsView() const;
    std::string graphSelectedName() const; // the picked node's function or hook ("play.ragdoll", "Hit"), "" for none (EditorGraphUi.cpp)
    bool graphPick(const std::string& text); // picks the first node whose type holds `text` (pictures and tests); false if none
    void crowdPanel();
    void crowdOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the picked crowd's agents, path and places in the scene view
    void crowdStep(CrowdViewState& c, const std::vector<uint32_t>& ids); // KHY_EDITOR_CROWD_STEP (EditorCrowdUi.cpp)
    CrowdViewState& crowdView() const;
    void hairPanel();
    void hairOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // the picked hair's strands in the scene view
    void hairStep(HairViewState& c, const std::string& key, const std::string& label, RigidWorld& world, uint32_t id); // KHY_EDITOR_HAIR_STEP (EditorHairUi.cpp)
    void clothStep(ClothViewState& c, const std::string& key, const std::string& label, RigidWorld& world, uint32_t id); // KHY_EDITOR_CLOTH_STEP (EditorClothUi.cpp)
    void clothOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // pins, seams, clipping in the scene view
    ClothViewState& clothView() const;
    HairViewState& hairView() const;
    // The Lighting panel's view in front while it shows (-1 when it doesn't).
    int lookViewShown() const;
    // Picks the scene row of this kind (Item::Kind) and id, as a click in the scene tree does.
    void pickInScene(int kind, uint32_t id);
    // Effects, particle pools, sounds, scripts and events (EditorWatchUi.cpp, task 158).
    WatchViewState& watchView() const;
    void watchRefresh();                        // once a frame, while open: what the rows below read
    void watchItems(std::vector<Item>& out) const;
    void watchProps(const Item& item, std::vector<editor::Prop>& out) const;
    bool watchBounds(const Item& item, glm::vec3& lo, glm::vec3& hi) const;
    void watchOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    const Item* watchPick(const std::vector<Item>& items, const glm::mat4& viewProj, const glm::vec4& rect, float x, float y, float radius) const;
    void watchInspectorExtras(const Item& item); // buttons under the properties: stop, play again, open the script
    void breakableBakeExtras(const Item& item); // a Jolt breakable's row: Bake wreck, Put to sleep, Load baked (G331)
    // Joints in the scene (EditorJointGizmos.cpp): a picked structure's joints as markers, a click picks one, the Inspector
    // says what it is and lets it go. jointPartAt narrows them to the piece a click hit.
    bool jointTarget(RigidBreakables*& rb, uint32_t& object) const;
    // Picks the structure part under that scene view point for the joint tools.
    void jointPartAt(float x, float y);
    bool jointPieceAt(float x, float y, uint32_t& part, glm::vec3& point) const; // the structure's part under a screen point
    bool jointAddClick(float x, float y); // Add a joint: a click on the first part, then on the part to tie it to
    // Draws the picked structure's joints over the scene view.
    void jointOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    // The Inspector's section for the picked joint.
    void jointInspector();
    // E9 scene cameras (EditorInspector.cpp): a placed model made by + Add > Camera (its prefab has a "view" part), or the one
    // the game looks from now; its Look through it / Move it to the view buttons; the game camera's "Make a scene camera here".
    bool isSceneCamera(uint32_t instance) const;
    void sceneCameraExtras(const Item& item);
    // Puts camera `instance` so its view is at `eye` looking along `forward` (turn + pitch), one undo step.
    void aimSceneCamera(uint32_t instance, const glm::vec3& eye, const glm::vec3& forward, float fovDegrees, const char* what);
    void demoSettingsPanel();                    // the demo's own settings panel (DemoPanelModule), as editor rows
    // Writes the effects changed in the inspector to `file` (ParticleLibrary::setEdits' form), merged with what it has.
    bool saveEffectEdits(const std::filesystem::path& file, std::string* message = nullptr);
    bool effectEditsUnsaved() const; // effects whose numbers were changed in the inspector, not saved yet
    void problemsPanel();
    void outputPanel();
    void palette(const std::vector<Item>& items);
    // Search Everything (158-40i, docs/EDITOR.md "Search everything"): one fuzzy search over the commands, every named
    // control and section of every panel and setting (EditorSearchIndex.inc), the scene, every file of the game, the
    // Lua API, the cookbook and the manual's pages and headings. Picking a hit goes there: runs the command, opens the
    // panel and outlines the control (ui::reveal), picks the node, opens the file, the docs or the manual page.
    struct SearchHit {
        std::string group;      // "Commands", "Settings and controls", "Scene", "Files", "Lua API", "Cookbook", "Manual"
        ui::Icon icon;
        std::string text, right, tip;
        ui::Colour tint = ui::Colour::Orange;
        int score = 0;
        bool enabled = true;
        std::function<void()> run;
    };
    std::vector<SearchHit> searchEverything(const std::string& query, const std::vector<Item>& items, size_t perGroup);
    std::vector<std::string> m_searchFiles; // every file of the game's folder, listed when a search starts
    double m_lastShift = -1.0;              // Shift twice opens Search Everything (IntelliJ's Search Everywhere)
    void pollProblems();
    void keepPrefs();
    void togglePanelArea();
    void focusWindow(const char* id);
    bool selectable(const Item& item) const;
    void inspectorPanel();
    void defaultLayout(unsigned dockId);
    // Keeps the side bar, the inspector and the bottom panel at their shares
    // of the window (Prefs::panelLeft...), so a narrow window still has a
    // usable game view (task 150, editor::fitPanels).
    void fitPanelsToWindow();
    // View > Show Problems (Ctrl+Shift+M): a panel floating over the Problems tab goes in with it as a tab (b44 mouse
    // test: the Scripts (Lua) panel lay over Problems after Play and F2, and Ctrl+Shift+M could not bring it forward).
    void uncoverProblems();
    // G88: a panel docked in the side bar's column (the Project panel) or the inspector's (the Assistant) hides with
    // that side, so hiding the side bar or the inspector gives the whole column to the main view. A floating panel,
    // or one the person docked elsewhere, stays. `column` is kSideBar or kInspector; its column is remembered while
    // it shows (a hidden window's dock can't be asked).
    bool hiddenWithColumn(const char* panel, const char* column, bool columnShown);
    // Draws properties in sections (EditorInspector.cpp), with undo steps
    // named "<what>: <property>". True when one changed this frame.
    bool propertyGrid(const std::vector<editor::Prop>& props, const std::string& what);
    void shortcuts();
    void bindLua();
    // Where the thing placed under this key is now, whichever copy that is; as saved when it is not in the world, nothing when it is gone.
    std::optional<PlacedOverride> placementNow(const std::string& key);
    void applyPlacement(const std::string& key, const PlacedOverride& p);
    // A group row of the Scene tree: its eye, padlock and move handle act on every model in it.
    bool groupAllHidden(const std::vector<uint32_t>& members) const;
    bool groupAllLocked(const std::vector<uint32_t>& members) const; // every model of the group is locked
    void setGroupHidden(const std::vector<uint32_t>& members, bool hidden); // the group row's eye: every model in it
    void setGroupLocked(const std::vector<uint32_t>& members, bool locked); // the group row's padlock: every model in it
    void applyLight(const std::string& key, const LightOverride& o);
    // The scene view (EditorViewport.cpp).
    struct GizmoTarget {
        glm::mat4 matrix{1.0f};
        std::function<void(const glm::mat4&)> set;
        unsigned allowed = 0;  // gui::gizmo:: bits it can take
        unsigned fallback = 0; // what to show when the tool's own can't be used
        std::string label;     // the undo step's name
        // Optional: the undo step as the target's own saved state, not its world matrix (a held item's place in its
        // slot, which an animated parent would shift between the drag and a redo: BUILD 2026-11-30).
        std::function<std::string()> save;
        std::function<void(const std::string&)> load;
    };
    bool gizmoTarget(const Item& item, GizmoTarget& out);
    // Corner snapping (row 16, the toolbar's corner toggle): moves `m`, model `id`'s new matrix from the move handle, so
    // its nearest box corner lands on a corner of another shown model close by; true when it did (m_cornerAt says where).
    bool snapCorners(uint32_t id, glm::mat4& m);
    glm::vec3 m_cornerAt{0.0f}; // where the last snap landed, drawn while the drag goes on
    // Isolate (G923: H over the view, or the right-click menu): only the picked things are drawn and picked, so a chair in
    // a house can be seen and worked on. The editor's picture only: physics, Play and Save see everything as it was.
    void setIsolated(bool on);
    void isolateTick();                       // while isolated: copies made since are left out too
    bool isolateKeeps(const Item& item) const; // drawn and picked while isolated
    bool m_isolated = false;
    // The settle check (G924, right-click > Find overlapping things, or the command scene.overlaps): props and breakables placed into each other, which burst
    // apart on Play; picks the first pair's moving one and lists them all in the log. False when none.
    bool findOverlaps();
    // The bodies the settle check looks at (not the land, a terrain's chunks or bodies taken out): their boxes and ids.
    void overlapCandidates(std::vector<OverlapBox>& boxes, std::vector<uint32_t>& ids) const;
    // Each body's Scene tree row (a breakable's piece: its breakable's row), for the bodies in `ids` that have one.
    std::unordered_map<uint32_t, Item> overlapRows(const std::vector<uint32_t>& ids);
    // Ease apart (Kees 19 Dec, a gentle settle; right-click > Ease overlapping things apart, or scene.easeApart): moves the
    // overlapping props and breakables just out of each other the shallow way, one undo step. False when nothing moved.
    bool easeOverlapsApart();
    std::set<uint32_t> m_isolateModels, m_isolateBodies, m_isolateBreakables; // what stays
    std::map<uint32_t, float> m_isolateFaded; // the models left out, with the sight opacity each had (put back after)
    uint32_t m_makeGround = 0; // row 35: Kind > Static ground picked on this model; its Physics section makes it a fitted box
    bool m_cornerSnapped = false; // the drag this frame landed on a corner
    bool groupGizmo(GizmoTarget& out); // the picked group (m_inspectGroup)
    // A group holds models and script lights (light.point's group=, or Put in group on a light's row; 19 Dec: a lamp and its
    // lights move, hide, lock and delete as one). Everything in `group` or a group inside it, as Scene tree items.
    std::vector<Item> groupMembers(const std::string& group);
    std::vector<Item> groupLights(const std::string& group); // only its lights
    void setLightGroup(uint32_t slot, const std::string& group); // a script light's group, one undo step, kept by Save
    bool deleteGroup(const std::string& group);                // Del on a picked group: all in it, one undo step
    bool townLotGizmo(GizmoTarget& out); // the Town layout panel's picked lot: moved and turned about up (EditorTownUi.cpp)
    bool pathPointGizmo(GizmoTarget& out); // the Paths panel's picked point: moved (EditorPathsUi.cpp, G781)
    bool weaponStyleGizmo(GizmoTarget& out); // the scene's gizmo on the point the view picked (a hand, a hand bone)
    bool watchGizmo(const Item& item, GizmoTarget& out); // an emitter or a sound: move it (live)
    bool claimEvent(const InputEvent& e);
    HeldKeys m_heldKeys; // keys held, from their events: input tapes' keys too, which SDL_GetKeyboardState never sees
    void updateFlight(float dt);
    void startFlying();
    void stopFlying();
    void sceneOverlay();
    void sceneToolbar();
    // The scene toolbar's Camera settings button and its popup (G1018): view distance, flying and turning speed, wheel zoom step, snappy or smooth.
    void cameraSettings();
    bool viewMatrices(glm::mat4& view, glm::mat4& proj) const; // the camera drawn this frame, proj as the engine's (Vulkan Y)

    Application* m_app = nullptr;
    bool m_open = false;
    bool m_debugWasVisible = false; // the developer panels before the editor opened (restored when it closes)
    bool m_showInspector = true;
    bool m_layoutChecked = false, m_resetLayout = false, m_menuHooked = false, m_luaBound = false;
    ScreenRect m_sceneRect; // the scene view in the frame's pixels (the game's area), set by centre()
    bool m_shellHooked = false; // the game's menu steps aside while the editor is open (GameShellModule::hidden)
    bool m_openAtStart = false; // KHY_EDITOR=1: open on the first frame, after every init (a demo panel hides the developer UI in its own init)
    char m_layoutName[48] = {};
    char m_newScript[64] = {};       // the Project panel's New script: its name
    char m_newFolder[64] = {};       // the Project panel's New Folder: its name
    std::string m_newFolderIn;       // ... and the folder it goes in
    std::string m_filePopup;         // a popup a right-click menu asked for, opened by the panel next frame ("newScript", "newFolder")
    std::string m_fileDelete;        // the file the Delete popup asks about (G100)
    std::string m_fileRename;        // the file or folder the Rename popup renames (F2 or right-click > Rename)
    char m_fileNewName[128] = {};    // ... its new name as typed
    bool moveProjectFile(const std::filesystem::path& from, const std::filesystem::path& to); // renameFile and its undo: open tabs follow
    void renameFile(const std::string& path, const std::string& newName); // its .meta moves along; one undo step
    void deleteFileToTrash(const std::string& path); // moves it to <project>/.khy/trash, one undo step (G100)
    std::string m_newScriptProblem;  // why it could not be made
    char m_kitTitle[64] = {};        // File > Export as Starter Kit: its name
    char m_kitDescription[256] = {}; // and what it starts a game with
    std::string m_kitReplace;        // the kit folder the next Export kit click replaces (asked once)
    int m_openFrames = 0;
    UndoStack m_undo;
    mutable Mood m_moodOriginal;     // the mood as first seen: what the inspector's reset arrows go back to
    editor::PropValue m_propBefore;  // the property being dragged, as it was when grabbed (its undo step's "before")
    std::string m_propWatchKey;      // the property last changed here, watched for a few frames ...
    editor::PropValue m_propWatchValue; // ... for the value it was given ...
    int m_propWatchUntil = 0;        // ... until this frame
    std::string m_propFought;        // a property the running game set back: its row says so (b56 sweep: the camera)
    bool m_moodEdited = false;       // the mood changed since the last save
    std::string m_status;            // the last save's result, shown in the menu bar
    editor::DataEditor m_dataEditor;       // the Game data section's open file (khy/EditorData.h)
    std::vector<editor::Prop> m_dataProps; // its rows, made again when the file opens or is read again
    std::string m_dataPick;                // the data file picked there ("" none yet: the first)
    float m_statusUntil = 0.0f;
    // The frame a panel's canvas (State Machine, Graph, Builder) last had the mouse or focus: F then fits that canvas
    // instead of flying the scene camera to the pick (pass 2026-11-29: the scene view took every F).
    int m_frameKeyClaimed = -10;
    // The scene's edit keys work whatever panel is up. A panel that answers one of them itself says so each frame while it
    // has the keyboard (or the mouse is over its canvas), and the scene leaves that key alone: one press of Delete in the
    // Node Graph also deleted the thing still picked in the scene (code review R34).
    struct EditKeys {
        static constexpr unsigned Delete = 1, Undo = 2, Save = 4, Copies = 8; // Undo: and redo; Copies: duplicate, cut, copy, paste
        static constexpr unsigned Things = Delete | Copies, All = Delete | Undo | Save | Copies;
    };
    unsigned m_editKeysClaimed = 0;
    int m_editKeysFrame = -10;
    void claimEditKeys(unsigned keys);             // EditKeys::..., for this frame
    bool editKeysClaimed(unsigned keys) const;     // a panel took one of them this frame or the last
    void claimFrameKey();
    float m_statusSeenUntil = -1.0f; // m_statusUntil as noteStatus() last saw it: a change is a new note
    std::string m_statusSeenText;
    uint32_t m_statusSerial = 0, m_toastSerial = 0;
    std::string m_toastText;
    std::vector<std::string> m_notes;
    void trackNotes();
    uint64_t m_statusToastSerial = 0; // toast(): one more each time m_status is shown anew
    float m_toastSeenUntil = 0.0f;
    bool m_codeFirstOpenDone = false; // codePage: main.lua opened the first time the Code view shows
    Item m_selected;
    bool m_hasSelection = false;
    char m_filter[64] = {};

    // The shell.
    editor::Prefs m_prefs;
    editor::Commands m_commands;
    bool m_commandsMade = false;
    Tab m_tab = Tab::Scene;
    Tab m_lastTab = Tab::Scene;           // m_tab as syncView() last saw it: a change from elsewhere (openCode) picks the view
    Workspace m_view = Workspace::Scene;
    std::string m_middle[size_t(Workspace::Count)]; // the tool each view's middle shows ("" its own page)
    std::vector<Module*> m_viewHidden;    // module panels the view hid, shown again in a view that has them
    struct ViewWindow;                    // EditorViews.cpp: which window belongs to which view
    static std::span<const ViewWindow> viewWindows();
    static void viewTabTips(); // each view panel's tab tooltip from its row in viewWindows()
    void bottomPanelsOutOfTheMiddle(); // G348: a view's bottom panel an old layout left in the middle node goes to the bottom
    void rememberPanels();     // which view windows are open, into m_prefs.panels (kept in prefs.json)
    void restorePanels();      // and back, at the first frame
    void loadPrefsOnce();      // prefs.json and the open panels it keeps, read once: before the KHY_EDITOR_* start hooks open theirs
    bool m_prefsLoaded = false; // loadPrefsOnce() ran
    void syncView();                      // once a frame, before the panels
    void viewPanels();                    // the bottom windows of the view
    // Draws one part of the editor. An error in it (a wrong value in a project file) closes that part and says so; the rest goes on.
    bool drawPart(const std::string& part, const std::function<void()>& draw, bool* shown = nullptr);
    std::string m_partError;              // drawPart()'s last error, so one that comes back every frame is logged once
    void viewTools();                     // the side bar of Graph and Procedural: their tools
    bool viewStrip();                     // the strip over the middle for Code, Graph and Procedural; false: not drawn
    void toolPage(const glm::vec4& area); // a Graph or Procedural tool filling the middle (x, y, width, height)
    void stageLine(const glm::vec4& page, float toolWidth); // the line between a tool and its stage (Animation, Assets), dragged
    bool stageView() const; // the middle is a tool beside the stage (the game): the Animation and Assets views
    void codeTabs();                      // the open files as tabs (EditorCodeUi.cpp)
    void codeStatus();                    // the Code view's part of the status bar
    // The Material Editor (EditorMaterialUi.cpp, docs/EDITOR.md "The Material Editor"): its panel and tabs, and the
    // ways in (the Inspector's and Project's "Edit materials", the "Made of" rows' "Edit material").
    void materialsPanel();
    void materialsTab();
    void shadersTab();
    void materialModelProps(uint32_t model, int index, std::vector<editor::Prop>& out);
    void materialLibraryProps(const std::string& made, std::vector<editor::Prop>& out);
    bool m_showMaterials = false;
public:
    void editMaterialsOf(uint32_t model, int material = 0); // the Material Editor on a loaded model's material (ModelModule::ModelId)
    void editLibraryMaterial(const std::string& id);   // the Material Editor on a library material (khy/MaterialLibrary.h)
    bool editMaterialsOfFile(const std::string& path); // loads the model file and opens its first material; false when it won't load
    // Writes the Material Editor's changes (model_materials.json, materials.json); false with `why`.
    bool saveMaterials(std::string* why = nullptr);
    // Bakes a material graph (materials/<name>.matgraph.json) to its maps (materials/<name>/) and puts them on a model's
    // material: albedo, normal, roughness, metallic and emission, with the multipliers set so the maps show as baked.
    // One undo step; Save keeps it in model_materials.json. False with `why`. `size`: the maps' side in pixels.
    void materialGraphBakeRow(uint32_t model, int index); // the Material Editor's "From a graph" line
    bool bakeGraphOntoMaterial(uint32_t model, int index, const std::string& graphFile, int size, std::string* why = nullptr);
    bool materialsUnsaved() const;
private:
    void assetPanel();                    // the Assets view's picked model: file, definition, forward, grips (EditorAssetUi.cpp)
    void assetOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // its own axes as arrows in the scene
    bool m_showAsset = true;
    // Test and picture steps (KHY_EDITOR_RUN "asset.forward=+y", "asset.up=+z", "asset.addGrip") on the picked model.
    bool assetStep(const std::string& step, const std::string& arg);
    // Guided hints (EditorHintsUi.cpp, khy/EditorHints.h): "This character has no collider" with one button that fixes it,
    // over the inspector and the Asset panel. runHint: what a hint's button does ("collider", "grip", "forward").
    void hintsBar(const Item& item);
    bool runHint(const std::string& id);
    // A model with bones that no character controller carries (player false), or the one a controller carries (player
    // true): the first by instance id, for KHY_EDITOR_SELECT=@character / @player (EditorHintsUi.cpp).
    [[nodiscard]] std::optional<uint32_t> findCharacter(bool player);
    double m_lastClickAt = -1.0;          // a second click on the same model soon after: a double-click (opens the Assets view)
    uint32_t m_lastClickModel = 0;
    bool m_showProblems = true, m_showOutput = true;
    // The note a new error shows (errorToast).
    uint32_t m_toastSeenErrors = 0, m_toastNew = 0;
    double m_toastUntil = 0.0;
    void errorToast(uint32_t errors);
    std::vector<Module*> m_hiddenPanels; // module panels Ctrl+J hid, shown again by the next Ctrl+J
    std::set<std::string> m_collapsed;   // scene tree nodes closed by hand, by their path
    std::set<std::string> m_openFolders; // scene tree folders (groups) opened by hand: folders start closed
    // The pick the scene tree last showed: a new one (picked in the scene view
    // or anywhere else) opens its groups, scrolls to it and flashes it.
    bool m_treeSeen = false;
    Item::Kind m_treeSeenKind = Item::Kind::Camera;
    uint32_t m_treeSeenId = 0;
    double m_treeFlashUntil = 0.0;
    int m_treeRevealLeft = 0; // frames the tree still scrolls the new pick to its middle
    bool m_treeKeyStep = false; // the pick came from Up/Down in the tree: scroll only to keep it in view, not to the middle
    char m_newGroup[64] = {};
    char m_levelNewProp[48] = {}; // the Level panel's new entity value name
    // Files a model under a group in the scene tree (ModelModule::setGroup), one
    // undo step; for a model a script placed it is kept by Save.
    void setModelGroup(uint32_t instance, const std::string& group);
    void groupPicked(const Item& clicked, const std::string& group); // every picked model when `clicked` is one of them, one undo step
    // E10: hangs `child` under `parent` (0 takes it off), one undo step, kept by Save. False (with m_status saying why)
    // for a model C++ placed or a loop.
    bool setModelParent(uint32_t child, uint32_t parent);
    // The Scene tree's own names and groups (Kees 2026-11-24): F2 or double-click renames, groups get an id, an icon
    // and a script. Each is one undo step; Save keeps them in editor_placed.json for models a script or the editor placed.
    void setModelName(uint32_t instance, const std::string& name);
    void renameGroup(const std::string& from, const std::string& to);
    void setGroupIcon(const std::string& path, const std::string& icon);
    std::string groupId(const std::string& path);           // made on first use: 16 hex digits that stay when it is renamed
    std::string attachGroupScript(const std::string& path); // makes scripts/group_<name>.lua if needed; its path in the game
    void startRename(const Item* item, const std::string& groupPath, const std::string& now);
    Item m_renameItem{};
    bool m_renaming = false;
    bool m_treeFocused = false; // the Scene tree has the keyboard: F2 renames instead of hiding the editor
    Item m_treeAnchor;          // the Scene tree row a Shift+Up/Down pick grows from (the last row picked by a plain or Ctrl click or arrow)
    bool m_hasTreeAnchor = false; // m_treeAnchor is set
    bool m_filterTyping = false;  // the Scene tree's filter field had the keyboard last frame: Ctrl+Z / Ctrl+Y there are the scene's (shortcuts())
    void treeArrowKeys();         // Up/Down move the Scene tree's pick a row, Shift+Up/Down grow or shrink it from m_treeAnchor
    bool m_filesFocused = false; // the Files panel has the keyboard: F2 renames the picked file
    bool m_fileInspectorFocused = false; // ... or the Inspector showing that file has it (a click on a file moves the keyboard there)
    // F2 has one meaning per press, decided once in onInput: rename (the tree or the Inspector had the keyboard and a
    // model is picked) or show/hide the editor. The tree and the Inspector start a rename only from this, never from
    // the key itself, so the press that hides or shows the editor can not also open a rename box (mouse tests, b43).
    bool m_f2Rename = false;
    bool m_renameFocus = false;
    std::string m_renameGroup; // a group being renamed ("" : an item)
    char m_renameBuf[128] = {};
    // The padlock beside the eye: a locked model or light stays where it is
    // (no pick in the view, no handles); one undo step, kept by Save.
    // lockKey is "" for what can't be locked (bodies, effects, a model no script or editor placed).
    std::string lockKey(const Item& item) const;
    // Every Scene tree row has the eye and the padlock (Kees 2026-11-29: "I should be able to lock anything I want").
    // Rows with no saved state of their own (a physics body, a module's mesh, a portal...) are locked or hidden in the
    // editor for this run: not picked in the view, not outlined; the game itself is untouched. These say which kinds.
    static bool kindHasEye(Item::Kind kind);
    static bool kindHasLock(Item::Kind kind);
    std::set<std::pair<int, uint32_t>> m_editorLocked, m_editorHidden; // (kind, id)
    mutable std::unordered_map<uint32_t, uint32_t> m_bodyNumber; // a body's row number ("Body 7"), given once (buildOutline)
    mutable uint32_t m_bodyNumberLast = 0;                       // the last number given
    void paintGaps();
    // G284 (Kees 4 Dec: every panel went black, only the side bar left): logs the editor's state once when no panel but the
    // side bar has drawn for two seconds, so the fault can be read if it comes back.
    void watchLostPanels();
    int m_lostPanelFrames = 0;     // frames in a row with no panel drawn but the side bar (watchLostPanels)
    bool m_layoutHeld = false;     // the panels' room is too small to lay out (G927): no fitting, the layout not saved
    bool m_fitStarted = false;     // the first fit of this run is done (a layout tabbed for a narrow window is undone then)
    bool m_sceneViewPlaced = false;    // the Scene view panel was put in the middle once this run (EditorShellUi.cpp centre)
    std::set<uint32_t> m_hiddenLights; // light slots the eye switched off at some point: still listed while off
    bool itemLocked(const Item& item) const;
    void setItemLocked(const Item& item, bool on);
    // The eye (task 40t): a hidden model is not drawn and not picked. One undo step; for a model a script or the editor placed it
    // is the saved PlacedOverride::visible (Save keeps it), for one the game's C++ spawned it lasts until the game stops.
    // False (m_builderNote says why) for what has no eye yet (lights, effects, sounds).
    bool itemHidden(const Item& item) const;
    bool setItemHidden(const Item& item, bool hidden);
    // The eye on a light, and on a playing effect or sound (EditorWatchUi.cpp): an effect stops emitting, a sound goes silent.
    // Run-only: effects and sounds are what plays now, not saved in the level.
    bool setLightHidden(const Item& item, bool hidden);
    bool watchHidden(const Item& item) const;
    bool watchSetHidden(const Item& item, bool hidden);
    // The script that runs a model (placed it and hooks events, or drives it with a state machine),
    // for the scene tree's script mark: false when no script code runs it (EditorWatchUi.cpp).
    bool modelScript(uint32_t id, Item& script, std::string& tip) const;
    // The file of a Kind::Script item (the watch view's scripts); empty when it has none.
    std::string scriptFile(const Item& script) const;
    void characterExtras(const Item& item); // a model's animation, state machines and scripts (EditorWatchUi.cpp)

    // The level builder (task 158-4, EditorBuilderUi.cpp): the asset browser,
    // placing, duplicating, deleting, dropping onto surfaces, and the
    // blueprint views (top, front, side plans beside the game's view).
public:
    // Places a model from the asset browser (what models.load takes) with its
    // bottom at `at`; kept by Save (editor_placed.json "added"). 0 when it
    // can't be (no scripts module to keep it, or the asset won't load).
    uint32_t placeAsset(const std::string& asset, const glm::vec3& at, float yawDegrees = 0.0f);
    // Duplicates everything picked, beside it (one undo step), and picks the copies; false and a note when nothing could be.
    bool duplicateSelection();
    bool duplicateOne(float width); // the primary pick alone, its copy `width` (snapped) to the right
    float widthOf(const std::vector<Item>& items) const; // m along x from the first to the last of these models
    // Deletes the picked model (one undo step); false and a note when no model is picked.
    bool deleteBreakable();   // the picked breakable (EditorWatchUi.cpp)
    bool deleteSelection(); // deletes what is picked (every picked thing), one undo step; false and a note when nothing can go
    bool deleteOne();                       // the primary pick alone
    // Several things picked (Ctrl or Shift click): the primary one (m_selected) and the others.
    std::vector<Item> m_alsoPicked;
    Item m_alsoFor;                          // the primary they were gathered under: another pick drops them
    std::vector<Item> m_rowOrder, m_rowOrderNext; // the Scene tree's item rows as drawn (Shift click takes a range)
    // The primary pick first, then the others.
    std::vector<Item> pickedAll();
    // Whether the item is one of the picked ones.
    bool inPicked(const Item& item);
    // Picks `primary` with `others` beside it.
    void pickWith(const std::vector<Item>& others, const Item& primary);
    void pickAlso(const std::vector<Item>& before, const Item& clicked); // adds it, or takes it out again
    bool severalGizmo(GizmoTarget& out); // one gizmo at the middle of several picked things that moves them all; false under two
    // Everything the last pick's ray met, the picked one first: clicking the same spot again takes the next one.
    std::vector<Item> m_underMouse;
    glm::vec2 m_lastPickPos{ -100.0f };
    double m_lastPickAt = -1.0;
    // Hides or shows every picked thing when `clicked` is one of them; false when it is not.
    bool hidePicked(const Item& clicked, bool hidden);
    std::string editKey(const Item& item) const; // a static body's or breakable's saved key, "" for other things
    bool breakableListed(uint32_t object) const;  // it has a row in the tree
    uint32_t breakableObject(uint32_t row) const; // the breakable a tree row shows, 0 for none
    std::string breakableKey(uint32_t row) const; // EditorWatchUi.cpp
    std::vector<uint32_t> breakableRowsOf(const std::string& script) const; // the tree rows of the breakables that script made (G906)
    // The script files that made breakables still standing as their own (not the scene's), with how many: File > Move
    // Script Content into Scene lists them too (G906, f6489df32 check: shed_furniture.lua and meteor_house.lua were missing).
    std::vector<std::pair<std::string, size_t>> breakableScripts() const;
    // Copy, Cut and Paste of models (Kees 2026-11-24: "undo, redo, copy, paste and cut must be flawless"): the clipboard
    // holds every picked model as text (JSON with "khy_models"), so a paste works in another game or another editor window
    // too. Paste places each beside where it was copied (or at the view's centre in another game), as one undo step, and
    // picks them. Cut is Copy then Delete. False and m_builderNote say why when nothing happened.
    bool copySelection();
    std::vector<Item> copyPicked(); // copySelection; returns what went to the clipboard (the picked models with a file)
    // Copy, then Delete of what was copied (see above).
    bool cutSelection();
    // Pastes the clipboard's models (see above); with `at`, the first lands there and the rest keep their places around it
    // (the scene view's right-click on empty ground: Paste here).
    bool pasteClipboard(const glm::vec3* at = nullptr);
    // Drops the picked thing onto the surface under it; false and a note when it can't be moved.
    bool dropSelectionToSurface();
    // The surface a ray meets first: physics shapes, then models' boxes, then the ground (y = 0).
    bool surfaceHit(const glm::vec3& origin, const glm::vec3& direction, uint32_t ignoreModel, glm::vec3& hit) const;
    // Puts the picked model of the asset browser where the middle of the scene view looks (on the surface there, snapped).
    uint32_t placeAtViewCentre(const std::string& asset);
    // Moves the picked model by `move` metres and turns it by `yawDegrees`, one undo step. False (m_builderNote says why) if it can't.
    bool nudgeSelection(const glm::vec3& move, float yawDegrees);
    // True while a controller drives the editor (task 79, EditorPadUi.cpp).
    bool padMode() const { return m_padMode; }
private:
    void assetsView();
    // The asset browser's next model (`step` +1 / -1) or next pack (`pack`): it becomes the picked one. Its name.
    std::string stepPickedAsset(int step, bool pack);

    // ---- the editor on a controller (task 79, EditorPadUi.cpp)
    struct PadPress { int button; bool shoulder; };     // a khy::PadButton, and whether RB was held then
    struct PadTapeStep { int frame; std::string control; float value; }; // one recorded pad input for a test tape
    void padFrame(float dt);                            // frameStart: reads the pads, turns pad mode on, queues presses
    void padFly(float dt);                              // updateFlight: the sticks and triggers fly the free camera
    void padOverlay();                                  // after the scene overlay: runs the presses, draws the crosshair and the card
    void runPadPress(const PadPress& p);
    void setPadMode(bool on);
    void padTapeFrame();                                // KHY_EDITOR_PAD: a virtual pad plays timed presses (pictures, tests)
    bool m_padMode = false;
    std::vector<bool> m_padWas;                         // each button's state last frame
    std::vector<PadPress> m_padQueue;
    glm::vec2 m_padLeft{ 0.0f }, m_padRight{ 0.0f };
    float m_padLift = 0.0f, m_padBoost = 1.0f;
    int m_padHeldDpad = -1;                             // the D-pad direction held (repeats), -1 none
    float m_padHeldFor = 0.0f;
    std::string m_padNote;
    float m_padNoteUntil = 0.0f;
    std::vector<PadTapeStep> m_padTape;
    size_t m_padTapeAt = 0;
    int m_padTapeFrame = -1;                            // the tape's frame; -1 not read yet, -2 no tape
    std::unique_ptr<VirtualPad> m_padTapePad;           // the virtual pad the tape presses
    void builderOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    // Prefabs (task 158-5, EditorPrefabUi.cpp): the Prefab section of a copy's
    // inspector (its parts, each picked to move with the gizmo), markers on
    // the parts in the scene view, Make prefab from a model, the prefabs in Assets.
    void prefabInspector(const Item& item);
    // + Add and components (EditorAddUi.cpp): the scene tree's + button and right-click > Add, a new shape, light,
    // camera or empty as a prefab of its own, the Inspector's Components with + Add component, their wireframes.
    void addButton();
    void addMenuItems(uint32_t childOf = 0, const glm::vec3* at = nullptr); // the + Add menu: shapes, lights, models, prefabs; childOf: made as its child (E10); at: made there (Add here)
    uint32_t addThing(const std::string& what);                         // "cube" ... "viewport"
    std::string makeAddPrefab(const std::string& what, std::string* why); // "prefab:<name>", "" (and why) when it can't
    void componentsInspector(const Item& item); // the Inspector's components and + Add component
    // A physics body a script made: "Made by" with View source, and Save as prefab (lessons gaps G40, G44).
    void bodyInspectorExtras(const Item& item);
    bool prefabFromBody(uint32_t body, std::string* message = nullptr); // Save as prefab: a prefab file from that body
    void componentOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect); // draws the picked copy's collider and trigger outlines
    void changePrefab(prefab::Prefab before, const prefab::Prefab& after, const std::string& what); // one undo step for a prefab change
    void componentEdit(const prefab::Prefab& now, const prefab::Prefab& next, const std::string& what, bool changed); // applies a component edit (undo, save, live copies)
    void collisionLayersSettings(); // the game's page: the layers' names in game.json
    void loadingScreenSettings(const std::string& folder); // the game's page: the load screen's tips in game.json
    // Game panels (G497, EditorGamePanelsUi.cpp): a project's own panels (khy/EditorPanels.h) and the opt-in editor panels.
    bool optInPanelWanted(const char* name); // game.json "editorPanels" lists it (read again now and then)
    bool windowWanted(const char* window);   // a view window shows in this project (false: an opt-in panel it doesn't list)
    void gamePanels();                       // the open game panels' windows (the scene views)
    void gamePanelsMenu();                   // View > Game Panels
    void editorPanelsSettings(const std::string& folder); // the game's page: which opt-in panels it shows
    bool setGameJsonPanel(const std::string& folder, const std::string& name, bool on); // game.json "editorPanels" (EditorAddUi.cpp)
    std::string m_panelListFor;              // whose game.json m_panelList came from
    std::vector<std::string> m_panelList;    // its "editorPanels"
    int m_panelListAge = 0;                  // frames since it was read
    char m_loadingTips[4096] = {};  // Game settings > Loading screen: one tip a line, as typed
    float m_loadingTipSeconds = 4.0f;
    std::string m_loadingTipsFolder; // whose game.json the box was read from
    void inspectorTitle(const std::string& title, const std::string& id); // the name (double-click or F2 renames), the ID and copy
    bool m_inspectorFocused = false, m_inspRenaming = false, m_inspRenameFocus = false;
    uint32_t m_inspRenameOf = 0;
    int m_inspRenameWait = 0;
    char m_inspRenameBuf[128] = {};
    std::string m_inspectGroup; // the group the Inspector shows (picked in the Scene tree); "" for none
    bool m_labelColumnDragged = false; // the Inspector's names column line is being dragged (EditorInspector.cpp)
    void prefabOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    void prefabAssets();
    bool gizmoPrefabPart(uint32_t instance, GizmoTarget& out); // the picked part, when one is
// Makes a prefab from an object; false (with a reason) on failure.
public:
    // Makes a prefab file from one placed model; false and `message` say why not.
    // An editor-placed model becomes a copy of the new prefab where it stands: *copy gets that copy's instance (a new id),
    // or `instance` when it stays as it was (one a script placed).
    bool makePrefabFrom(uint32_t instance, std::string* message = nullptr, uint32_t* copy = nullptr);
    // Makes one prefab of a whole group (a scene of its own, as Godot's Save Branch as Scene): its first model is the
    // prefab's model, the others its Model parts (a prefab copy becomes a Prefab part: scenes in scenes), and the
    // lights among them its lights. The group stays as it is; place copies from Assets > Prefabs.
    bool makePrefabFromGroup(const std::string& group, std::string* message = nullptr);
    // Saves the prefab under a name.
    bool savePrefab(const std::string& name, std::string* message = nullptr);
    // Picks a part of the prefab to edit.
    void pickPrefabPart(const std::string& part) { m_prefabPart = part; }
private:
    std::string m_prefabPart;      // the part the gizmo moves ("" : the whole copy)
    uint32_t m_prefabPartOf = 0;   // ... on this copy (a new pick lets go of the part)
    std::set<std::string> m_prefabsDirty; // changed here, not saved yet
    // Interactions (task 158-6, EditorInteractUi.cpp): the Interactions section
    // of any model (tags, grab points with hand shapes, sit areas, use zones of
    // its asset in interactions.json), the picked shape on the gizmo, the
    // shapes and a ghost hand in the scene view.
    void interactInspector(const Item& item);
    // Physics (EditorInteractUi.cpp, Kees 19 Dec): whether a model is solid and its collider parts (box, sphere, capsule,
    // convex, exact), made with one click, sized by the handles, kept per asset in interactions.json.
    void physicsInspector(const Item& item);
    // Sets a model's tags (task 158-10): for every copy of its asset, or (thisCopy) as this copy's own list; nullptr
    // with thisCopy drops its own list so it follows its asset again. One undo step; Save writes interactions.json.
    bool putTags(uint32_t instance, bool thisCopy, const std::vector<std::string>* tags, std::string* why = nullptr);
    void interactOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    bool gizmoInteractShape(uint32_t instance, GizmoTarget& out); // the picked shape, when one is
// Saves the interactions.
public:
    // Saves the interaction shapes; `message` says where or why not.
    bool saveInteractions(std::string* message = nullptr);
    // Lua editor.shape(name): picks a shape of the selected model's interactions (true: it has it).
    bool pickInteractShape(const std::string& shape);
    // The collider editor (Kees 19 Dec: "a double-click collider editor"): the picked model's colliders ready to change, the
    // part under `ray` (or its first) picked with its handles, the Inspector's Physics section opened and pointed at. A model
    // with none says how to make it solid. Double-click a model with colliders shown, or right-click > Edit colliders.
    bool editColliders(uint32_t instance, const Ray* ray = nullptr);
    // The collider part (a Body shape of its interactions) of `instance` nearest along `ray`, "" when it misses them all; `first`
    // gets its first part's name ("" when it has none).
    std::string colliderPartAt(uint32_t instance, const Ray& ray, std::string* first = nullptr);
    glm::vec2 m_sceneMenuAt{ 0.0f }; // where the scene view's right-click menu was asked for, in screen pixels
    // One piece of a breakable house (G943, EditorPiecesUi.cpp): a double-click on a picked breakable (or right-click >
    // Select this piece) picks the piece under the mouse; the handles move only it, Del deletes only it, Hide hides only
    // it, each one undo step and kept by Save. A click on the house picks all of it again.
    bool pickPieceAt(float x, float y);
    bool piecePicked(uint32_t& object, uint32_t& piece) const; // the picked breakable's picked piece; false: all of it is picked
    std::string pieceKeyPicked() const;                        // that piece's saved key, "" when none is picked
    std::string pieceName() const;                             // "Part 12 (wood)", "" when none is picked
    bool pieceBox(glm::vec3& lo, glm::vec3& hi) const;         // where the picked piece is now (its outline)
    bool pieceGizmo(GizmoTarget& out);                         // the move handle on the picked piece
    bool deletePiece();                                        // deletes the picked piece, one undo step
    bool setPieceHidden(bool hidden);                          // hides or shows the picked piece, one undo step
    void pieceInspector();                                     // the Inspector's Pieces section of a picked breakable
    uint32_t m_piece = UINT32_MAX;                             // the picked piece (UINT32_MAX: the whole breakable)
    uint32_t m_pieceRow = 0;                                   // the Scene tree row it is a piece of
    uint32_t m_lastClickSoft = 0;                              // the breakable row clicked last (a second click soon picks a piece)
    double m_lastClickSoftAt = -1.0;                           // when
    // A grip picked on a small item (under 60 cm): the camera frames the item so the ghost hand is big enough to see.
    void frameSmallGrip(const std::string& shape);
private:
    std::string m_interShape;    // the shape the gizmo moves ("" : the model)
    uint32_t m_interShapeOf = 0; // ... on this model
    bool m_interactDirty = false; // interactions.json changed here, not saved yet
    // Surfaces (task 158-7, EditorSurfaceUi.cpp): the Surfaces section of a
    // model (its meshes' materials and textures, another texture for this copy
    // or every copy), its faces' fronts and backs in the scene view, the
    // textures in Assets to drag onto it.
    void surfaceInspector(const Item& item);
    void paintInspector(const Item& item); // Surfaces > Paint (G448)
    void surfaceOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    void surfaceAssets();
// Sets the texture of the selected thing, for every copy if asked; false (with the reason) on failure.
public:
    // Lua editor.texture(file [, everyCopy]): the selected model's texture, as the Surfaces section sets it.
    bool setSelectedTexture(const std::string& file, bool everyCopy, std::string* why = nullptr);
    // Lua editor.paint(paint [, everyCopy]): the selected model's paint (Surfaces > Paint, G448), one undo step.
    bool setSelectedPaint(const Paint& paint, bool everyCopy, std::string* why = nullptr);
    // Shows or hides the faces.
    void showFaces(bool on) { m_showFaces = on; }
private:
    bool m_showFaces = false;         // the picked model's faces: front (green) and back (red)
    bool m_textureEveryCopy = false;  // the Surfaces section's "every copy" choice
    // Generated by (task 158-8, EditorGeneratedUi.cpp): what made a model a
    // generator placed (generator, seed, stage, rule, WFC tile, room), its cell
    // and room outlined in the scene view, the command to make the world again.
    void generatedInspector(const Item& item);
    bool frameGenerated(bool wholeWorld = false); // look down on the picked generated piece's room (or its cell and neighbours), or its whole world
    void generatedOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    void blueprintPanes();
    // One building model (task 158-9, EditorBlueprintUi.cpp): the generated worlds' walls, doors and items on the top
    // plan, edited there (Alt+click takes a wall out or puts one in, Alt+Shift+click makes a door) or on the picked
    // piece (Generated by); the 3D view follows, and the edits survive Regenerate.
    bool blueprintChange(const std::string& fingerprint, const std::string& key, blueprint::Change change); // with undo
    bool blueprintSelected(blueprint::Change change); // the picked generated piece's wall or item
    bool regenerateWorld();                           // the picked piece's world (else the last one placed), made again
    void blueprintPlanDraw(gui::DrawList dl, const std::function<glm::vec2(const glm::vec3&)>& toScreen, float pixelsPerMetre, bool editing,
                           const glm::vec2& mouse);
    bool blueprintPlanClick(const glm::vec2& mouse, bool door); // mouse: the top plan's x and z
    std::string m_blueprintNote; // why the last blueprint change did nothing, or what it did
    bool m_planFitPending = false;  // the top plan fits this box next frame (Whole world)
    glm::vec3 m_planFitLo{ 0.0f }, m_planFitHi{ 0.0f };
    std::string m_builderNote;          // why the last place, duplicate or delete did nothing
    char m_assetFilter[64] = {};
    std::string m_assetPicked;          // the asset browser's picked row (what Place puts down)
    std::string m_assetPickedPath, m_assetPickedPack; // its model file and pack (the Asset panel's picture)
    std::string m_assetReveal;          // Show in Assets: the file to pick, scroll to and outline in the browser (E2)
    std::string m_texturePicked;        // the Textures section's picked image (Show in Assets on a picture)
    std::string m_textureReveal;        // its row to outline once the Textures section is open
    std::vector<std::string> m_textureShownFolders; // folders Show in Assets added to the Textures section (pictures outside textures/ and models/)
    bool m_assetGrid = true;            // the asset browser as pictures (task 66), else as a list
    // Import (task 66, EditorImportUi.cpp): files from the Import button's file dialog or dropped on the window wait in
    // m_importInbox (the dialog answers on its own thread), then the Import window shows each with its name and Replace.
    struct ImportRow { std::string source; char name[96] = {}; bool overwrite = false; };
    std::vector<ImportRow> m_importRows;
    std::vector<std::string> m_importInbox;
    uint32_t m_projectFilesSerial = 0;    // + 1 when the editor writes files into the project: the Project panel reads them again
    std::vector<std::string> m_dropInbox; // files dropped from the file manager: imported straight away
    std::vector<glm::vec2> m_dropAt;      // where each was let go (window points; -1 = not known)
    glm::vec4 m_overlayRect{0.0f};        // the scene view's rectangle in the last frame (x, y, w, h), for a drop from outside
    // The asset being dragged over the scene view and its box at its own origin (G921: a ghost box shows how big it is and
    // where it lands); m_ghostSized false: no box known (a prefab, + Add, a model that did not load).
    std::string m_ghostAsset;
    glm::vec3 m_ghostLo{0.0f}, m_ghostHi{0.0f};
    bool m_ghostSized = false; // m_ghostLo/m_ghostHi hold m_ghostAsset's box
    glm::vec3 landingSpot(const Ray& ray) const; // the floor under where a camera ray meets the level
    bool groundUnder(const glm::vec4& rect, glm::vec2 mouse, glm::vec3& at); // where a drop at `mouse` lands in the scene
    void revealFile(const std::string& path); // the Project panel opens its folders and picks it; the Inspector shows it
    std::mutex m_importMutex;
    bool m_importOpen = false;
    // Export (task 66, EditorExportUi.cpp): File > Export Game runs tools/packaging/export_game.py for one project and
    // shows what it prints. The running export lives in exportState (EditorExportUi.cpp), not in this header.
    // "ui.profile=phone" (desktop, console, game): the UI tab's kind-of-screen preview (EditorUiTab.cpp, tests and pictures).
    bool uiProfileStep(const std::string& name);
    bool m_exportOpen = false;
    bool m_rewindOpen = false; // View > Motion Recorder (EditorRewindUi.cpp)
    bool m_showSourceControl = false; // Source Control (EditorSourceControlUi.cpp, G151)
    bool m_aboutAsked = false;        // Help > About, or the launcher's i button: opened on the next frame (aboutPopup)
    bool m_exportGo = false; // export.go: start the export the window shows (tests and pictures)
    std::string m_newProjectAsk; // project.new=<name>: the Projects page makes that game, as New game + Make (pictures)
    void exportWindow();
    size_t m_importRowsSized = 0;            // how many files the window was last sized for
    void importButton();                     // the asset browser's Import button
    void importWindow();
    // A game that came with the engine (the Showcase, a demo): the first change or Save offers "Make my own copy"
    // (EditorOwnCopyUi.cpp), so saves never go into the engine's own files by surprise.
    void ownCopyWindow();
    // Closing the window with unsaved changes asks first: Save and close, Close without saving, or Cancel (EditorOwnCopyUi.cpp).
    bool askBeforeClose();
    void closeAskWindow();
    // A thing's own Animations screen (EditorObjectUi.cpp, G157): its parts, slots, who can use it and its animations.
    bool openObjectAnims(uint32_t instance);
    void objectAnimWindow();     // stops the preview when the Object tab is not showing
    // KD gap 3: the Object tab's Vehicle section (EditorObjectUi.cpp) and its Try sliders, by input name.
    void vehicleSection(const interact::Entry& cur, const std::string& key, const ModelData& data,
                        const std::function<void(const interact::Entry&, const char*)>& change);
    std::map<std::string, float> m_vehicleTry;
    void objectAnimBody();       // the Object tab's page: parts, slots, animations of m_objAnimOf
    // Draws the object's parts and slots over the Object tab's viewport.
    void objectAnimOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    // Stops the Object tab's animation preview.
    void objectAnimStopPreview();
    // The thing's whole move in the Animations screen's preview (identity when it shows none): the Studio's rider on it follows.
    glm::mat4 objectAnimWhole(uint32_t instance) const;
    uint32_t m_objAnimOf = 0;
    bool m_objAnimOpen = false;
    bool shippedGame();                          // a game that came with the engine, and "Save into the engine's files" not picked
    bool askOwnCopyFirst(std::string* message);  // true (and the question shown) when a save must wait for the answer
    bool m_shippedKnown = false, m_shipped = false;
    bool m_saveIntoEngine = false;               // the person picked "Save into the engine's files"
    bool m_ownCopyAsked = false, m_askOwnCopy = false;
    bool m_askClose = false; // the close question opens on the next frame
    // The game this editor has open, claimed for it (khy/EditorOpenLock.h, row 33): Projects > Open in editor in another
    // editor asks before opening it a second time. Let go at shutdown; empty when none was claimed.
    std::filesystem::path m_claimedGame;
    std::string m_closeWhy; // why Save and close could not close
    // Sound preview and the .csv table (EditorMediaUi.cpp): the Files list opens them by what a file is.
    bool previewSound(const std::string& path, std::string* error = nullptr);
    bool playSoundFrom(const std::string& path, double seconds, std::string* error = nullptr);
    // The Inspector's sound player (E5): Play/Pause, Stop, Loop, a time bar, speed; and the facts tables (E4) for a sound,
    // a picture and a model file (EditorFileDetailsUi.cpp, read from the file's header; a model is read on a worker).
    void soundPlayer(const std::string& path);
    void soundDetails(const std::string& path);
    void pictureDetails(const std::string& path);
    void modelDetails(const std::string& path);
    void mtlDetails(const std::string& path); // a .mtl: each material on a preview ball with its values (E8; EditorMaterialUi.cpp)
    // Opens the video player on a .webm (AV1): its first picture, Play/Pause, Stop, Loop, a time bar, its sound. False with
    // why when it can't play (another kind of video: importing it again makes it AV1 WebM).
    bool previewVideo(const std::string& path, std::string* error = nullptr);
    void videoWindow(); // the video player (mediaWindows draws it)
    // Encode to AV1 (the Inspector's button): FFmpeg makes an AV1 .webm copy of the video beside it on a thread of its own
    // (one at a time; the status bar and the Inspector show how far). False with why (no FFmpeg).
    bool encodeVideo(const std::string& path, std::string* message = nullptr);
    // How far that is for `path`: 0..1, 0 while waiting its turn, -1 when it isn't being encoded.
    float encodeProgress(const std::string& path) const;
    void videoDetails(const std::string& path); // a video's details, playable or not, and Encode to AV1 (the Inspector)
    bool openTable(const std::string& path, std::string* error = nullptr); // asks first when the open one has unsaved cells
    bool tableDirty() const;                       // the open table (CSV, TSV) holds changes
    bool saveTable(std::string* message = nullptr); // writes it back to its file
    void tableMoved(const std::filesystem::path& from, const std::filesystem::path& to); // the open table's file was renamed
    bool saveFront(); // Ctrl+S: the table window when it has the keyboard, else the open tab's file, else the scene
    void mediaWindows();
    // Source Control (EditorSourceControlUi.cpp, G151): what the left bar's Git icon and the status bar show.
    struct SourceSummary {
        bool known = false;  // read at least once for this project
        bool git = false;    // Git is on (else the engine's own history)
        std::string branch;
        int files = 0;       // changed files (Git on: since the last commit; off: since the last restore point)
        int added = 0, removed = 0; // lines (Git on)
        bool hasPoint = false; // Git off: a restore point exists to count from
        int kept = 0;        // code files whose unsaved edits the last session kept when it closed
    };
    // The summary the last read found (it reads again every 15 s).
    SourceSummary sourceControlSummary() const;
    // Reads the project's history again now (after a save).
    void sourceControlRefresh();
    // Each frame: starts and collects the reads off the UI thread.
    void sourceControlSwitch();                          // the question before a branch switch or a merge (R54)
    void sourceControlTick();
    // The Source Control panel.
    void sourceControlPanel();
    // When the editor closes: a restore point of the project as it is (Git off).
    void sourceControlOnClose();
    // The motion recorder (EditorRewindUi.cpp): record the picked character's pose while the game runs, then scrub it.
    void rewindWindow();
    // Is the motion recorder open, recording or replaying?
    bool rewindShowing() const;
    // Gives the replayed character back to the game, at its own speed.
    void rewindStopReplay();
    // Starts recording the picked character (false: nothing with bones is picked).
    bool rewindRecord();
    // Stops recording; the recorder then shows what it recorded.
    void rewindStopRecording();
    // Its lines in the scene view (the skeleton shown, the feet's paths): `line` draws one world segment.
    void rewindOverlay(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line) const;
    // The Animation Studio (G157, EditorStudioUi.cpp): a copy of a character on a stage, any clip from the library played on
    // it (retargeted when made for another skeleton), with the body clipping check.
    void studioPanel();
    // Each frame: a staged file that finished loading, the copy's pose, the clipping.
    void studioTick();
    // Its lines in the scene view (the parts that clip, the body's capsules).
    void studioOverlay(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line) const;
    // The Face capture panel (G893, EditorFaceCaptureUi.cpp): a face capture take moved onto a character's blend shapes
    // through a table edited here (68 OpenXR shapes -> its morphs), previewed on it, saved as a clip it plays.
    void faceCapturePanel();
    // The Face capture panel's state (defined in EditorFaceCaptureUi.cpp).
    struct FaceCaptureState;
    // Its state, made on first use.
    FaceCaptureState& faceCapture() const;
    // Held by the panel and by its undo steps.
    mutable std::shared_ptr<FaceCaptureState> m_faceCapture;
    // The Face capture panel is open (View, or the Animation view's tools).
    bool m_showFaceCapture = false;
    // The Studio's red clipping marks on the posed copy, on or off (the scene view's toolbar, beside Hitboxes).
    bool& studioShowClipping();
    // Takes the copy off the stage (and shows what Isolate hid).
    void studioClear();
    // Takes the copy away when the game is played (studioCopyStays false); called when the editor closes or game input starts.
    void studioPlayCheck();
    // Hides everything but the copy (on) or shows it again (off).
    void studioIsolate(bool on);
    void studioStage(bool on); // the plain stage: the posed thing and the copy away from the level, the rest hidden
    // Puts a copy of `data` on the stage at `place`; false without a skeleton.
    bool studioStage(const ModelData& data, const std::string& label, const std::string& source, const glm::mat4& place);
    // The same for a file (loaded in the background) or a character in the scene.
    bool studioStageFile(const std::string& path);
    bool studioStageScene(uint32_t instance);
    // Makes `source`'s clips playable by the copy (as made when the bones match by name, else retargeted); the first one's index.
    int studioUseClips(const ModelData& source, const std::string& path, bool matchRest);
    // Plays the copy's first clip whose name holds `clip`.
    bool studioPlay(const std::string& clip);
    // Flies the free camera to the copy.
    bool studioFrame();
    void studioHoldSection();                    // Hold in hand: a thing in the copy's hand, and its still bones
    void studioHoldAsset(const std::string& key, bool onPlayer); // the asset in the Studio copy's hand (Holding), or on the game's player
    void studioToolList();                         // Holding: the game's tools, to hold one on the copy or try it on the player
    void studioCarryAndWorn(const std::string& key); // Holding: how the held thing is carried at rest and where it hangs when stowed
    void studioHookFrame();                 // KHY_EDITOR_HOLD's clock, every frame (EditorStudioUi.cpp)
    bool studioWornGizmo(GizmoTarget& out); // the viewport gizmo on where the player's tool hangs on a hip (Holding's worn values)
    uint64_t m_pickedJoint = 0;             // the joint picked in the scene or the Inspector (RigidBreakables::JointId)
    uint32_t m_jointPart = UINT32_MAX;      // only this part's joints show (UINT32_MAX: all of the structure's)
    int m_jointAdding = 0;                  // Add a joint: 0 off, 1 waiting for the first part, 2 for the part to tie it to
    std::string m_jointAddType = "nail";    // the type it adds (a name in the structure's joint types)
    int m_jointAddCount = 1;                // how many of it (a row of nails)
    uint32_t m_jointAddA = UINT32_MAX;      // the first part clicked
    glm::vec3 m_jointAddPoint{ 0.0f };      // where it was clicked (a point joint sits there)
    std::string m_jointAddNote;             // what the last add did, or why it made none
    std::string m_wornGizmoKey;             // the thing studioCarryAndWorn showed last
    int m_wornGizmoFrame = -100;            // the frame it showed it
    // The Animation editor's four tabs (Kees 2026-11-30): Clips, Holding, Object, Interactions (EditorStudioTabs.cpp).
    void studioClipsTab();
    void studioItemsSection();                   // Holding: the game's items (data/items.json), hand turn and worn places
    bool studioWriteItem(const ItemDef& next);   // its hold and worn places into the items file (or tried in memory, below)
    bool studioItemsText(const std::string& text); // the items file's text: written, or tried in memory in an engine game
    bool studioItemsUnsaved() const;             // items are being tried, not written yet
    bool studioSaveItems(std::string* message);  // Save: items being tried written to the project's file
    bool studioItemGizmo(GizmoTarget& out);      // the viewport gizmo on the picked item where the game shows it
    // Animation Studio's Object tab.
    void studioObjectTab();
    // Animation Studio's Interact tab.
    void studioInteractTab();
    // Shows that Animation Studio tab.
    void studioOpenTab(int tab);
    // Right-click > Animation Studio (Kees 2026-11-30: any tool in 2-3 clicks): picks the model and opens the editor on
    // it: a character stands on the stage (Clips), any other thing opens on the Object tab.
    void openAnimationEditorOn(uint32_t instance);                 // shows the editor on that tab (0 Clips, 1 Holding, 2 Object, 3 Interactions)
    // Puts the thing in the studio character's hand; false if it cannot be held.
    bool studioHold(uint32_t thing);
    // Lets go of what the studio character holds.
    void studioLetGo();
    void studioHoldStill(const AnimationSet& set); // the still bones of the held thing keep the standing pose
    bool studioFrameThing(uint32_t instance); // frames a model (and room for a rider on it) wherever it stands now
    void studioClearView(const glm::vec3& lo, const glm::vec3& hi); // framed but a wall in the way: go round it
    // Where a new copy stands: beside the picked (or first) character.
    glm::mat4 studioPlace() const;
    // Is a copy on the stage?
    bool studioHasStage() const;
    // Pose on a thing (G157): the copy seated on `instance` (a vehicle, chair, box) by its seat/hand/foot shapes.
    bool studioPoseOn(uint32_t instance);
    // Make interaction (Kees 2026-11-30): a character stands at `thing` with its hands on its hand_l/hand_r slots (a
    // "stand" point made behind them when it has no seat or stand), posed in the studio for the gizmo.
    bool studioMakeInteraction(uint32_t thing);
    // Puts one pose point (seat, hand_l, foot_r, elbow_l, knee_r...) on the gizmo, adding it to the thing first when missing.
    bool studioPosePoint(const std::string& name);
    void studioSitClip(const std::string& clip); // the seat's own sitting clip ("": the defaults), kept as its interactions.json "clip"
    // Each frame while posing: the copy placed and posed by the rider solve (the clip's time moved on when `advance`).
    // False when not posing.
    bool studioPoseTick(bool advance = true);
    // Bone rotation while posing, any bone: its "bone:<bone>" shape on the gizmo (added with an undo step when missing).
    // `aim`: the gizmo moves the bone's tip and the bone turns about its joint to point there; else it turns at its joint.
    bool studioPoseBone(const std::string& bone, bool aim); // by its key (boneKey)
    // Picks a bone to pose by its index (aim: its aim handle).
    bool studioPoseBone(int bone, bool aim);
    void studioDropTrialBone(); // a picked bone never turned: its gizmo handle taken away again, no change                // by the bone itself: what a click or the Bones list picks
    // While posing: the pose points as dots and every bone as a line with a middle and a tip handle; a click picks one.
    void studioHandles(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect);
    // While a clip plays: the bone handles; a click hands the copy to the Clip Viewer at that moment and bone.
    void studioClipHandles(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect, float grab);
    // Gives the copy to the Clip Viewer, paused where the Studio is, with `bone` picked (none: empty).
    void studioHandOff(const std::string& bone, bool aim);
    // The shown clip's fixes as bars, a row per bone, with the playhead (a click opens that fix in the Clip Viewer).
    void studioFixStrip(const std::string& clipName, float rate, int last);
    void studioEventStrip(const std::string& clipName, float rate, int last);
    // Pose on a thing > Key poses: keep the body's points as a named key pose (with an id), put one back, forget one.
    void studioKeyPoses();
    // Makes the in-between poses of an interaction from its key poses.
    void studioInBetweens(const interact::Entry& had);
    // Lets the studio character walk with what it holds.
    void studioWalk();
    // The Studio's "Interaction scene" (Kees 2026-11-30: a thing that is more than a prop gets its own scene): a scene
    // scenes/interaction_<thing>.scene.json with the thing where it stands and the start in front of it, then opened.
    void studioInteractionScene();
    void studioBoneList();
    void studioFrameBone(int bone);
    // The gizmo on a picked "bone:<bone>" shape of the thing being posed on (false for any other shape).
    bool studioBoneGizmo(uint32_t instance, GizmoTarget& out);
    // The gun (any thing the Studio's copy holds) on the gizmo itself while its grab point is picked: moving it writes the
    // grab point the hand would need for it to sit there (Kees 9 Dec 21:18).
    bool studioHeldGizmo(uint32_t instance, const std::string& shape, GizmoTarget& out);
    bool studioHolds(uint32_t instance) const;   // the Studio's copy holds this (Place it in the hand)
    bool studioPlacing() const;                  // Place it in the hand: its gizmo is the only one
    bool studioPlaceGizmo(GizmoTarget& out);
    void studioWriteGrip(const std::string& key, const std::string& shape, const glm::mat4& grip, const char* what);
    void studioPlaceInHandFields();
    void studioSanePlacement();  // a held thing's placement far off the palm starts from its handle in the palm
    void studioFrameHand();      // the camera on the copy's hand and what it holds
    // Writes the posed-on thing's interactions entry `after` under `key`, with an undo step back to `before`.
    void studioPut(const std::string& key, const interact::Entry& before, const interact::Entry& after, const std::string& what);
    // The Studio's "Pose on a thing" section.
    void studioPoseSection();
    void studioPoseBody(); // its content (the section's open part)
    MediaState& media() const;                     // the files waiting to be imported, with their options
    std::string importFolder();              // the game folder files are imported into (KHY_PROJECT_DIR, else the scripts' game)
    // Copies a file into the game's assets/; `where` gets its path in the game's folder, `model` whether it is a model.
    bool importNow(const std::string& path, const std::string& name, bool overwrite, std::string* message, std::string* where = nullptr,
                   bool* model = nullptr);
    std::vector<int> m_assetGridItems;  // the pictures' catalog indices (m_assetRows without the pack rows)
    std::string m_assetGridFor;         // the filter they were made for
    std::vector<int> m_assetRows;       // catalog indices passing the filter
    std::string m_assetRowsFor = "\x01"; // the filter m_assetRows was made for
    size_t m_assetRowsCount = 0;
    size_t m_assetCount = 0;            // models in m_assetRows (the rest are pack rows)
    struct PlanView { // the top-down plan view's camera
        glm::vec2 centre{0.0f};
        float scale = 12.0f; // pixels per metre
        bool fitted = false;
    };
    float m_planSlab = 12.0f;           // front and side plans: half the depth of the slice shown, m
    PlanView m_plans[3];                // top, front, side
    int m_planDrag = -1;                // the plan whose selection is being dragged (-1: none)
    int m_planPan = -1;
    glm::mat4 m_planDragBefore{1.0f};
    std::function<void(const glm::mat4&)> m_planDragSet;
    glm::vec3 m_planDragGrab{0.0f};
    std::vector<std::pair<uint32_t, std::pair<glm::vec3, glm::vec3>>> m_planBoxes; // model boxes, refreshed every few frames
    // The physics bodies in the plans (158-20): floors, walls and planes the game made as bodies, not models; the same refresh.
    struct PlanBody {
        uint32_t id = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
        uint8_t motion = 0; // 0 static, 1 kinematic, 2 dynamic
    };
    std::vector<PlanBody> m_planBodies;
    int m_planBodiesAge = 1000;
    int m_planBoxesAge = 1000;
    std::string m_focusWindow;           // a window to bring to the front next frame
    std::string m_focusLater;            // a window asked for before it was made: looked for again a few frames
    int m_focusLaterFrames = 0;
    // The command palette: open, its text, the highlighted row; quick open (Ctrl+P) goes to nodes.
    bool m_paletteOpen = false, m_paletteJustOpened = false, m_quickOpen = false;
    char m_paletteText[128] = {};
    int m_paletteRow = 0;
    // Problems and Output (khy/Log.h).
    uint64_t m_seenProblemSeq = 0;
    bool m_showErrors = true, m_showWarnings = true;
    char m_problemFilter[64] = {};
    std::string m_problemModule;          // "" for every module
    std::vector<log::Entry> m_output;     // the Output panel's lines
    uint64_t m_outputSeq = 0, m_outputClearedAt = 0;
    std::string m_outputModule;
    int m_outputLevel = 0;                // the lowest level shown (spdlog's: 0 trace .. 4 error)
    bool m_outputFollow = true, m_outputWrap = false;
    // Output's picked lines, by log seq: click one, Shift+click the other end (0: none).
    uint64_t m_outputSelFrom = 0, m_outputSelTo = 0;
    char m_outputFilter[64] = {};
    char m_search[96] = {};
    std::string m_fileSelected;
    std::set<std::string> m_openFileFolders; // the Project tree's open folders (the scripts folder starts open)
    bool m_fileFoldersStarted = false;
    bool m_showMetaFiles = false;            // .meta files (the editor's own notes next to a file) listed in the Project tree
    bool m_fileTilesView = false;            // the Project panel shows the open folder as tiles (thumbnails), not the tree
    float m_fileTileFonts = 5.0f;            // a tile's picture side, in font heights (the size slider)
    std::string m_fileFolder;                // the folder the tiles show ("" = the project's folder)
    std::string m_inspectFile;               // the file the Inspector shows (picked in the Project panel); "" for none
    int m_fileScrollDir = 0;    // Up (-1) or Down (+1) moved the selection: scroll it into view, 0 when it is
    int m_fileScrollTries = 0;
    bool m_runsDone = false;              // KHY_EDITOR_RUN ran
    std::string m_tipAuditPath;           // KHY_EDITOR_TIP_AUDIT: where the tooltip audit's report goes (158-11)
    int m_tipAuditStep = -1, m_tipAuditFrames = 0;
    std::vector<std::string> m_tipAuditWindows; // then every other docked panel in turn (a module's Performance, a demo's settings)
    void tipAuditStep();                  // walks every view, then writes the report (EditorModule.cpp)
    bool tipAuditBegin();                 // asked for: listens from now on
    void tipAuditStart();                 // the same for the project picker of an editor started on its own
    void tipAuditReport();                // stops, writes the report and closes the program
    bool m_showHitboxes = false;          // hurt boxes and strike volumes drawn in the scene (158-15; EditorViewport.cpp)
    HitboxView m_hitboxView;
    bool m_workLight = false;             // a lamp at the camera, to see in a dark level (158-11; EditorViewport.cpp)
    bool m_cutAway = false;               // see inside: breakable pieces over m_cutHeight not drawn, clicks go through (EditorViewport.cpp)
    float m_cutHeight = 1.6f;             // the cut-away's height (m, world y)
    int m_workLightSlot = -1;             // its many-lights slot, while on
    void updateWorkLight();
    // The scene view.
    Tool m_tool = Tool::Move;
    bool m_local = false;                 // handles along the selection's own axes (T), else the world's
    bool m_gameInput = false;
    bool m_freeCam = false, m_flying = false, m_panning = false;
    editor::FlyCamera m_fly;
    bool m_flatView = false;               // the view cube's flat view: a long lens from far back (turning with the mouse ends it)
    std::vector<glm::vec4> m_cubeHud;      // G704: the game's HUD boxes the view cube keeps clear of (gameHudBoxes)
    float m_cubeHudAt = -1.0f;             // when they were read (gui::time)
    int m_cubeCorner = 0;                  // the corner the cube is in: 0 top right, 1 top left, 2 bottom right, 3 bottom left
    static constexpr float kFlatFov = 6.0f; // its field of view, degrees
    // Multi-view (Kees 2026-12-09 21:43: "the multi-view from the top, the side"): three flat panes down the scene view's
    // left edge, top / front / side of what the main view looks at, drawn as extra views (Application::views()).
    bool m_multiView = false;
    bool m_ownViews = false; // views() is ours (filled by updateFlight), not the game's split screen
    void multiViews(const Camera& main);
    void dropMultiViews();
    glm::vec4 multiViewPane(int i, const glm::vec4& rect) const; // a pane's place in `rect` (x, y, w, h)
    static constexpr float kPaneWidth = 0.22f; // a pane's width, a share of the scene view's
    glm::vec2 m_lookDelta{ 0.0f }, m_panDelta{ 0.0f };
    float m_wheel = 0.0f;
    unsigned m_mouseHeld = 0;              // the mouse buttons pressed in the scene view (bit per SDL button)
    // A right click that did not fly (short, hardly moved) opens the item's menu (158-17; EditorViewport.cpp).
    std::optional<glm::vec2> m_contextClick;
    glm::vec3 m_groundMenuAt{ 0.0f }; // where a right-click on empty ground met the world: its menu's Add here / Paste here
    glm::vec2 m_rightDownAt{ 0.0f };
    uint64_t m_rightDownMs = 0;
    float m_rightMoved = 0.0f;
    std::optional<glm::vec2> m_click;      // a left click in the scene view, to pick once the handles have seen it
    glm::vec4 m_sceneUi{ 0.0f };          // the scene view in UI points: x, y, width, height
    glm::vec4 m_planArea{ 0.0f };         // the whole middle when the blueprint layout splits it (m_sceneUi is its top-left quarter)
    int m_eventClaim = 0;
    bool m_gizmoWasUsing = false, m_overHandle = false;
    bool m_boneHandleShown = false;       // the clip viewer's bone rings are up: the model's handles wait (task 54)
    glm::mat4 m_gizmoBefore{ 1.0f };
    std::function<void(const glm::mat4&)> m_gizmoSet;
    std::function<std::string()> m_gizmoSave;
    std::function<void(const std::string&)> m_gizmoLoad;
    std::string m_gizmoBeforeState;
    std::string m_gizmoLabel;
    // The sun ray's knob being dragged (G932): the light's frame before, how to set it, and the undo step's name.
    bool m_sunGrab = false;
    glm::mat4 m_sunGrabBefore{ 1.0f };
    std::function<void(const glm::mat4&)> m_sunGrabSet;
    std::string m_sunGrabLabel;
    // Its Inspector values before the drag (From, Height, its colour: every editable one), which undo puts back as they
    // were: putting back the frame went through the angles again and left From and the colour off (G932, f6489df32 check).
    Item m_sunGrabItem;
    std::vector<std::pair<std::string, editor::PropValue>> m_sunGrabProps; // "<section>/<name>" -> value, before the drag
    std::vector<std::pair<std::string, editor::PropValue>> propState(const Item& item) const; // its editable values now
    void putPropState(const Item& item, const std::vector<std::pair<std::string, editor::PropValue>>& state); // puts those back
    // A picked spot's cone knob being dragged (G837 step 3): 1 its aim (the end of its axis), 2 its width (its rim); the
    // light's Travels or Cone row it sets, that row's value before, and the undo step's name. One undo step per drag.
    int m_spotGrab = 0;
    editor::Prop m_spotGrabProp;
    editor::PropValue m_spotGrabBefore;
    std::string m_spotGrabLabel;
    std::optional<Item> m_hovered;         // what a click would pick now (drawn faintly)
    glm::vec2 m_hoverMouse{ -1.0f };       // where the mouse was when m_hovered was looked up
    int m_hoverAge = 0;                    // frames since
    bool m_wantFreeCam = false;            // KHY_EDITOR_FREECAM=1: turn it on once the game has a camera
    int m_topViewAt = -1;                  // KHY_EDITOR_VIEW=top[:frame]: frames left before topView() (30 by default)
    int m_frames = 0;
    mutable std::shared_ptr<GraphViewState> m_graphView;
    mutable std::shared_ptr<AnimViewState> m_animView;
    mutable std::shared_ptr<MachineViewState> m_machineView;
    mutable std::shared_ptr<ClipViewState> m_clipView;
    mutable std::shared_ptr<LookViewState> m_lookView;
    mutable std::shared_ptr<WeatherViewState> m_weatherView;
    mutable std::shared_ptr<WfcViewState> m_wfcView;
    bool m_showWfc = false, m_wfcSeen = false;
    bool m_showKit = false; // the Kit panel (EditorKitUi.cpp)
    bool m_showProcess = false, m_processPlace = false; // the Game process window, and placing it big the next frame
    bool m_showDependencies = false, m_dependenciesPlace = false; // the Dependencies window, and placing it big the next frame
    bool m_showVoxels = false, m_voxelsSeen = false, m_showSound = false, m_showEffects = false;
    // The terrain brush (EditorTerrainUi.cpp).
    bool m_showTerrain = false, m_brushOn = true, m_terrainStroking = false, m_terrainEdited = false, m_terrainRing = false;
    bool m_terrainTabShown = false; // the Terrain panel drew last frame (not a hidden tab): the brush works only then
    bool m_terrainHookRead = false, m_terrainScripted = false;
    int m_terrainFrames = 0; // frames the hook has waited for the land
    TerrainBrush m_brush;
    Terrain::Patch m_terrainBefore;   // the whole land as the stroke began, for undo
    Terrain::Rect m_terrainRect;      // the samples the stroke has changed
    glm::vec3 m_terrainAt{ 0.0f };    // where the ring is
    glm::vec3 m_terrainBoxLo{ 1e9f }, m_terrainBoxHi{ -1e9f }; // the land the scripted strokes touched (for closeup)
    std::string m_terrainMsg;
    std::vector<std::string> m_terrainScript; // KHY_EDITOR_TERRAIN strokes still to make
    double m_terrainRemakeAt = -1.0;          // when a changed setting makes the land again (-1 none waiting)
    editor::DataEditor m_terrainData;         // the game's own data file of the land's settings (terrain.create from)
    std::vector<editor::Prop> m_terrainDataProps; // its rows at that place, made again when it opens or is read again
    std::string m_terrainDataFrom;            // the from those rows are for
    // The timeline panel (EditorTimelineUi.cpp).
    bool m_showTimeline = false, m_tlDirty = false, m_tlRecord = false, m_tlFitted = false, m_tlScrub = false;
    bool m_tlHookRead = false, m_tlHookPending = false, m_tlHookPlay = false, m_tlHookSelect = false, m_tlStepsRead = false;
    int m_tlId = 0, m_tlSel = -1, m_tlDragKind = -1, m_tlKindIdx = 1, m_tlHookId = 0, m_tlHookFrames = 0, m_tlFitFrames = 0, m_tlStepWait = 0, m_tlRecordFrames = 0;
    std::vector<std::string> m_tlSteps; // KHY_EDITOR_TIMELINE_STEPS still to run
    size_t m_tlTrack = 0, m_tlIndex = 0;
    float m_tlPxPerSec = 0.0f, m_tlScroll = 0.0f, m_tlGrabT = 0.0f, m_tlRecordAt = 0.0f, m_tlHookTime = 0.0f;
    std::unique_ptr<Timeline> m_tlSnap; // the timeline as it was before the edit in progress (for undo)
    std::set<int> m_tlEditedIds;        // timelines changed since saved
    std::string m_tlLabel, m_tlMsg;
    // The behaviour panel (EditorBehaviourUi.cpp).
    bool m_showBehaviour = false, m_btFitted = false, m_btHooksRead = false, m_btHookPending = false;
    int m_btId = 0, m_btHookId = 0, m_btFitFrames = 0, m_btStepWait = 0, m_btHookFrames = 0;
    std::vector<int> m_btSel;            // the selected node: child numbers from the root
    glm::vec2 m_btPan{ 0.0f };
    float m_btZoom = 1.0f;
    std::vector<std::string> m_btSteps;  // KHY_EDITOR_BEHAVIOUR_STEPS still to run
    std::string m_btMsg;
    char m_btNewKey[48] = "", m_btNewVal[48] = "";
    // The World panel (EditorWorldUi.cpp).
    bool m_showWorld = false, m_worldUnsaved = false, m_worldHookRead = false, m_worldControls = true, m_worldFitted = false, m_worldDrag = false;
    uint64_t m_worldApplied = 0;  // the ScriptWorld::made() the panel's work is on (worldApply)
    std::string m_worldKept;      // its layers, pins, forces and stream settings as of the last change, for a world made again
    std::string m_worldMadeStream; // the stream settings the script itself gave: those stay the script's to change
    int m_worldStepWait = 0, m_worldFitFrames = 0;
    float m_worldZoom = 1.0f;
    glm::vec2 m_worldView{ 0.0f }, m_worldDragFrom{ 0.0f };
    std::set<std::string> m_worldSel; // the cells picked
    std::vector<std::pair<std::string, std::vector<std::string>>> m_worldRegions; // named sets of cells to load together
    std::vector<std::string> m_worldSteps; // KHY_EDITOR_WORLD_STEPS still to run
    std::string m_worldMsg;
    char m_worldLayerName[32] = "props", m_worldRegionName[32] = "region", m_worldHlodName[32] = "hlod";
    float m_worldHlodRatio = 0.1f;
    bool m_worldHlodAtlas = false;
    bool m_worldHlodFlat = true; // bake textures to colours
    // A baked stand-in (HLOD): the cells it stands for, the file it was written to, what it cost, and its preview in the scene (0: hidden).
    struct WorldHlod {
        std::string name, file;
        std::vector<std::string> cells;
        float ratio = 0.1f;
        size_t items = 0, before = 0, after = 0;
        uint32_t instance = 0;
        glm::vec3 lo{0.0f}, hi{0.0f}; // its bounds, for Frame
    };
    std::vector<WorldHlod> m_worldHlods;
    bool m_worldBudgetOpen = false;
    // The 2D panel (EditorTwoDUi.cpp).
    bool m_showTwoD = false, m_twodUnsaved = false, m_twodHookRead = false, m_twodControls = true, m_twodMarks = true, m_twodPicture = true, m_twodGrab = false, m_twodMarkGrab = false, m_twodRulesOpen = false, m_twodShapeDrag = false, m_twodShapeGrab = false, m_twodFitted = false, m_twodStroke = false, m_twodDragRect = false, m_twodHaveSnap = false;
    int m_twodMap = -1, m_twodTile = 1, m_twodTool = 0, m_twodStepWait = 0, m_twodFitFrames = 0;
    float m_twodZoom = 16.0f;
    glm::vec2 m_twodView{ 0.0f }, m_twodGrabFrom{ 0.0f };
    glm::vec2 m_twodMarkFrom{ 0.0f };
    std::string m_twodMarkKind;
    int m_twodMarkId = 0;
    void twodMarkMoved(const std::string& kind, int id, const glm::vec2& from, const glm::vec2& to);
    std::vector<autotile::Rule> m_twodRules; // the 2D panel's auto-tile rules
    int m_twodRule = -1;
    bool twodRulesApply();
    bool twodRulesSave(std::string* message);
    bool twodRulesLoad(std::string* message);
    int m_twodShapeMode = 0, m_twodShape = -1; // 0 box, 1 circle, 2 polygon; the picked shape
    glm::vec2 m_twodShapeFrom{ 0.0f }; // world: where a box or circle drag began, or where a shape grab began
    std::vector<glm::vec2> m_twodPoly; // world: the polygon being drawn
    bool twodShapeAdd(const std::string& type, const glm::vec2& position, const glm::vec2& size, float radius, const std::vector<glm::vec2>& points);
    void twodShapeDelete(size_t index);
    void twodShapeMoved(size_t index, const glm::vec2& from, const glm::vec2& to);
    int m_twodObject = -1; // the picked object of a Tiled object layer
    void twodObjectMoved(size_t index, const glm::vec2& from, const glm::vec2& to);
    void twodObjectDelete(size_t index);
    void twodObjectAdd(const std::string& name, const glm::vec2& world);
    glm::ivec2 m_twodRectFrom{ 0 };
    std::vector<uint16_t> m_twodSnap; // the layer as the edit in progress began (for undo)
    std::vector<std::string> m_twodSteps; // KHY_EDITOR_2D_STEPS still to run
    std::string m_twodLabel, m_twodMsg;
    // The city panel (EditorCityUi.cpp).
    city::City m_city;
    std::unique_ptr<city::City> m_citySnap; // the city as it was before the edit in progress (for undo)
    bool m_showCity = false, m_cityUnsaved = false, m_cityDirty = false, m_cityFitted = false, m_cityHookRead = false, m_cityLots = true, m_cityDragRoad = false, m_cityHaveLast = false, m_cityControls = true;
    int m_cityTool = 0, m_cityOverlay = 1, m_citySel = -1, m_cityDragNode = -1, m_cityFitFrames = 0, m_cityStepWait = 0;
    float m_cityZoom = 1.0f, m_cityBrush = 40.0f, m_cityAmount = 0.5f;
    glm::vec2 m_cityView{ 0.0f }, m_cityRoadFrom{ 0.0f }, m_cityLastPaint{ 0.0f };
    std::vector<std::string> m_citySteps; // KHY_EDITOR_CITY_STEPS still to run
    std::string m_cityLabel, m_cityMsg;
    char m_cityName[48] = "city";
    char m_tlTarget[48] = "camera", m_tlProp[48] = "position", m_tlName[48] = "cue";
    bool m_showEvents = false;
    bool m_showPathTrace = false; // the Path traced panel (task 68b)
    bool m_showLod = false, m_lodLabels = true; // the LOD panel, and its levels written in the scene view
    bool m_showRagdolls = false;
    bool m_showWeaponStyles = false;
    bool m_showProceduralAnim = false;
    bool m_showAssetStudio = true;
    std::string m_previewPath;                         // the turned model (turnPreview: the Inspector, the Asset studio)
    float m_previewYaw = 0.0f, m_previewPitch = 0.0f; // how far it is turned and tipped, degrees
    int m_proceduralBody = 0; // the Procedural animation page's picked body (an index into CharacterIk::live())
    std::string m_ragdollNote;
    float m_lodFlyAway = -1.0f;                 // lod.flyAway: seconds flown back so far (< 0: not flying)
    glm::vec3 m_lodFlyFrom{0.0f};               // where the fly-away started
    mutable std::shared_ptr<LightsViewState> m_lightsView;
    mutable std::shared_ptr<WatchViewState> m_watchView;
    mutable std::shared_ptr<CodeState> m_code;
    std::shared_ptr<UiTabState> m_uiTab;
    int m_selectTries = 0;       // KHY_EDITOR_SELECT: frames tried
    bool m_selectGaveUp = false; // ... and said it found nothing
    std::string m_dumpPath; // KHY_EDITOR_DUMP=file[:frame]: dumpScene() written there at that frame (120 by default)
    int m_dumpAt = -1, m_dumpFrames = 0;
    bool m_showAnimation = true, m_showMachine = true, m_showClips = true;
    bool m_showStudio = true; // the Animation Studio (G157)
    bool m_showLook = false; // Lighting: opened from View or the toolbar, not on every start (a calm workspace, Kees 2026-11-23)
    bool m_showCloth = false; // the Cloth panel (EditorClothUi.cpp)
    bool m_showDemo = true;   // the Demo settings window (a demo with a DemoPanelModule)
    mutable std::shared_ptr<ClothViewState> m_clothView;
    mutable std::shared_ptr<HairViewState> m_hairView;
    mutable std::shared_ptr<ZonesViewState> m_zonesView;
    mutable std::shared_ptr<ThingsViewState> m_thingsView;
    bool m_showThings = false; // the Things panel (EditorThingsUi.cpp)
    mutable std::shared_ptr<LevelViewState> m_levelView;
    mutable std::shared_ptr<MediaState> m_media;
    bool m_showLevel = false; // the Level panel (EditorLevelUi.cpp)
    bool m_showHealth = false;  // Project Health (EditorProjectUi.cpp)
    bool m_showHistory = false; // History (EditorProjectUi.cpp)
    mutable std::shared_ptr<WiresViewState> m_wiresView;
    bool m_showWires = false; // the Wires panel (EditorWiresUi.cpp)
    bool m_showSurf = false;  // the Surf spot panel (EditorSurfUi.cpp)
    mutable std::shared_ptr<SurfViewState> m_surfView;
    bool m_showHouse = false; // the House kit panel (EditorHouseUi.cpp)
    bool m_showTown = false;  // the Town layout panel (EditorTownUi.cpp)
    mutable std::shared_ptr<TownViewState> m_townView;
    bool m_showPaths = false; // the Paths panel (EditorPathsUi.cpp, G781)
    mutable std::shared_ptr<PathsViewState> m_pathsView;
    mutable std::shared_ptr<HouseViewState> m_houseView;
    bool m_showZones = false; // the Zones panel (EditorZonesUi.cpp)
    mutable std::shared_ptr<DocsViewState> m_docsView;
    bool m_showDocs = false; // the Docs panel (EditorDocsUi.cpp)
    mutable std::shared_ptr<CrowdViewState> m_crowdView;
    bool m_showCrowd = false; // the Crowd panel (EditorCrowdUi.cpp)
    bool m_showHair = false; // the Hair panel (EditorHairUi.cpp)
    bool m_tallPanel = false;
    int m_tallFrames = 0;
    // fitPanelsToWindow: the dock space size the panels were last fitted to,
    // the sizes seen last frame (side bar, inspector, bottom), frames to
    // wait while ImGui applies sizes just set, shares changed by a drag
    // (saved when the mouse lets go), and the inspector tabbed with the side bar.
    float m_fitW = 0.0f, m_fitH = 0.0f;
    float m_fitSeen[3] = { 0.0f, 0.0f, 0.0f };
    int m_fitSettle = 0;
    bool m_fitDirty = false, m_panelsTabbed = false;
    bool m_newPanelsChecked = false;
    // outline() once a frame for the UI's many readers (a town has 30,000 models).
    const std::vector<Item>& frameItems() const;
    mutable std::vector<Item> m_frameItems;
    mutable bool m_frameItemsValid = false;
    struct ModelRows { // the Assets view's model rows, cached
        size_t count = size_t(-1); // ModelModule's instances when they were made
        int age = 0;               // frames since
        size_t prefix = 0, size = 0; // where they sit in m_frameItems
    };
    mutable ModelRows m_modelRows; // frameItems()' model rows, kept a little while
    void buildOutline(std::vector<Item>& out, size_t* modelsAt) const; // modelsAt: leave the models out, say where they go
    void appendModelRows(std::vector<Item>& out) const;
    // A model's row as the Scene tree shows it ("crate.fbx #12"), and picking it.
    Item modelItem(uint32_t instance) const;
    void pickModelItem(uint32_t instance);
    // The Assets view on a placed model's own asset (double-click, right-click > View asset, a tree row's double-click): its
    // file becomes the Asset studio's pick, never the one last clicked in the browser (G922 on f6489df32).
    void viewAssetOf(uint32_t instance);
    // Undo's way back to an earlier pick: none when there was none or that model is gone.
    void restorePick(bool had, const Item& item);
    void pickAgain(const Item& item); // an undo or redo of a value: picks what it changed (a model that is gone: the pick stays)
    // The manual inside the editor (Kees 2026-11-24): the Manual tab, from the left bar's book (EditorManualUi.cpp).
    void manualPage();
    // A small Markdown reader (EditorCodeUi.cpp): headings, bullets, code, tables. The Code view's preview and the manual.
    static void markdownView(const std::string& text);
    // A page link clicked in the Code view's Markdown preview (G617): opens the page or file it names, read beside `page`.
    void followPageLink(const std::string& page, const std::string& target);
    // Idle: the editor is open, nothing was typed or clicked for a while, so frames are capped low (an input lifts the cap at once).
    // A window left open for hours then keeps no core or GPU busy. KHY_EDITOR_IDLE_FPS (default 10, 0 = off) and KHY_EDITOR_IDLE_AFTER (seconds, 120).
    double m_lastInputAt = 0.0; // steady-clock seconds of the last input event
    bool m_idleCapped = false;
    bool m_gameHadMouse = false; // Edit mode took the captured mouse back from the game
    bool m_pausedSeen = false;              // the game's pause as frameStart last saw it (the log says each change)
    int m_pauseAskedFrame = -1000;          // the frame the editor's run.toggle last ran
    bool m_played = false;       // the editor has handed the window to the game (Play, F2) at least once
    float m_idleSavedLimit = 0.0f;
    // Called every frame: applies or lifts the idle frame cap by the rule above.
    void throttleWhenIdle();
    double m_playHintAt = -100.0; // when the editor last said how to hand the keys to the game (claimEvent)
    std::set<unsigned> m_seenWindows; // ImGui windows left alone for this run: not panels, or let go (editor::PanelStep)
    std::set<unsigned> m_placedWindows; // panels that have been a tab of the layout this run (G706 r1)
    std::map<unsigned, int> m_panelPutBacks; // times each placed panel came out on its own and was put back
    std::set<std::pair<unsigned, std::string>> m_panelSweepSaid; // (window, why) already logged: each said once a run
    int m_bottomWaitFrames = 0; // frames a panel in sight has waited for a bottom panel (G706 r2: made after 2)
    int m_bottomBuilds = 0;     // bottom panels the sweep made this run (at most editor::kPanelPutBacks)
    // The panels docked when Play started (window id -> its dock): after F2 one that came back floating goes back
    // (G54: the Scripts (Lua) panel came back as a loose window over Problems). Counts down frames to that.
    std::map<unsigned, unsigned> m_dockedBeforePlay;
    // Each dock's tabs left to right and the one shown when Play started: back from Play they are put that way again
    // (the mouse thread, 2026-11-26: Scripts, Rigid bodies and Performance came back after Problems and Output, Output shown).
    std::map<unsigned, std::pair<std::vector<unsigned>, unsigned>> m_tabsBeforePlay;
    int m_retabAfterPlay = 0;
    int m_redockAfterPlay = 0;
    bool m_dockNew[6] = { false, false, false, false, false, false }; // Animation, State Machine, Clip Viewer, Lighting, Cloth, Animation Studio: no saved place yet
    // Who the inspector shows: the scene's selection, or a pick in the
    // Animation or State Machine panel (until the scene's selection changes).
    enum class InspectorFor : uint8_t { Scene, Animation, Machine, Clip } m_inspectorFor = InspectorFor::Scene;
    std::string m_inspectorSceneLabel;
};

} // namespace khy
