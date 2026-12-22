// Credit: see khy/EditorShell.h.
#include "khy/Isolation.h"
#include "khy/EditorOpenLock.h"
#include "khy/modules/EditorModule.h"
#include "khy/MaterialLibrary.h"
#include "khy/RuntimeFolder.h"

#include "EditorCode.h"
#include "khy/Parse.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"
#include "khy/Interactions.h"
#include "khy/UserData.h"

#include "khy/TooltipAudit.h"
#include "khy/modules/UiModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/Profiler.h"
#include "khy/LuaAux.h"

#include "khy/Application.h"
#include "DebugUi.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorWatch.h"
#include "EditorWindows.h"
#include "../ui/ToolPlacement.h"
#include "khy/LightProbes.h"
#include "khy/Log.h"
#include "khy/LightPortals.h"
#include "khy/Mood.h"
#include "khy/LiveWatch.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptTerrain.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/quaternion.hpp>
#include "khy/Gui.h"
#include <lua.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <unordered_map>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

namespace {





} // namespace

// After the script module: editor.* is bound into its Lua VM, made in its init.
std::vector<ModuleDependency> EditorModule::dependencies() const {
    return { { std::type_index(typeid(ScriptModule)), false, "editor.* in Lua" } };
}

void EditorModule::init(Application& app) {
    m_app = &app;
    // An exported game never opens the editor, whatever keys are pressed or settings are set (docs/EXPORT.md): the
    // module stays idle, takes no events and opens at no key (F2) and no KHY_EDITOR=1.
    if (isExportedGame()) {
        log::get("Application")->info("the editor is not available in an exported game (F2 and KHY_EDITOR do nothing)");
        return;
    }
    if (const char* e = dev::env("KHY_EDITOR"); e && *e == '1') m_openAtStart = true;
    app.window().setCloseGuard([this] { return askBeforeClose(); });
    // The scene view's mouse (and the tool keys) are the editor's while it is open (EditorViewport.cpp).
    if constexpr (dev::kEnabled) m_eventClaim = app.addEventClaim([this](const InputEvent& e) { return claimEvent(e); });
}

void EditorModule::shutdown() {
    if (!m_app) return;
    if (!m_claimedGame.empty()) editorlock::release(m_claimedGame);
    m_claimedGame.clear();
    m_app->window().setCloseGuard({});
    if (m_menuHooked) sourceControlOnClose(); // G151: the session's work kept as a restore point (Git off)
    if (m_menuHooked) {
        rememberPanels();
        keepPrefs();
    }
    if (m_shellHooked)
        if (auto* shell = m_app->getModule<GameShellModule>()) shell->hidden = {};
    m_shellHooked = false;
    if (m_eventClaim) m_app->removeEventClaim(m_eventClaim);
    m_eventClaim = 0;
    stopFlying();
    m_app->setCameraOverride(std::nullopt);
}

void EditorModule::switchedOff() {
    if (!m_app) return;
    m_app->window().setCloseGuard({}); // it asked in a window that is not drawn any more, so the program could not be closed
    if (m_eventClaim) m_app->removeEventClaim(m_eventClaim);
    m_eventClaim = 0;
    m_app->setCameraOverride(std::nullopt);
    if (!m_claimedGame.empty()) editorlock::release(m_claimedGame);
    m_claimedGame.clear();
    if (m_menuHooked) sourceControlOnClose();
}

bool EditorModule::drawPart(const std::string& part, const std::function<void()>& draw, bool* shown) {
    const std::string why = gui::guarded(draw);
    if (why.empty()) return true;
    if (shown) *shown = false;
    m_status = part + (shown ? " closed: " : " stopped: ") + why;
    m_statusUntil = float(gui::time()) + 15.0f;
    if (std::string error = part + ": " + why; error != m_partError) {
        log::get(name())->error("{}{}. The rest of the editor goes on", error, shown ? " (the panel is closed)" : "");
        m_partError = std::move(error);
    }
    return false;
}

EditorModule::Note EditorModule::lastStatus() const {
    return { m_status, m_statusSerial, !m_status.empty() && float(gui::time()) < m_statusUntil };
}

EditorModule::Note EditorModule::lastToast() const { return { m_toastText, m_toastSerial, m_toastNew > 0 && gui::time() < m_toastUntil }; }

// Every set of m_status also sets m_statusUntil to a fresh time, so a change of it is a new note, even with the same words.
void EditorModule::trackNotes() {
    auto keep = [this](const std::string& text) {
        m_notes.push_back(text);
        if (m_notes.size() > 12) m_notes.erase(m_notes.begin());
    };
    if (m_statusUntil != m_statusSeenUntil || m_status != m_statusSeenText) {
        m_statusSeenUntil = m_statusUntil;
        m_statusSeenText = m_status;
        if (!m_status.empty()) {
            ++m_statusSerial;
            keep(m_status);
        }
    }
    if (m_toastNew > 0) {
        const std::string text = m_toastNew == 1 ? "A new error. Click to see it in Problems." : std::to_string(m_toastNew) + " new errors. Click to see them in Problems.";
        if (text != m_toastText || m_toastSerial == 0) {
            m_toastText = text;
            ++m_toastSerial;
            keep(text);
        }
    }
}

void EditorModule::throttleWhenIdle() {
    if (!m_app) return;
    static const float idleFps = [] {
        const char* v = dev::env("KHY_EDITOR_IDLE_FPS");
        return v && *v ? std::strtof(v, nullptr) : 10.0f;
    }();
    static const double idleAfter = [] {
        const char* v = dev::env("KHY_EDITOR_IDLE_AFTER");
        return v && *v ? std::strtod(v, nullptr) : 120.0;
    }();
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (m_lastInputAt == 0.0) m_lastInputAt = now; // opened and never touched counts from now
    // The assistant at work counts as use: it measures the game's frame rate, so the cap must not be what it sees.
    const bool working = assistantWorking();
    if (working) m_lastInputAt = now;
    m_app->setKeepFullSpeed(working);
    // Recordings and scripted runs (a fixed time step, an input tape) have no input and must run at their own speed.
    const bool scripted = dev::env("KHY_FIXED_DT") || m_app->inputTapePlaying() || dev::env("KHY_EDITOR_RUN");
    const bool idle = m_open && !scripted && idleFps > 0.0f && now - m_lastInputAt > idleAfter;
    if (idle && !m_idleCapped) {
        m_idleCapped = true;
        m_idleSavedLimit = m_app->frameRateLimit();
        m_app->setFrameRateLimit(idleFps);
        log::get(name())->info("The editor has had no input for {:.0f} s: drawing at {:.0f} fps until the next input", idleAfter, idleFps);
    } else if (!idle && m_idleCapped) {
        m_idleCapped = false;
        m_app->setFrameRateLimit(m_idleSavedLimit);
    }
}

void EditorModule::frameStart(const UpdateContext& ctx) {
    // The editor draws through the developer UI, so it stays while the editor is open: applying the settings (the game's
    // own menu, a script) turned it off and left the window with only the game's picture. Play gets what was asked for.
    if (m_open && m_app && !m_app->debugUi().visible()) {
        m_debugWasVisible = false;
        m_app->debugUi().setVisible(true);
    }
    // Edit mode: keys, mouse and pads reach the editor and its panels only, never the game (G142). Like Unity's Game
    // view focus and Godot's running game window: the game hears input in Play (Ctrl+G here, or F5 for the whole window).
    if (m_app) m_app->setGameInputBlocked(m_open && !m_gameInput);
    // Every change of pause in the log, and whether the editor's Pause/Play asked for it this frame or the last: when a
    // press "does not take", the log says whether it never came or something undid it (f6cf67b52 check).
    if (m_app && m_app->isPaused() != m_pausedSeen) {
        m_pausedSeen = m_app->isPaused();
        const int since = gui::frameCount() - m_pauseAskedFrame;
        if (since > 1) log::get(name())->info("the game is {} now, not by the editor's Pause or Play (frame {})", m_pausedSeen ? "paused" : "running", gui::frameCount());
    }
    trackNotes();
    throttleWhenIdle();
    terrainRemakeWhenDue(); // a Terrain row setting changed a moment ago (EditorTerrainUi.cpp)
    if (m_open) studioHookFrame(); // KHY_EDITOR_HOLD: opens the Studio for pictures
    if (m_app && !m_open) m_app->window().setTitleBarDrag(0); // the game's own top: no dragging there
    // Edit mode never keeps the mouse: a game that grabbed it (a click before the view was there, a menu closing, a
    // script) gives it back, and has it again with Game input or the editor closed (Kees 2026-11-27: "my mouse is lost").
    if (m_app) {
        if (m_open && !m_gameInput && !m_flying && m_app->window().mouseCaptured()) {
            m_app->window().setMouseCaptured(false);
            m_gameHadMouse = true;
        } else if (m_gameHadMouse && (!m_open || m_gameInput)) {
            m_app->window().setMouseCaptured(true);
            m_gameHadMouse = false;
        }
    }
    // See-through walls belong to the game: not drawn from the editor's free camera unless the toolbar says so.
    if (m_app) m_app->lighting().cutoutsPaused = m_open && m_freeCam && !m_prefs.seeThroughInEditor;
    // What the editor placed holds still while it is open: a dynamic prefab falls in Play (ScriptPrefabBodies.cpp).
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) scripts->setEditing(m_open);
    // The game's title and pause menus are the player's, never drawn over the editor (a project opens in edit mode).
    if (!m_shellHooked && m_app)
        if (auto* shell = m_app->getModule<GameShellModule>()) {
            shell->hidden = [this] { return m_open || m_openAtStart; };
            // Quit in a game the editor started (F5): the game stops and the editor comes back, as Unity's and Godot's
            // Play does (Kees 2026-12-03: "when you quit the game, it should stop and open the editor again").
            shell->onQuit = [this, shell] {
                if (m_open) return false;
                shell->closeMenu();
                m_app->setPaused(true);
                setOpen(true);
                m_status = "The game was quit: back in the editor, the game paused where it was (F5 plays it again).";
                m_statusUntil = float(gui::time()) + 6.0f;
                return true;
            };
            m_shellHooked = true;
        }
    // Meshes modules draw themselves note this tick at their draw while the editor is open (khy/EditorWatch.h).
    if (m_open) editor::watch::tick();
    // R7: once the editor is open it writes only into the open project (khy/Isolation.h). Armed again when the project
    // changes (the Projects page opens another one).
    if (m_open) {
        static std::string guarded = "\x01"; // nothing yet
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        std::string project = scripts ? scripts->projectFolder() : std::string();
        if (project.empty()) project = currentProjectFolder().string();
        if (project != guarded || !isolation::writesGuarded()) {
            guarded = project;
            isolation::guardWrites(project);
        }
    }
    if (m_openAtStart) {
        m_openAtStart = false;
        // The panels prefs.json keeps open come back first, so a start hook's panel (KHY_EDITOR_LEVEL=1 and the rest) is not
        // shut again by them at the first renderUi (proof-run fail on f6489df32: the Level panel only after View > Panels).
        loadPrefsOnce();
        setOpen(true);
        // Screenshots and tests: the scene view's tool and camera from the start.
        if (const char* t = dev::env("KHY_EDITOR_TOOL"); t && *t) {
            const std::string tool = t;
            m_tool = tool == "select" ? Tool::Select : tool == "rotate" ? Tool::Rotate : tool == "scale" ? Tool::Scale : Tool::Move;
        }
        if (const char* f = dev::env("KHY_EDITOR_FREECAM"); f && *f == '1') m_wantFreeCam = true;
        // KHY_EDITOR_UI_SCREEN / KHY_EDITOR_UI_PICK (pictures of the UI tab): start in the UI view, where they act.
        if (dev::env("KHY_EDITOR_UI_SCREEN") || dev::env("KHY_EDITOR_UI_PICK")) openView(Workspace::Ui);
        // KHY_EDITOR_VIEW=top[:frame]: the free camera looks straight down on everything shown, at that frame
        // (30 by default, once the game has placed its level), for pictures of a level's plan (task 162f).
        if (const char* v = dev::env("KHY_EDITOR_VIEW"); v && std::strncmp(v, "top", 3) == 0) {
            m_topViewAt = 30;
            if (v[3] == ':' && v[4] >= '0' && v[4] <= '9') m_topViewAt = khy::toInt(v + 4);
        }
        // A graph file, an example's block id ("bat") or "new": opens the Node Graph tab with it.
        if (const char* g = dev::env("KHY_EDITOR_GRAPH"); g && *g) openGraph(g);
        // A player or state machine by (part of) its name: the Animation / State Machine panel shows it once it exists.
        if (const char* a = dev::env("KHY_EDITOR_ANIM"); a && *a) watchFor(true, a);
        if (const char* m = dev::env("KHY_EDITOR_MACHINE"); m && *m) watchFor(false, m);
        if (const char* c = dev::env("KHY_EDITOR_CLIP"); c && *c) {
            watchForClip(c);
            // KHY_EDITOR_CLIP_OPEN=1: also opens the Clip Viewer panel on it (without it the panel stays shut until a menu opens it).
            if (const char* o = dev::env("KHY_EDITOR_CLIP_OPEN"); o && *o == '1') {
                const std::string spec = c;
                const size_t colon = spec.find(':');
                showClipsAt(spec.substr(0, colon), colon == std::string::npos ? std::string() : spec.substr(colon + 1), 0.0f, std::string(), false);
            }
        }
        // KHY_EDITOR_LOOK=golden_hour:fog (or 1, or :colour): the Lighting panel, that mood and tab, once the game has set its own.
        if (const char* l = dev::env("KHY_EDITOR_LOOK"); l && *l) watchForLook(l);
        // KHY_EDITOR_WEATHER=storm (or rain:20, or 1): the Lighting panel's Weather view, changing to it.
        if (const char* w = dev::env("KHY_EDITOR_WEATHER"); w && *w) watchForWeather(w);
        // KHY_EDITOR_CLOTH=blanket (or 1): the Cloth panel, picking the first cloth with that in its name once one exists.
        if (const char* c = dev::env("KHY_EDITOR_CLOTH"); c && *c) showCloth(std::strcmp(c, "1") == 0 ? std::string() : std::string(c));
        // KHY_EDITOR_HAIR=afro (or 1): the Hair panel, picking the first hair with that in its name once one exists.
        // KHY_EDITOR_ZONES=door (or 1): the Zones panel (KHY_EDITOR_ZONES_STEP: add, sphere, capsule, next, move, grow, save).
        // KHY_EDITOR_WIRES=1: the Wires panel (KHY_EDITOR_WIRES_STEP: zones, wire, fire, lua, save).
        // KHY_EDITOR_LEVEL=1: the Level panel (KHY_EDITOR_LEVEL_STEP: room, leak, post, door, window, open, fix, problems, save, bake, edges, big, import:<file>,
        // level:<name>, pick:<words>, move:<dx dy dz>).
        // KHY_EDITOR_THINGS=1: the Things panel (KHY_EDITOR_THINGS_STEP: demo, next, save).
        if (const char* tn = dev::env("KHY_EDITOR_THINGS"); tn && *tn) showThings();
        if (const char* ln = dev::env("KHY_EDITOR_LEVEL"); ln && *ln) showLevel();
        if (const char* wn = dev::env("KHY_EDITOR_WIRES"); wn && *wn) showWires();
        if (const char* zn = dev::env("KHY_EDITOR_ZONES"); zn && *zn) showZones(std::strcmp(zn, "1") == 0 ? std::string() : std::string(zn));
        if (dev::flag("KHY_EDITOR_ASSISTANT")) showAssistant(); // KHY_EDITOR_ASSISTANT=1: the AI assistant open (pictures, tests)
        // KHY_EDITOR_DOCS=timer.Create (or 1): the Docs panel on that function (KHY_EDITOR_DOCS_STEP: recipes, functions, search:<words>, recipe, source, back).
        if (const char* dc = dev::env("KHY_EDITOR_DOCS"); dc && *dc) showDocs(std::strcmp(dc, "1") == 0 ? std::string() : std::string(dc));
        // KHY_EDITOR_CROWD=wild (or 1): the Crowd panel, picking the first AI world or crowd with that in its name once one exists.
        if (const char* w = dev::env("KHY_EDITOR_CROWD"); w && *w) showCrowd(std::strcmp(w, "1") == 0 ? std::string() : std::string(w));
        // KHY_EDITOR_DEP=scene: the Dependencies window reading the open scene (a wire step "win" adds door -> game.win).
        // A list works too: KHY_EDITOR_DEP=scene,kids reads the scene, then turns Kids mode on.
        if (const char* dn = dev::env("KHY_EDITOR_DEP"); dn && *dn) {
            std::string rest = dn;
            while (!rest.empty()) {
                const size_t comma = rest.find(',');
                const std::string one = rest.substr(0, comma);
                rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);
                dependenciesAction(one == "scene" ? "fromScene" : one.c_str());
            }
        }
        // KHY_EDITOR_PROCESS=sampleBroken,kids (or 1): the Game process window, then those actions
        // (new, open, save, undo, redo, tidy, kids, up, fit, sampleGood, sampleBroken, watch); KHY_PROCESS_FILE opens a file.
        // Later in the run: KHY_EDITOR_RUN="120:process.watch" (the first process a script loaded).
        if (const char* pn = dev::env("KHY_EDITOR_PROCESS"); pn && *pn) {
            showProcess();
            std::string rest = pn;
            while (!rest.empty()) {
                const size_t comma = rest.find(',');
                const std::string one = rest.substr(0, comma);
                rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);
                if (one != "1") processAction(one.c_str());
            }
        }
        if (const char* h = dev::env("KHY_EDITOR_HAIR"); h && *h) showHair(std::strcmp(h, "1") == 0 ? std::string() : std::string(h));
    }
    if (m_wantFreeCam && m_app && m_frames++ >= 2) { // after the game has placed its camera
        m_wantFreeCam = false;
        setFreeCamera(true);
        if (const char* f = dev::env("KHY_EDITOR_FRAME"); f && *f == '1') frameSelection();
    }
    if (m_topViewAt > 0) --m_topViewAt; // counts down the frames
    else if (m_topViewAt == 0 && m_app) {
        m_topViewAt = -1;
        if (!topView()) log::get(name())->warn("KHY_EDITOR_VIEW=top: nothing shown to look down on yet (a later frame: top:<frame>)");
    }
    padTapeFrame();
    padFrame(ctx.dt); // a controller drives the editor (task 79, EditorPadUi.cpp)
    updateFlight(ctx.dt);
    updateWorkLight();
    // KHY_EDITOR_DUMP=file[:frame]: what the scene tree shows, as text, once the game has run a while (task 158).
    if (m_dumpAt == -1) {
        m_dumpAt = -2;
        if (const char* d = dev::env("KHY_EDITOR_DUMP"); d && *d) {
            std::string spec = d;
            m_dumpAt = 120;
            if (const size_t colon = spec.rfind(':'); colon != std::string::npos && colon + 1 < spec.size() &&
                                                      spec.find_first_not_of("0123456789", colon + 1) == std::string::npos) {
                m_dumpAt = std::stoi(spec.substr(colon + 1));
                spec.resize(colon);
            }
            m_dumpPath = spec;
            isolation::allowWritesIn(std::filesystem::absolute(spec).parent_path()); // asked for by name on the command line
        }
    }
    if (m_dumpAt >= 0 && m_dumpFrames++ == m_dumpAt) {
        watchRefresh();
        const std::string text = dumpScene();
        khy::isolation::ofstream f(m_dumpPath, std::ios::binary);
        f << text;
        const size_t counts = text.find("counts:");
        const std::string summary = counts == std::string::npos ? std::string() : text.substr(counts, text.find('\n', counts) - counts);
        if (f) log::get(name())->info("Scene dump written to {}: {}", m_dumpPath, summary);
        else log::get(name())->error("KHY_EDITOR_DUMP: could not write {}", m_dumpPath);
    }
}

// editor.* in Lua (developer builds): the editor's edits from a script or the
// console, the same steps the panels make (undo, save and all).
void EditorModule::bindLua() {
    // Modules start in their own order: the scripts may not have their VM
    // yet when this one starts, so the editor binds on its first frame.
    auto* scripts = m_app->getModule<ScriptModule>();
    if (m_luaBound || !scripts || !scripts->hasVm()) return;
    m_luaBound = true;
    ScriptVM& vm = scripts->vm();
    // editor.open([on]) -> open
    vm.registerFunction("editor", "open", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) setOpen(lua_toboolean(L, 1));
        lua_pushboolean(L, m_open);
        return 1;
    });
    // editor.place(instance, {pos=, yaw=, pitch=, roll=, scale=, tint=, visible=}) -> its saved key; what is left out stays
    vm.registerFunction("editor", "place", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        auto* models = m_app->getModule<ModelModule>();
        if (!models) return luaL_error(L, "editor.place: no models in this game");
        PlacedOverride p = decomposePlacement(models->transform(inst));
        p.tint = models->instanceTint(inst);
        p.visible = models->instanceVisible(inst);
        p.position = ScriptVM::fieldVec3(L, 2, "pos", p.position);
        p.yawDegrees = ScriptVM::fieldNumber(L, 2, "yaw", p.yawDegrees);
        p.pitchDegrees = ScriptVM::fieldNumber(L, 2, "pitch", p.pitchDegrees); // tilt (row 22)
        p.rollDegrees = ScriptVM::fieldNumber(L, 2, "roll", p.rollDegrees);
        lua_getfield(L, 2, "scale");
        if (lua_isnumber(L, -1)) p.scale = glm::vec3(float(lua_tonumber(L, -1)));
        lua_pop(L, 1);
        p.scale = ScriptVM::fieldVec3(L, 2, "scale", p.scale);
        p.tint = ScriptVM::fieldVec3(L, 2, "tint", p.tint);
        lua_getfield(L, 2, "visible");
        if (lua_isboolean(L, -1)) p.visible = lua_toboolean(L, -1);
        lua_pop(L, 1);
        const std::string key = placeModel(inst, p);
        if (key.empty()) return luaL_error(L, "editor.place: %d is not a model a script placed", int(inst));
        lua_pushstring(L, key.c_str());
        return 1;
    });
    // editor.lock(instance[, on]) -> locked: the Scene tree's padlock (stays put, is not picked); one undo step
    vm.registerFunction("editor", "lock", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        auto* models = m_app->getModule<ModelModule>();
        if (!models || models->instanceModel(inst) == 0)
            return luaL_error(L, "editor.lock: %d is not a model", int(inst));
        const Item it{ Item::Kind::Model, inst, std::string() };
        if (!lua_isnoneornil(L, 2)) setItemLocked(it, lua_toboolean(L, 2));
        lua_pushboolean(L, itemLocked(it));
        return 1;
    });
    // editor.visible(instance[, on]) -> shown: the Scene tree's eye; kept by Save for a model a script or the editor placed
    vm.registerFunction("editor", "visible", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        const Item it{ Item::Kind::Model, inst, std::string() };
        if (!lua_isnoneornil(L, 2) && !setItemHidden(it, !lua_toboolean(L, 2))) return luaL_error(L, "editor.visible: %s", m_builderNote.c_str());
        lua_pushboolean(L, !itemHidden(it));
        return 1;
    });
    // editor.look{exposure=, sunFrom=, sunHeight=, sun=, fill=, fog=}: the mood's values, as the inspector edits them
    vm.registerFunction("editor", "look", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (m_app->mood().name.empty()) return luaL_error(L, "editor.look: no mood is set");
        const Mood before = m_app->mood();
        Mood after = before;
        after.exposure = ScriptVM::fieldNumber(L, 1, "exposure", after.exposure);
        after.sunAzimuthDegrees = ScriptVM::fieldNumber(L, 1, "sunFrom", after.sunAzimuthDegrees);
        lua_getfield(L, 1, "sunHeight");
        if (lua_isnumber(L, -1)) after.sunElevationDegrees = float(lua_tonumber(L, -1));
        lua_pop(L, 1);
        after.sunIntensity = ScriptVM::fieldNumber(L, 1, "sun", after.sunIntensity);
        after.fillIntensity = ScriptVM::fieldNumber(L, 1, "fill", after.fillIntensity);
        after.fog.density = ScriptVM::fieldNumber(L, 1, "fog", after.fog.density);
        m_app->setMoodValues(after);
        m_moodEdited = true;
        Application* app = m_app;
        m_undo.push({ "Mood " + after.name, [app, before] { app->setMoodValues(before); }, [app, after] { app->setMoodValues(after); } });
        return 0;
    });
    // editor.light(slot, {pos=, color=, intensity=, range=, dir=, inner=, outer=}) -> its saved key: a light a script placed (light.point, light.spot)
    vm.registerFunction("editor", "light", [this, scripts](lua_State* L) {
        const int slot = int(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        const std::string key = scripts->lightKey(slot);
        if (key.empty()) return luaL_error(L, "editor.light: %d is not a light a script placed", slot);
        const Light& li = m_app->lighting().at(slot);
        const LightOverride before = LightOverride::of(li);
        LightOverride after = before;
        after.position = ScriptVM::fieldVec3(L, 2, "pos", after.position);
        after.color = ScriptVM::fieldVec3(L, 2, "color", after.color);
        after.intensity = ScriptVM::fieldNumber(L, 2, "intensity", after.intensity);
        after.range = ScriptVM::fieldNumber(L, 2, "range", after.range);
        after.travels = ScriptVM::fieldVec3(L, 2, "dir", after.travels); // G837: a spot's cone
        after.spotInner = ScriptVM::fieldNumber(L, 2, "inner", after.spotInner);
        after.spotOuter = ScriptVM::fieldNumber(L, 2, "outer", after.spotOuter);
        applyLight(key, after);
        m_undo.push({ "Edit " + key, [this, key, before] { applyLight(key, before); }, [this, key, after] { applyLight(key, after); } });
        lua_pushstring(L, key.c_str());
        return 1;
    });
    // editor.group(instance, "name"): the scene tree's Put in group ("" takes it out), one undo step
    vm.registerFunction("editor", "group", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        auto* models = m_app->getModule<ModelModule>();
        if (!models) return luaL_error(L, "editor.group: no models in this game");
        setModelGroup(inst, luaL_checkstring(L, 2));
        return 0;
    });
    // editor.rename(instance, "Big oak"): the scene tree's Rename (F2), one undo step ("" takes the name off).
    vm.registerFunction("editor", "rename", [this](lua_State* L) {
        setModelName(uint32_t(luaL_checkinteger(L, 1)), luaL_checkstring(L, 2));
        return 0;
    });
    // editor.renameGroup("Trees", "Park/Trees"): the group and everything in it, one undo step.
    // editor.groupInfo("Trees"[, {icon = "tree"}]) -> {id =, icon =, script =}: the group's id (made on first use) and icon.
    vm.registerFunction("editor", "renameGroup", [this](lua_State* L) {
        renameGroup(luaL_checkstring(L, 1), luaL_checkstring(L, 2));
        return 0;
    });
    vm.registerFunction("editor", "groupInfo", [this](lua_State* L) {
        const std::string path = luaL_checkstring(L, 1);
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return luaL_error(L, "editor.groupInfo: no scripts in this game");
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "icon");
            if (lua_isstring(L, -1)) setGroupIcon(path, lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        const std::string id = groupId(path);
        const EditorOverrides::GroupInfo& gi = s->placedGroupInfo()[path];
        lua_createtable(L, 0, 3);
        lua_pushstring(L, id.c_str());
        lua_setfield(L, -2, "id");
        lua_pushstring(L, gi.icon.c_str());
        lua_setfield(L, -2, "icon");
        lua_pushstring(L, gi.script.c_str());
        lua_setfield(L, -2, "script");
        return 1;
    });
    // The level builder (task 158-4): editor.add(asset, pos[, yaw]) -> instance; editor.duplicate(inst) -> the copy;
    // editor.delete(inst); editor.drop(inst) -> landed. The same steps as the asset browser, Ctrl+D, Del and End.
    vm.registerFunction("editor", "add", [this](lua_State* L) {
        const std::string asset = luaL_checkstring(L, 1);
        const uint32_t inst = placeAsset(asset, ScriptVM::toVec3(L, 2, glm::vec3(0.0f)), float(luaL_optnumber(L, 3, 0.0)));
        if (!inst) {
            lua_pushnil(L);
            lua_pushstring(L, m_builderNote.c_str());
            return 2;
        }
        lua_pushinteger(L, lua_Integer(inst));
        return 1;
    });
    // Prefabs (task 158-5): editor.part(name) picks a part of the picked copy (the gizmo moves it; "" the copy again);
    // editor.makePrefab(inst) -> true, message: a prefab file from that model, as the inspector's Make prefab.
    vm.registerFunction("editor", "part", [this](lua_State* L) {
        m_prefabPart = luaL_checkstring(L, 1);
        m_prefabPartOf = m_hasSelection ? m_selected.id : 0;
        auto* scriptsHere = m_app->getModule<ScriptModule>();
        const std::string* name = scriptsHere && m_hasSelection ? scriptsHere->prefabOf(m_selected.id) : nullptr;
        const prefab::Prefab* p = name ? scriptsHere->prefabs().get(*name) : nullptr;
        lua_pushboolean(L, p && p->find(m_prefabPart) >= 0);
        return 1;
    });
    // editor.run(command) -> true when the command ran: any command of the palette ("scene.frame", "view.assets").
    vm.registerFunction("editor", "run", [this](lua_State* L) {
        lua_pushboolean(L, runCommand(luaL_checkstring(L, 1)));
        return 1;
    });
    // editor.texture(file [, everyCopy]) -> true, or false + why: the selected model's texture (Surfaces); "" its own.
    vm.registerFunction("editor", "texture", [this](lua_State* L) {
        std::string why;
        const bool ok = setSelectedTexture(luaL_checkstring(L, 1), lua_toboolean(L, 2) != 0, &why);
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // editor.paint({main, secondary, tertiary, decal} [, everyCopy]) -> true, or false + why: the selected model's paint
    // (Surfaces > Paint, kept by Save); colours {r, g, b} 0..1, decal a picture file; {} takes it off.
    vm.registerFunction("editor", "paint", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Paint paint;
        for (const auto& [field, colour] : { std::pair<const char*, std::optional<glm::vec3>*>{ "main", &paint.main }, { "secondary", &paint.secondary }, { "tertiary", &paint.tertiary } }) {
            lua_getfield(L, 1, field);
            if (lua_istable(L, -1)) colour->emplace(glm::clamp(ScriptVM::toVec3(L, -1, glm::vec3(1.0f)), glm::vec3(0.0f), glm::vec3(1.0f)));
            lua_pop(L, 1);
        }
        lua_getfield(L, 1, "decal");
        if (lua_type(L, -1) == LUA_TSTRING) paint.decal = lua_tostring(L, -1);
        lua_pop(L, 1);
        std::string why;
        const bool ok = setSelectedPaint(paint, lua_toboolean(L, 2) != 0, &why);
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // editor.faces(on): marks the selected model's faces, front and back, as Surfaces > Show faces.
    vm.registerFunction("editor", "faces", [this](lua_State* L) {
        showFaces(lua_toboolean(L, 1) != 0);
        return 0;
    });
    // editor.shape(name) -> true when the picked model's interactions have that shape: the gizmo moves it ("" the model again).
    // A slot (G135) also gives {kind, bone, pos, rot, fits}: its frame in its bone's space, for the character viewer.
    vm.registerFunction("editor", "shape", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const bool ok = pickInteractShape(name);
        lua_pushboolean(L, ok);
        auto* scriptsHere = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!ok || !scriptsHere || name.empty() || m_selected.kind != Item::Kind::Model) return 1;
        const interact::Entry* e = scriptsHere->interactionsOf(m_selected.id);
        const int i = e ? e->find(name) : -1;
        if (i < 0 || e->shapes[size_t(i)].kind != interact::ShapeKind::Slot) return 1;
        const interact::Shape& s = e->shapes[size_t(i)];
        lua_createtable(L, 0, 5);
        lua_pushstring(L, "slot");
        lua_setfield(L, -2, "kind");
        lua_pushstring(L, s.bone.c_str());
        lua_setfield(L, -2, "bone");
        ScriptVM::pushVec3(L, s.position);
        lua_setfield(L, -2, "pos");
        ScriptVM::pushVec3(L, s.rotationDegrees);
        lua_setfield(L, -2, "rot");
        lua_createtable(L, int(s.fits.size()), 0);
        for (size_t k = 0; k < s.fits.size(); ++k) {
            lua_pushstring(L, s.fits[k].c_str());
            lua_rawseti(L, -2, lua_Integer(k) + 1);
        }
        lua_setfield(L, -2, "fits");
        return 2;
    });
    // editor.tag(inst, tag, on [, thisCopy]) -> ok [, why]: gives a model a tag or takes it off, for every copy of its asset or
    // (thisCopy) only this one, as the Interactions section's tag buttons and Only this copy do (task 158-10).
    vm.registerFunction("editor", "tag", [this](lua_State* L) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        const std::string tag = luaL_checkstring(L, 2);
        const bool on = lua_toboolean(L, 3) != 0, thisCopy = lua_toboolean(L, 4) != 0;
        auto* scriptsHere = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        std::string why = scriptsHere ? "" : "no scripts";
        bool ok = false;
        if (scriptsHere) {
            std::vector<std::string> tags = scriptsHere->tagsOf(inst);
            tags.erase(std::remove(tags.begin(), tags.end(), tag), tags.end());
            if (on) tags.push_back(tag);
            ok = putTags(inst, thisCopy, &tags, &why);
        }
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    vm.registerFunction("editor", "makePrefab", [this](lua_State* L) {
        std::string msg;
        lua_pushboolean(L, makePrefabFrom(uint32_t(luaL_checkinteger(L, 1)), &msg));
        lua_pushstring(L, msg.c_str());
        return 2;
    });
    auto pickModel = [this](lua_State* L, const char* what) {
        const auto inst = uint32_t(luaL_checkinteger(L, 1));
        for (const Item& it : outline())
            if (it.kind == Item::Kind::Model && it.id == inst) {
                m_selected = it;
                m_hasSelection = true;
                return true;
            }
        khy::luaError(L, "%s: %d is not a model", what, int(inst));
        return false;
    };
    // Task 79: what the controller does, from Lua too.
    // editor.move(inst, {x, y, z} [, turnDegrees]) -> ok [, why]: moves a model by that much and turns it, one undo step (the D-pad).
    // inst nil: whatever is picked (select NAME on the live link): a static body with its look, a breakable, a light too.
    vm.registerFunction("editor", "move", [this, pickModel](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) pickModel(L, "editor.move");
        const bool ok = nudgeSelection(ScriptVM::toVec3(L, 2, glm::vec3(0.0f)), float(luaL_optnumber(L, 3, 0.0)));
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, m_builderNote.c_str());
        return 2;
    });
    // editor.selected() -> the picked model's instance, or nil.
    vm.registerFunction("editor", "selected", [this](lua_State* L) {
        if (m_hasSelection && m_selected.kind == Item::Kind::Model) lua_pushinteger(L, lua_Integer(m_selected.id));
        else lua_pushnil(L);
        return 1;
    });
    // editor.camera([{pos=, yaw=, pitch=}]) -> pos, yaw, pitch, look: the editor's own camera (turned on), degrees; what is
    // left out stays. {pos=, look=}: stands at pos and looks at the point look (BUILD 19 Dec: a proof picture of a terrain
    // cut hole needs the camera on that spot); look also comes back, the point it looks at now.
    vm.registerFunction("editor", "camera", [this](lua_State* L) {
        setFreeCamera(true);
        if (lua_istable(L, 1)) {
            m_fly.position = ScriptVM::fieldVec3(L, 1, "pos", m_fly.position);
            lua_getfield(L, 1, "look");
            const bool aimed = lua_istable(L, -1);
            lua_pop(L, 1);
            if (aimed) {
                const glm::vec3 look = ScriptVM::fieldVec3(L, 1, "look", m_fly.position);
                if (glm::length(look - m_fly.position) < 1e-4f) return luaL_error(L, "editor.camera: pos and look are the same point");
                m_fly.lookFrom(m_fly.position, look);
            } else {
                m_fly.yaw = glm::radians(ScriptVM::fieldNumber(L, 1, "yaw", glm::degrees(m_fly.yaw)));
                m_fly.pitch = glm::radians(std::clamp(ScriptVM::fieldNumber(L, 1, "pitch", glm::degrees(m_fly.pitch)), -89.0f, 89.0f));
            }
        }
        ScriptVM::pushVec3(L, m_fly.position);
        lua_pushnumber(L, double(glm::degrees(m_fly.yaw)));
        lua_pushnumber(L, double(glm::degrees(m_fly.pitch)));
        ScriptVM::pushVec3(L, m_fly.position + m_fly.forward() * m_fly.focus);
        return 4;
    });
    // editor.snap([metres [, degrees]]) -> metres, degrees: the grid step and the turn step (0 metres turns snapping off).
    vm.registerFunction("editor", "snap", [this](lua_State* L) {
        if (lua_isnumber(L, 1)) {
            const float m = float(lua_tonumber(L, 1));
            m_prefs.snap = m > 0.0f;
            if (m > 0.0f) m_prefs.snapMove = m;
        }
        if (lua_isnumber(L, 2)) m_prefs.snapAngle = std::max(float(lua_tonumber(L, 2)), 1.0f);
        lua_pushnumber(L, m_prefs.snap ? double(m_prefs.snapMove) : 0.0);
        lua_pushnumber(L, double(m_prefs.snapAngle));
        return 2;
    });
    // editor.where(inst) -> pos, scale: where any model stands now and how big it is per axis (tests and the console; models.position is for a script's own).
    vm.registerFunction("editor", "where", [this](lua_State* L) {
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        if (!models || !models->instanceModel(inst)) {
            lua_pushnil(L);
            return 1;
        }
        const glm::mat4 m = models->transform(inst);
        ScriptVM::pushVec3(L, glm::vec3(m[3]));
        ScriptVM::pushVec3(L, glm::vec3(glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2]))));
        return 2;
    });
    // editor.model([asset | step [, byPack]]) -> the asset Place and the controller's Y put down: sets it, or steps through the browser.
    vm.registerFunction("editor", "model", [this](lua_State* L) {
        if (lua_type(L, 1) == LUA_TSTRING) m_assetPicked = lua_tostring(L, 1);
        else if (lua_isnumber(L, 1)) stepPickedAsset(lua_tonumber(L, 1) < 0 ? -1 : 1, lua_toboolean(L, 2) != 0);
        lua_pushstring(L, m_assetPicked.c_str());
        return 1;
    });
    // editor.placeHere([asset]) -> instance, or nil + why: that model (or the picked one) where the middle of the view looks (Y).
    vm.registerFunction("editor", "placeHere", [this](lua_State* L) {
        const std::string asset = luaL_optstring(L, 1, m_assetPicked.c_str());
        const uint32_t inst = asset.empty() ? 0 : placeAtViewCentre(asset);
        if (!inst) {
            lua_pushnil(L);
            lua_pushstring(L, asset.empty() ? "no model picked (editor.model)" : m_builderNote.empty() ? "the scene view isn't showing" : m_builderNote.c_str());
            return 2;
        }
        lua_pushinteger(L, lua_Integer(inst));
        return 1;
    });
    // editor.select(inst): picks a model as a click does (the inspector and gizmo follow).
    vm.registerFunction("editor", "select", [pickModel](lua_State* L) {
        pickModel(L, "editor.select");
        return 0;
    });
    vm.registerFunction("editor", "duplicate", [this, pickModel](lua_State* L) {
        pickModel(L, "editor.duplicate");
        if (!duplicateSelection()) {
            lua_pushnil(L);
            lua_pushstring(L, m_builderNote.c_str());
            return 2;
        }
        lua_pushinteger(L, lua_Integer(m_selected.id));
        return 1;
    });
    vm.registerFunction("editor", "delete", [this, pickModel](lua_State* L) {
        pickModel(L, "editor.delete");
        lua_pushboolean(L, deleteSelection());
        return 1;
    });
    // editor.moveIntoScene(file) -> how many moved, what happened (G899: File > Move Script Content into Scene, for one script
    // file such as "town1.lua"; with no file, the picked things, as the Scene tree's Move into Scene).
    vm.registerFunction("editor", "moveIntoScene", [this](lua_State* L) {
        std::string note;
        size_t n = 0;
        if (lua_isnoneornil(L, 1)) n = m_hasSelection ? moveIntoScene(pickedAll(), &note) : 0;
        else n = moveScriptIntoScene(luaL_checkstring(L, 1), &note);
        if (note.empty()) note = "nothing is picked";
        lua_pushinteger(L, lua_Integer(n));
        lua_pushstring(L, note.c_str());
        return 2;
    });
    vm.registerFunction("editor", "drop", [this, pickModel](lua_State* L) {
        pickModel(L, "editor.drop");
        lua_pushboolean(L, dropSelectionToSurface());
        return 1;
    });
    vm.registerFunction("editor", "undo", [this](lua_State* L) { lua_pushboolean(L, undo()); return 1; });
    vm.registerFunction("editor", "redo", [this](lua_State* L) { lua_pushboolean(L, redo()); return 1; });
    vm.registerFunction("editor", "dirty", [this](lua_State* L) { lua_pushboolean(L, m_undo.dirty()); return 1; });
    // editor.save() -> ok, what happened
    vm.registerFunction("editor", "save", [this](lua_State* L) {
        std::string message;
        const bool ok = save(&message);
        lua_pushboolean(L, ok);
        lua_pushstring(L, message.c_str());
        return 2;
    });
}

bool EditorModule::groupAllHidden(const std::vector<uint32_t>& members) const {
    auto* models = m_app->getModule<ModelModule>();
    return models && !members.empty() && std::none_of(members.begin(), members.end(), [&](uint32_t id) { return models->instanceVisible(id); });
}

bool EditorModule::groupAllLocked(const std::vector<uint32_t>& members) const {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    return models && !members.empty() && std::all_of(members.begin(), members.end(), [&](uint32_t id) {
        const std::string key = scripts ? scripts->placedKey(id) : std::string();
        return !scripts || key.empty() ? models->locked(id) : scripts->placedLocked(key);
    });
}

void EditorModule::setGroupHidden(const std::vector<uint32_t>& members, bool hidden) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return;
    struct Was { std::string key; uint32_t id; bool visible; };
    auto was = std::make_shared<std::vector<Was>>();
    for (const uint32_t id : members) was->push_back({ scripts->placedKey(id), id, models->instanceVisible(id) });
    auto apply = [this, was](bool restore, bool hide) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        if (!m || !s) return;
        for (const Was& w : *was) {
            const bool visible = restore ? w.visible : !hide;
            const uint32_t id = w.key.empty() ? w.id : s->placedInstance(w.key);
            if (!id) continue;
            if (w.key.empty()) {
                m->setVisible(id, visible);
                continue;
            }
            PlacedOverride p = decomposePlacement(m->transform(id));
            p.tint = m->instanceTint(id);
            p.visible = visible;
            applyPlacement(w.key, p);
        }
    };
    apply(false, hidden);
    m_undo.push({ hidden ? "Hide group" : "Show group", [apply, hidden] { apply(true, hidden); }, [apply, hidden] { apply(false, hidden); } });
}

void EditorModule::setGroupLocked(const std::vector<uint32_t>& members, bool locked) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return;
    struct Was { std::string key; uint32_t id; bool locked; };
    auto was = std::make_shared<std::vector<Was>>();
    for (const uint32_t id : members) {
        const std::string key = scripts->placedKey(id);
        was->push_back({ key, id, key.empty() ? models->locked(id) : scripts->placedLocked(key) });
    }
    auto apply = [this, was](bool restore, bool lock) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        if (!m || !s) return;
        for (const Was& w : *was) {
            const bool on = restore ? w.locked : lock;
            if (w.key.empty()) m->setLocked(w.id, on);
            else s->setPlacedLocked(w.key, on);
        }
    };
    apply(false, locked);
    m_undo.push({ locked ? "Lock group" : "Unlock group", [apply, locked] { apply(true, locked); }, [apply, locked] { apply(false, locked); } });
}

// Put in group on a row that is one of several picked: every picked model goes in, as one undo step (editor usability
// log 19 Dec row 17: two tiles picked, right-click > Put in group, only the right-clicked one went in).
void EditorModule::groupPicked(const Item& clicked, const std::string& group) {
    if (!inPicked(clicked) || m_alsoPicked.empty()) {
        setModelGroup(clicked.id, group);
        return;
    }
    const std::vector<Item> all = pickedAll();
    const size_t from = m_undo.mark();
    size_t n = 0;
    for (const Item& it : all)
        if (it.kind == Item::Kind::Model) {
            setModelGroup(it.id, group);
            ++n;
        }
    m_undo.mergeFrom(from, (group.empty() ? "Take " + std::to_string(n) + " out of group" : "Put " + std::to_string(n) + " in group " + group));
}

bool EditorModule::hidePicked(const Item& clicked, bool hidden) {
    if (!inPicked(clicked) || m_alsoPicked.empty()) return setItemHidden(clicked, hidden);
    const std::vector<Item> all = pickedAll();
    const size_t from = m_undo.mark();
    bool any = false;
    for (const Item& it : all)
        if (itemHidden(it) != hidden) any = setItemHidden(it, hidden) || any;
    m_undo.mergeFrom(from, (hidden ? "Hide " : "Show ") + std::to_string(all.size()) + " things");
    return any;
}

bool EditorModule::severalGizmo(GizmoTarget& out) {
    const std::vector<Item> all = pickedAll();
    if (all.size() < 2) return false;
    std::vector<Item> moving;
    glm::vec3 centre(0.0f);
    for (const Item& it : all) {
        GizmoTarget t;
        if (!gizmoTarget(it, t) || !t.set || !(t.allowed & gui::gizmo::Translate)) continue;
        moving.push_back(it);
        centre += glm::vec3(t.matrix[3]);
    }
    if (moving.empty()) return false;
    out.matrix = glm::translate(glm::mat4(1.0f), centre / float(moving.size()));
    out.allowed = out.fallback = gui::gizmo::Translate;
    out.label = std::to_string(moving.size()) + " things";
    out.set = [this, moving](const glm::mat4& to) {
        std::vector<GizmoTarget> targets;
        glm::vec3 now(0.0f);
        for (const Item& it : moving) {
            GizmoTarget t;
            if (!gizmoTarget(it, t) || !t.set) continue;
            now += glm::vec3(t.matrix[3]);
            targets.push_back(std::move(t));
        }
        if (targets.empty()) return;
        const glm::vec3 delta = glm::vec3(to[3]) - now / float(targets.size());
        if (glm::dot(delta, delta) < 1e-10f) return;
        for (GizmoTarget& t : targets) {
            glm::mat4 m = t.matrix;
            m[3] += glm::vec4(delta, 0.0f);
            t.set(m);
        }
    };
    return true;
}

std::string EditorModule::editKey(const Item& item) const {
#if KHY_ENABLE_JOLT
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return {};
    if (item.kind == Item::Kind::Body) return scripts->bodyKey(item.id);
    if (item.kind == Item::Kind::Soft) return breakableKey(item.id);
#endif
    return {};
}

bool EditorModule::groupGizmo(GizmoTarget& out) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || m_inspectGroup.empty()) return false;
    const std::vector<uint32_t> all = models->inGroup(m_inspectGroup);
    std::set<std::string> keys;
    for (const uint32_t id : all)
        if (const std::string key = scripts->placedKey(id); !key.empty()) keys.insert(key);
    // The ones that move: unlocked, and not hung under another of the group (that one brings it along).
    std::vector<std::pair<std::string, uint32_t>> moving;
    glm::vec3 centre(0.0f);
    for (const uint32_t id : all) {
        const std::string key = scripts->placedKey(id);
        if (key.empty() ? models->locked(id) : scripts->placedLocked(key)) continue;
        if (!key.empty() && keys.count(scripts->placedParent(key))) continue;
        moving.emplace_back(key, id);
        centre += glm::vec3(models->transform(id)[3]);
    }
    // Its lights come along (19 Dec: a lamp and its lights are one group): each by its own handles.
    std::vector<Item> lights;
    for (const Item& l : groupLights(m_inspectGroup)) {
        GizmoTarget t;
        if (itemLocked(l) || !gizmoTarget(l, t) || !t.set || !(t.allowed & gui::gizmo::Translate)) continue;
        lights.push_back(l);
        centre += glm::vec3(t.matrix[3]);
    }
    if (moving.empty() && lights.empty()) return false;
    // A hidden group (its eye off: every model and light in it hidden) shows no handles: there is nothing to see move (BUILD
    // 19 Dec, g2_hidden drew its gizmo). One that is partly hidden still moves all it holds.
    const bool anyShown = std::any_of(all.begin(), all.end(), [&](uint32_t id) { return models->instanceVisible(id); }) ||
                          std::any_of(lights.begin(), lights.end(), [&](const Item& l) { return !itemHidden(l); });
    if (!anyShown) return false;
    out.matrix = glm::translate(glm::mat4(1.0f), centre / float(moving.size() + lights.size()));
    out.allowed = out.fallback = gui::gizmo::Translate;
    out.label = "Group " + m_inspectGroup;
    out.set = [this, moving, lights](const glm::mat4& to) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        if (!m || !s) return;
        auto now = [&](const std::pair<std::string, uint32_t>& one) { return one.first.empty() ? one.second : s->placedInstance(one.first); };
        glm::vec3 at(0.0f);
        for (const auto& one : moving) at += glm::vec3(m->transform(now(one))[3]);
        std::vector<GizmoTarget> lightTargets;
        for (const Item& l : lights) {
            GizmoTarget t;
            if (!gizmoTarget(l, t) || !t.set) continue;
            at += glm::vec3(t.matrix[3]);
            lightTargets.push_back(std::move(t));
        }
        const size_t count = moving.size() + lightTargets.size();
        if (count == 0) return;
        const glm::vec3 delta = glm::vec3(to[3]) - at / float(count);
        if (glm::dot(delta, delta) < 1e-10f) return;
        for (GizmoTarget& t : lightTargets) {
            glm::mat4 lm = t.matrix;
            lm[3] += glm::vec4(delta, 0.0f);
            t.set(lm);
        }
        for (const auto& one : moving) {
            const uint32_t id = now(one);
            if (!id) continue;
            glm::mat4 t = m->transform(id);
            t[3] += glm::vec4(delta, 0.0f);
            if (one.first.empty()) {
                m->setTransform(id, t);
                continue;
            }
            PlacedOverride p = decomposePlacement(t);
            p.tint = m->instanceTint(id);
            p.visible = m->instanceVisible(id);
            applyPlacement(one.first, p);
        }
    };
    return true;
}

std::optional<PlacedOverride> EditorModule::placementNow(const std::string& key) {
    const auto* models = m_app->getModule<ModelModule>();
    const auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return std::nullopt;
    if (const ModelModule::InstanceId inst = scripts->placedInstance(key)) {
        PlacedOverride p = decomposePlacement(models->transform(inst));
        p.tint = models->instanceTint(inst);
        p.visible = models->instanceVisible(inst);
        return p;
    }
    const auto& kept = scripts->placedOverrides().models; // not in the world now (its script does not run): as it is saved
    const auto it = kept.find(key);
    return it == kept.end() ? std::nullopt : std::optional<PlacedOverride>(it->second);
}

void EditorModule::applyPlacement(const std::string& key, const PlacedOverride& p) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return;
    // Whatever instance the key has now: the script may have reloaded since.
    if (const ModelModule::InstanceId inst = scripts->placedInstance(key)) {
        scripts->moveWithChildren(inst, composePlacement(p), true); // E10: its children come along (and back on undo)
        models->setTint(inst, p.tint);
        models->setVisible(inst, p.visible);
    }
    scripts->setPlacedOverride(key, p);
}

std::string EditorModule::placeModel(uint32_t instance, const PlacedOverride& after) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!models || !scripts) return {};
    std::string key = scripts->placedKey(instance);
    if (key.empty()) return {};
    PlacedOverride before = decomposePlacement(models->transform(instance));
    before.tint = models->instanceTint(instance);
    before.visible = models->instanceVisible(instance);
    PlacedOverride to = after;
    if (scripts->placedLocked(key)) { // locked: stays where it is; the eye and the colour still work
        const PlacedOverride look = after;
        to = before;
        to.tint = look.tint;
        to.visible = look.visible;
    }
    applyPlacement(key, to);
    m_undo.push({ "Edit " + key, [this, key, before] { applyPlacement(key, before); }, [this, key, to] { applyPlacement(key, to); } });
    return key;
}

std::vector<EditorModule::Item> EditorModule::groupLights(const std::string& group) {
    std::vector<Item> out;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || group.empty()) return out;
    for (const Item& it : outline()) {
        if (it.kind != Item::Kind::Light) continue;
        const std::string g = scripts->lightGroup(int(it.id));
        if (g == group || (g.size() > group.size() && g.compare(0, group.size(), group) == 0 && g[group.size()] == '/')) out.push_back(it);
    }
    return out;
}

std::vector<EditorModule::Item> EditorModule::groupMembers(const std::string& group) {
    std::vector<Item> out;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (models && !group.empty())
        for (const Item& it : outline())
            if (it.kind == Item::Kind::Model) {
                const std::string& g = models->group(it.id);
                if (g == group || (g.size() > group.size() && g.compare(0, group.size(), group) == 0 && g[group.size()] == '/')) out.push_back(it);
            }
    const std::vector<Item> lights = groupLights(group);
    out.insert(out.end(), lights.begin(), lights.end());
    return out;
}

void EditorModule::setLightGroup(uint32_t slot, const std::string& group) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string key = scripts ? scripts->lightKey(int(slot)) : std::string();
    if (!scripts || key.empty()) return; // the sun, a mood's or the game's C++ light: no key to save its group under
    const std::string before = scripts->lightGroup(int(slot));
    auto apply = [this, key](const std::string& g) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setPlacedGroup(key, g);
        m_frameItemsValid = false;
    };
    apply(group);
    m_undo.push({ group.empty() ? "Take light out of group" : "Put light in group " + group, [apply, before] { apply(before); }, [apply, group] { apply(group); } });
}

bool EditorModule::deleteGroup(const std::string& group) {
    const std::vector<Item> all = groupMembers(group);
    if (all.empty()) {
        m_builderNote = "The group " + group + " has nothing in it to delete.";
        return false;
    }
    pickWith(all, all.front()); // as a multi-pick's Delete: one undo step, each thing by its own rule
    const bool any = deleteSelection();
    if (any) {
        m_inspectGroup.clear();
        m_builderNote = "Deleted the group " + group + ": " + m_builderNote;
    }
    return any;
}

void EditorModule::setModelGroup(uint32_t instance, const std::string& group) {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    const std::string key = scripts ? scripts->placedKey(instance) : std::string();
    const std::string before = models->group(instance);
    auto apply = [this, instance, key](const std::string& g) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        // A script's model by its key: the instance may be another after a reload.
        const uint32_t inst = !key.empty() && s ? s->placedInstance(key) : instance;
        if (m && inst) m->setGroup(inst, g);
        if (s && !key.empty()) s->setPlacedGroup(key, g);
    };
    apply(group);
    m_undo.push({ group.empty() ? "Take out of group" : "Put in group " + group, [apply, before] { apply(before); }, [apply, group] { apply(group); } });
}

bool EditorModule::setModelParent(uint32_t child, uint32_t parent) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    const std::string ck = scripts->placedKey(child);
    const std::string pk = parent ? scripts->placedKey(parent) : std::string();
    auto say = [this](std::string s) {
        m_status = std::move(s);
        m_statusUntil = float(gui::time()) + 6.0f;
        return false;
    };
    if (ck.empty() || (parent && pk.empty())) return say("Only models a script or the editor placed can be nested (the game's C++ places the others each run).");
    const std::string before = scripts->placedParent(ck);
    if (before == pk) return true;
    if (!scripts->setPlacedParent(ck, pk)) return say("Can't: that would make a loop (the new parent hangs under the one moved).");
    auto apply = [this, ck](const std::string& p) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setPlacedParent(ck, p);
    };
    m_undo.push({ pk.empty() ? "Unparent" : "Make a child", [apply, before] { apply(before); }, [apply, pk] { apply(pk); } });
    return true;
}

void EditorModule::setModelName(uint32_t instance, const std::string& name) {
    auto* models = m_app->getModule<ModelModule>();
    if (!models || !models->instanceModel(instance)) return;
    auto* scripts = m_app->getModule<ScriptModule>();
    const std::string key = scripts ? scripts->placedKey(instance) : std::string();
    const std::string before = models->name(instance);
    if (before == name) return;
    auto apply = [this, instance, key](const std::string& n) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        const uint32_t inst = !key.empty() && s ? s->placedInstance(key) : instance;
        if (m && inst) m->setName(inst, n);
        if (s && !key.empty()) s->setPlacedName(key, n);
        if (m_hasSelection && m_selected.kind == Item::Kind::Model && m_selected.id == inst) m_selected = modelItem(inst);
        m_modelRows.age = 1000; // the scene tree shows the new name now, not at its next refresh
    };
    apply(name);
    m_undo.push({ name.empty() ? "Take the name off" : "Rename to " + name, [apply, before] { apply(before); }, [apply, name] { apply(name); } });
}

void EditorModule::renameGroup(const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to) return;
    auto apply = [this](const std::string& a, const std::string& b) {
        auto* m = m_app->getModule<ModelModule>();
        auto* s = m_app->getModule<ScriptModule>();
        if (m)
            for (ModelModule::InstanceId id : m->inGroup(a)) {
                const std::string& g = m->group(id);
                m->setGroup(id, g == a ? b : b + g.substr(a.size()));
            }
        if (s) s->renamePlacedGroup(a, b);
        // The open folders follow the group, so it does not close under the mouse.
        std::set<std::string> open;
        for (const std::string& p : m_openFolders) {
            const size_t at = p.find("/" + a);
            open.insert(at != std::string::npos && (p.size() == at + 1 + a.size() || p[at + 1 + a.size()] == '/') ? p.substr(0, at + 1) + b + p.substr(at + 1 + a.size()) : p);
        }
        m_openFolders = std::move(open);
    };
    apply(from, to);
    m_undo.push({ "Rename group " + from + " to " + to, [apply, from, to] { apply(to, from); }, [apply, from, to] { apply(from, to); } });
}

std::string EditorModule::groupId(const std::string& path) {
    auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!s || path.empty()) return {};
    EditorOverrides::GroupInfo& gi = s->placedGroupInfo()[path];
    if (gi.id.empty()) {
        std::random_device rd; // determinism: ok (an editor group id must be unique; never part of a replay)
        // determinism: ok (the clock is mixed into the unique group id)
        const uint64_t v = (uint64_t(rd()) << 32) ^ uint64_t(rd()) ^ uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        char hex[17];
        std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(v));
        gi.id = hex;
    }
    return gi.id;
}

void EditorModule::setGroupIcon(const std::string& path, const std::string& icon) {
    auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!s || path.empty()) return;
    groupId(path);
    const std::string before = s->placedGroupInfo()[path].icon;
    auto apply = [this, path](const std::string& i) {
        if (auto* sm = m_app->getModule<ScriptModule>()) sm->placedGroupInfo()[path].icon = i;
    };
    apply(icon);
    m_undo.push({ "Group icon", [apply, before] { apply(before); }, [apply, icon] { apply(icon); } });
}

std::string EditorModule::attachGroupScript(const std::string& path) {
    auto* s = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!s || path.empty()) return {};
    const std::string id = groupId(path);
    EditorOverrides::GroupInfo& gi = s->placedGroupInfo()[path];
    if (gi.script.empty()) {
        std::string stem;
        for (char c : path) stem += std::isalnum(static_cast<unsigned char>(c)) ? char(std::tolower(static_cast<unsigned char>(c))) : '_';
        gi.script = "scripts/group_" + stem + ".lua";
    }
    const std::filesystem::path file = std::filesystem::path(s->projectFolder()) / gi.script;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        khy::isolation::makeFolders(file.parent_path(), ec);
        khy::isolation::ofstream out(file, std::ios::binary);
        out << "-- The script of the group \"" << path << "\" (id " << id << "), made by the editor's Scene tree.\n"
            << "-- It runs for everything in the group: models.inGroup(GROUP) lists them, a group inside it included.\n"
            << "-- Rename the group in the editor? Change GROUP here too (the editor's Scene tree shows the group's name).\n"
            << "local GROUP = \"" << path << "\"\n\n"
            << "hook.Add(\"Think\", \"group." << id << "\", function(dt)\n"
            << "    for _, m in ipairs(models.inGroup(GROUP)) do\n"
            << "        -- for example, turn each slowly: models.turn(m, 0, dt * 20, 0)\n"
            << "    end\n"
            << "end)\n";
    }
    return gi.script;
}

void EditorModule::startRename(const Item* item, const std::string& groupPath, const std::string& now) {
    m_renaming = true;
    m_renameFocus = true;
    m_renameGroup = item ? std::string() : groupPath;
    if (item) m_renameItem = *item;
    std::snprintf(m_renameBuf, sizeof m_renameBuf, "%s", now.c_str());
}

std::string EditorModule::lockKey(const Item& item) const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return {};
    if (item.kind == Item::Kind::Model) return scripts->placedKey(item.id);
    if (item.kind == Item::Kind::Light) return scripts->lightKey(int(item.id));
    // A static body by where the script put it, a breakable by its home (the real KD check, 19 Dec: their padlock was
    // lost on reload). A moving body, a module's mesh, an effect: locked for this run only.
    if (item.kind == Item::Kind::Body) {
        const std::string place = scripts->bodyKey(item.id);
        return place.empty() ? std::string() : "body:" + place;
    }
    if (item.kind == Item::Kind::Soft) return breakableKey(item.id); // "break:<script>@<cm>:<pieces>"
    return {};
}

bool EditorModule::kindHasEye(Item::Kind kind) {
    switch (kind) {
    case Item::Kind::Model: case Item::Kind::Light: case Item::Kind::Effect: case Item::Kind::Sound: case Item::Kind::Body:
    case Item::Kind::Soft: case Item::Kind::Mesh: case Item::Kind::Portal: case Item::Kind::Probes: case Item::Kind::Particles: return true;
    default: return false; // the camera, the mood, scripts, events, modules: nothing in the view to hide
    }
}

bool EditorModule::kindHasLock(Item::Kind kind) { return kindHasEye(kind); }

bool EditorModule::itemLocked(const Item& item) const {
    if (m_editorLocked.count({ int(item.kind), item.id })) return true;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (scripts && scripts->placedLocked(lockKey(item))) return true;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    return item.kind == Item::Kind::Model && models && models->locked(item.id); // a model the game's C++ spawned: by instance
}

void EditorModule::setItemLocked(const Item& item, bool on) {
    if (itemLocked(item) == on) return;
    const std::string key = lockKey(item);
    if (key.empty() && item.kind != Item::Kind::Model) { // a body, a mesh, an effect...: locked in the editor for this run
        if (!kindHasLock(item.kind)) return;
        const std::pair<int, uint32_t> k{ int(item.kind), item.id };
        auto apply = [this, k](bool lock) {
            if (lock) m_editorLocked.insert(k);
            else m_editorLocked.erase(k);
        };
        apply(on);
        m_undo.push({ on ? "Lock " + item.label : "Unlock " + item.label, [apply, on] { apply(!on); }, [apply, on] { apply(on); } });
        return;
    }
    if (key.empty()) { // no saved key (the game's C++ made it): locked for this run
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        if (item.kind != Item::Kind::Model || !models) return;
        const uint32_t id = item.id;
        models->setLocked(id, on);
        m_undo.push({ on ? "Lock model" : "Unlock model", [this, id, on] { if (auto* m = m_app->getModule<ModelModule>()) m->setLocked(id, !on); },
                      [this, id, on] { if (auto* m = m_app->getModule<ModelModule>()) m->setLocked(id, on); } });
        return;
    }
    auto apply = [this, key](bool lock) {
        if (auto* s = m_app->getModule<ScriptModule>()) s->setPlacedLocked(key, lock);
    };
    apply(on);
    m_undo.push({ (on ? "Lock " : "Unlock ") + key, [apply, on] { apply(!on); }, [apply, on] { apply(on); } });
}

namespace {
// The light in a slot (the key lights, then the many lights); null when there is none.
Light* lightSlotPtr(Application& app, uint32_t slot) {
    Lighting& l = app.lighting();
    if (slot < uint32_t(Lighting::kMaxLights)) return &l.lights[slot];
    const size_t i = slot - uint32_t(Lighting::kMaxLights);
    return i < l.manyLights.size() ? &l.manyLights[i] : nullptr;
}
} // namespace

bool EditorModule::itemHidden(const Item& item) const {
    if (!m_app) return false;
    if (item.kind == Item::Kind::Body && !terrainOwnerOf(item.id).empty()) // the Terrain row: the land's own eye (G917)
        if (const ScriptTerrain* land = scriptTerrain()) return land->hidden();
    if (const std::string key = editKey(item); !key.empty()) return m_app->getModule<ScriptModule>()->bodyHidden(key);
    if (item.kind == Item::Kind::Light) {
        const Light* l = lightSlotPtr(*m_app, item.id);
        return l && !l->enabled;
    }
    if (item.kind == Item::Kind::Effect || item.kind == Item::Kind::Sound) return watchHidden(item);
    if (item.kind == Item::Kind::Mesh && watchHidden(item)) return true; // not drawn (DynamicMeshRenderer::setHidden)
    if (item.kind != Item::Kind::Model) return m_editorHidden.count({ int(item.kind), item.id }) > 0;
    auto* models = m_app->getModule<ModelModule>();
    return item.kind == Item::Kind::Model && models && !models->instanceVisible(item.id);
}

bool EditorModule::setItemHidden(const Item& item, bool hidden) {
    m_builderNote.clear();
    if (!m_app) return false;
    if (item.kind == Item::Kind::Body && !terrainOwnerOf(item.id).empty() && scriptTerrain()) {
        // The Terrain row (G917): every chunk of the land not drawn, for this run; it still holds things up.
        if (itemHidden(item) == hidden) return true;
        auto apply = [this](bool h) {
            if (ScriptTerrain* land = scriptTerrain()) land->setHidden(h);
        };
        apply(hidden);
        m_undo.push({ (hidden ? "Hide " : "Show ") + item.label, [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = hidden ? "The land is not drawn for this run (it still holds things up). Take part of it away with Cut hole in the Terrain panel."
                               : "The land is drawn again.";
        return true;
    }
    if (const std::string key = editKey(item); !key.empty()) {
        if (itemHidden(item) == hidden) return true;
        auto apply = [this, key](bool h) {
            if (auto* s = m_app->getModule<ScriptModule>()) s->setBodyHidden(key, h);
            m_frameItemsValid = false;
        };
        apply(hidden);
        m_undo.push({ (hidden ? "Hide " : "Show ") + item.label, [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = hidden ? "Hidden: not drawn. Save keeps it." : "Shown again.";
        return true;
    }
    if (item.kind == Item::Kind::Light) return setLightHidden(item, hidden);
    if (item.kind == Item::Kind::Effect || item.kind == Item::Kind::Sound) {
        if (itemHidden(item) == hidden) return true;
        return watchSetHidden(item, hidden);
    }
    if (item.kind == Item::Kind::Mesh) { // a module's mesh: really not drawn; balls and liquids fall back to the editor's hide
        if (itemHidden(item) == hidden) return true;
        if (watchSetHidden(item, hidden)) return true;
    }
    auto* models = m_app->getModule<ModelModule>();
    if (item.kind != Item::Kind::Model && kindHasEye(item.kind)) { // hidden in the editor for this run: not picked, not outlined
        if (itemHidden(item) == hidden) return true;
        const std::pair<int, uint32_t> k{ int(item.kind), item.id };
        auto apply = [this, k](bool h) {
            if (h) m_editorHidden.insert(k);
            else m_editorHidden.erase(k);
        };
        apply(hidden);
        m_undo.push({ hidden ? "Hide " + item.label : "Show " + item.label, [apply, hidden] { apply(!hidden); }, [apply, hidden] { apply(hidden); } });
        m_builderNote = "Hidden in the editor: it is not outlined or picked in the scene view; the game still has it.";
        return true;
    }
    if (item.kind != Item::Kind::Model || !models) {
        m_builderNote = "This row has nothing in the scene view to hide.";
        return false;
    }
    if (itemHidden(item) == hidden) return true;
    const uint32_t id = item.id;
    auto* scripts = m_app->getModule<ScriptModule>();
    if (scripts && !scripts->placedKey(id).empty()) {
        // The same path as the tree's eye: the saved "visible" is the one truth (a locked model's eye still works).
        PlacedOverride p = decomposePlacement(models->transform(id));
        p.tint = models->instanceTint(id);
        p.visible = !hidden;
        return !placeModel(id, p).empty();
    }
    // The game's C++ made it: hidden for this run only, as Delete does.
    models->setVisible(id, !hidden);
    m_undo.push({ hidden ? "Hide model" : "Show model", [this, id, hidden] { if (auto* m = m_app->getModule<ModelModule>()) m->setVisible(id, hidden); },
                  [this, id, hidden] { if (auto* m = m_app->getModule<ModelModule>()) m->setVisible(id, !hidden); } });
    m_builderNote = "The game's C++ code makes this model, so it is hidden until the game stops.";
    return true;
}

bool EditorModule::setLightHidden(const Item& item, bool hidden) {
    auto* scripts = m_app->getModule<ScriptModule>();
    const int slot = int(item.id);
    if (!lightSlotPtr(*m_app, item.id)) return false;
    if (itemHidden(item) == hidden) return true;
    m_hiddenLights.insert(item.id); // listed from now on, on or off (buildOutline)
    m_frameItemsValid = false;
    const std::string key = scripts ? scripts->lightKey(slot) : std::string();
    if (!key.empty()) { // a light a script placed: the saved "visible" is the truth, as for models
        const Light& li = m_app->lighting().at(slot);
        const LightOverride before = LightOverride::of(li);
        LightOverride after = before;
        after.visible = !hidden;
        applyLight(key, after);
        m_undo.push({ hidden ? "Hide " + key : "Show " + key, [this, key, before] { applyLight(key, before); }, [this, key, after] { applyLight(key, after); } });
        return true;
    }
    // The game's own light (the sun, a C++ lamp): switched off for this run only.
    m_app->lighting().at(slot).enabled = !hidden;
    m_undo.push({ hidden ? "Hide light" : "Show light", [this, slot, hidden] { m_app->lighting().at(slot).enabled = hidden; },
                  [this, slot, hidden] { m_app->lighting().at(slot).enabled = !hidden; } });
    m_builderNote = "The game makes this light, so it is off until the game stops.";
    return true;
}

void EditorModule::setOpen(bool open) {
    if (open && isExportedGame()) return; // never in an exported game (init does not even listen for keys)
    // The editor shows the developer panels (the bar with Rigid body, Performance, Network, Scripts, Lua);
    // leaving it puts them as they were (task 218-8: they stayed on screen for good).
    if (open && !m_open && m_app) m_debugWasVisible = m_app->debugUi().visible();
    const bool wasOpen = m_open;
    // Nothing waits across Play/Stop: no rename box or keyboard focus left over from before (b43: F2 in the scene view
    // hid the editor, and it came back with a rename box open on the picked row).
    m_f2Rename = false;
    m_renaming = false;
    m_inspRenaming = false;
    m_treeFocused = m_inspectorFocused = false;
    if (!open && wasOpen && m_app) // the cut-away is the editor's picture only: the game draws every piece
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->setBreakableCut(false, m_cutHeight);
    if (!open && wasOpen) { // the docked panels and their docks now: they come back there after Play
        m_dockedBeforePlay.clear();
        gui::dock::Window w;
        for (int wi = 0; gui::dock::windowAt(wi, w); ++wi)
            if (w.dockId != 0 && w.name[0] != '#') m_dockedBeforePlay[w.id] = w.dockId;
        m_tabsBeforePlay.clear();
        for (const auto& [window, dock] : m_dockedBeforePlay)
            if (!m_tabsBeforePlay.count(dock)) {
                std::vector<gui::Id> order;
                gui::Id shown = 0;
                if (gui::dock::tabs(dock, order, shown)) m_tabsBeforePlay[dock] = { order, shown };
            }
    }
    if (open && !wasOpen) m_redockAfterPlay = 4;
    // Back from Play: the editor's free camera, where it was (or where the game's looked, the first time), so editing
    // doesn't move the game's view. The Game camera button switches back.
    if (open && !wasOpen && m_played && !m_gameInput) setFreeCamera(true);
    if (!open && wasOpen) m_played = true;
    // The modules a view hid (syncView: the Code view hides all but the Lua console) are the game's again in Play, the
    // game's own UI among them: Play from the Code view showed no coin line and no credit (G71). Opening the editor
    // again hides them as the view wants.
    if (!open && wasOpen) {
        for (Module* m : m_viewHidden) m->setUiVisible(true);
        m_viewHidden.clear();
    }
    m_open = open;
    if (open && m_claimedGame.empty()) { // row 33: another editor asks before opening this game too
        const std::filesystem::path game = currentProjectFolder();
        if (!game.empty() && editorlock::claim(game)) m_claimedGame = game;
    }
    studioPlayCheck(); // Play: the Animation Studio's copy is never in the game
    if (!open && m_isolated) setIsolated(false); // Play draws everything (Isolate is the editor's picture only)
    if (!open && wasOpen && m_app) m_app->debugUi().setVisible(m_debugWasVisible);
    if (!open && m_app) {
        if (auto* panel = m_app->getModule<DemoPanelModule>()) panel->setEditorOpen(false); // the demo's own panel is back
        m_app->debugUi().setFpsCorner(-1.0f, 0.0f);                                          // and the frame rate in the window's corner
        m_app->setGameArea(std::nullopt); // the game has the whole window again
        if (auto* ui = m_app->getModule<UiModule>()) ui->setExactScale(false);
        m_app->setCameraOverride(std::nullopt);
        stopFlying();
        m_panning = false;
        m_mouseHeld = 0;
        m_sceneUi = glm::vec4(0.0f);
        // The game has the window: it takes the mouse now, not after a first click (2026-11-27). A menu keeps it free.
        if (auto* shell = m_app->getModule<GameShellModule>(); !shell || !shell->menuOpen())
            for (Module* m : m_app->modules()) m->playStarted();
    }
    if (open && m_app) m_app->debugUi().setVisible(true); // the panels draw through the developer UI
}

void EditorModule::onInput(const InputEvent& e) {
    if (isExportedGame()) return;
    m_lastInputAt = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    // A click in the scene view (no panel under the mouse) takes the keyboard from the panels: F2 there is Play/Stop.
    if (m_open && e.type == EventType::MouseDown && !gui::wantCaptureMouse()) {
        gui::setWindowFocus(nullptr);
        m_treeFocused = m_inspectorFocused = m_filesFocused = m_fileInspectorFocused = false;
    }
    if (dev::kEnabled && e.type == EventType::KeyDown && !e.repeat && e.key == Key::F2) {
        if (editor::f2Renames(m_open, m_treeFocused || m_inspectorFocused, m_hasSelection) ||
            editor::f2Renames(m_open, m_filesFocused || m_fileInspectorFocused, !m_fileSelected.empty()))
            m_f2Rename = true;
        else setOpen(!m_open);
    }
    // A file dropped on the window while the editor is open: imported into the game (task 66, EditorImportUi.cpp).
    if (m_open && e.type == EventType::FileDropped && !assistantDrop(e.text, glm::vec2(e.x, e.y))) queueImport(e.text, true, glm::vec2(e.x, e.y));
}

std::string EditorModule::rowTitle(const Item& item, const Mood& mood) {
    if (item.kind != Item::Kind::Look) return item.label;
    return "Mood: " + (mood.name.empty() ? std::string("(none)") : mood.name);
}

std::string EditorModule::selectedTitle() const {
    if (!m_hasSelection) return {};
    return m_app ? rowTitle(m_selected, m_app->mood()) : m_selected.label;
}

std::vector<EditorModule::Item> EditorModule::outline() const {
    std::vector<Item> out;
    buildOutline(out, nullptr);
    return out;
}

void EditorModule::appendModelRows(std::vector<Item>& out) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    // A town has tens of thousands of instances of a few hundred models: each model's file name once.
    std::unordered_map<uint32_t, std::string> names;
    const auto ids = models->instanceIds();
    out.reserve(out.size() + ids.size());
    // A prefab copy is named by its prefab, a watched body by its watch name ("Player", not UAL1_Standard.fbx: G351 EP-4);
    // the file is in the row's tip.
    auto* scripts = m_app->getModule<ScriptModule>();
    auto shownNames = scripts ? scripts->prefabNames() : std::unordered_map<ModelModule::InstanceId, std::string>{};
    // A body a game lets the tools watch is named as it is there ("Player": the template's player, KD's and CB's).
    for (const watch::Player& w : watch::players())
        if (w.instance && !w.name.empty()) shownNames.try_emplace(ModelModule::InstanceId(w.instance), w.name);
    for (const watch::AnimatorEntry& w : watch::animators())
        if (w.instance && !w.name.empty()) shownNames.try_emplace(ModelModule::InstanceId(w.instance), w.name);
    for (ModelModule::InstanceId id : ids) {
        if (scripts && scripts->modelBakedAway(id)) continue; // G899: moved into the scene, its copy there is the row
        auto [it, added] = names.try_emplace(uint32_t(models->instanceModel(id)));
        if (added) {
            // Its file's name, never an internal key (G708: "khy:grass:0.400:...", "ual#0.95,0.72,0.25", "1117").
            it->second = editor::modelRowName(models->modelPath(models->instanceModel(id))) + " #";
        }
        // A name given in the tree (F2) or by a script (models.name) is shown instead of the file's.
        std::string label = models->name(id);
        if (label.empty()) {
            const auto pf = shownNames.find(id);
            label = pf != shownNames.end() ? pf->second + " #" : it->second;
            label += std::to_string(id);
        }
        out.push_back({ Item::Kind::Model, id, std::move(label) });
    }
}

void EditorModule::buildOutline(std::vector<Item>& out, size_t* modelsAt) const {
    if (!m_app) return;
    Application& app = *m_app;
    out.push_back({ Item::Kind::Camera, 0, "Camera" });
    // No mood (the Blank kit): no row for one; the Look view adds one (Kees 2026-11-25: nothing in a Blank it did not add).
    if (!app.mood().name.empty()) out.push_back({ Item::Kind::Look, 0, rowTitle({ Item::Kind::Look, 0, {} }, app.mood()) });
    const Lighting& l = app.lighting();
    // A light the eye switched off stays listed (greyed by its eye), so it can be switched on again: hiding the sun took
    // the whole Lights group out of the tree, and only Ctrl+Z brought the light back (Kees 2026-11-29).
    auto listed = [this](uint32_t slot, const Light& li) { return li.enabled || m_hiddenLights.count(slot) > 0; };
    for (int i = 0; i < Lighting::kMaxLights; ++i)
        if (listed(uint32_t(i), l.lights[size_t(i)]) && !(i == 0 && l.plainSun)) // the Blank kit's plain sun is no thing of the scene
            out.push_back({ Item::Kind::Light, uint32_t(i), (i == 0 && l.lights[0].isDirectional ? std::string("Sun") : "Light " + std::to_string(i)) });
    for (size_t i = 0; i < l.manyLights.size(); ++i)
        if (listed(uint32_t(Lighting::kMaxLights + i), l.manyLights[i])) out.push_back({ Item::Kind::Light, uint32_t(Lighting::kMaxLights + i), "Lamp " + std::to_string(i) });
    if (modelsAt) *modelsAt = out.size(); // frameItems() keeps the model rows a little while: not made here
    else appendModelRows(out);
    if (auto* rb = app.getModule<RigidBodyModule>()) {
        std::vector<RigidWorld::BodyBox> boxes;
        rb->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        // By id, not the search tree's order: that changes when anything moves, so rows jumped and numbers changed.
        std::sort(boxes.begin(), boxes.end(), [](const RigidWorld::BodyBox& a, const RigidWorld::BodyBox& c) { return a.id < c.id; });
        // The middle of the level's invisible colliders: a wall is named by the side of it that it stands on (G930).
        glm::vec3 unseenMiddle(0.0f);
        if (auto* scripts = app.getModule<ScriptModule>()) {
            int unseen = 0;
            for (const RigidWorld::BodyBox& b : boxes)
                if (scripts->bodyInvisible(b.id)) {
                    unseenMiddle += b.center;
                    ++unseen;
                }
            if (unseen > 0) unseenMiddle /= float(unseen);
        }
        for (const RigidWorld::BodyBox& b : boxes) {
            const char* m = b.motion == RigidWorld::Motion::Static ? "static" : b.motion == RigidWorld::Motion::Kinematic ? "kinematic" : "dynamic";
            // What it is made of too when the game says (task 220): "Body 12 (static, steel)".
            const std::string made = MaterialLibrary::shared().madeOf(b.id);
            // Counted from 1, not the physics library's own body number (8388608 means nothing to a person), and kept:
            // a body's number is given once, when it is first listed, so a deleted one (out of the world, so not in
            // `boxes`) leaves a gap and the others keep theirs (usability log 19 Dec row 39: Invisible wall 3 became 2).
            auto [numbered, fresh] = m_bodyNumber.try_emplace(b.id, 0u);
            if (fresh) numbered->second = ++m_bodyNumberLast;
            const uint32_t n = numbered->second;
            if (auto* scripts = app.getModule<ScriptModule>(); scripts && scripts->bodyTakenOut(b.id)) continue;
            std::string name = "Body " + std::to_string(n) + " (" + m + (made.empty() ? "" : ", " + made) + ")";
            if (auto* scripts = app.getModule<ScriptModule>()) {
                // A breakable's pieces draw as the breakable: its own row hides, moves and deletes it (Kees 2026-12-16:
                // hide on a wall piece's body changed nothing on screen).
                if (const uint32_t of = scripts->bodyBreakable(b.id); of != 0 && breakableListed(of)) continue;
                // Named for what it is (G930: "Invisible wall 1" was a 120 m floor): "Floor (invisible wall 1)",
                // "Wall north (invisible wall 4)"; the number stays the row's own.
                if (scripts->bodyInvisible(b.id))
                    name = colliderName(b.center, b.rotation, b.halfExtents, unseenMiddle) + " (invisible wall " + std::to_string(n) + ")";
            }
            // The land a script made says so, and which script (Kees 19 Dec: "a script icon ... that says terrain").
            if (const std::string owner = terrainOwnerOf(b.id); !owner.empty())
                name = "Terrain (made by " + std::filesystem::path(owner).filename().string() + ")";
            else if (b.halfExtents.x > 500.0f && b.halfExtents.z > 500.0f)
                name = "Terrain ground " + std::to_string(n);
            out.push_back({ Item::Kind::Body, b.id, std::move(name) });
        }
    }
    if (!app.lightProbes().empty()) out.push_back({ Item::Kind::Probes, 0, "Light probes" });
    for (size_t i = 0; i < l.portals.portals.size(); ++i) out.push_back({ Item::Kind::Portal, uint32_t(i), "Portal " + std::to_string(i) });
    watchItems(out); // effects, particle pools, sounds, scripts, events (EditorWatchUi.cpp)
    const auto& mods = app.modules();
    for (size_t i = 0; i < mods.size(); ++i) out.push_back({ Item::Kind::Module, uint32_t(i), mods[i]->name() });
}

ui::Icon EditorModule::iconOf(const Item& item) {
    // One table for every panel (EditorShellUi.cpp kindIcon): the Scene tree, the Inspector and search show the same.
    if (item.kind == Item::Kind::Light && item.label == "Sun") return tb::Sun;
    if (item.kind == Item::Kind::Body && item.label.rfind("Terrain", 0) == 0) return tb::Mountain; // the land (the row's name)
    return nodeKindIcon(item.kind);
}

namespace {



std::filesystem::path layoutDir() {
    return std::filesystem::path(userDataFolder("editor-layouts"));
}

bool validLayoutName(const std::string& n) {
    if (n.empty() || n.size() > 40) return false;
    for (char c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ')) return false;
    return true;
}

} // namespace

std::vector<std::string> EditorModule::layouts() {
    std::vector<std::string> out;
    const std::filesystem::path dir = layoutDir();
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return out;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".ini") out.push_back(e.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

bool EditorModule::saveLayout(const std::string& name) const {
    const std::filesystem::path dir = layoutDir();
    if (dir.empty() || !validLayoutName(name)) return false;
    size_t size = 0;
    const char* ini = gui::saveIniSettings(&size);
    khy::isolation::ofstream f(dir / (name + ".ini"), std::ios::binary);
    f.write(ini, std::streamsize(size));
    return bool(f);
}

bool EditorModule::loadLayout(const std::string& name) {
    const std::filesystem::path dir = layoutDir();
    if (dir.empty() || !validLayoutName(name) || !m_app) return false;
    std::ifstream f(dir / (name + ".ini"), std::ios::binary);
    if (!f) return false;
    std::string ini((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    m_app->debugUi().loadLayout(std::move(ini));
    return true;
}

void EditorModule::defaultLayout(unsigned dockId) {
    // VS Code's arrangement: the side bar on the left, the inspector on the
    // right (its secondary side bar), Problems, Output and every other
    // developer panel (console, performance, the modules' own) tabbed in the
    // bottom panel, the game in between.
    gui::dock::clear(dockId);
    // A window too narrow for both side panels next to the game (task 150):
    // the inspector is a tab beside the scene tree. fitPanelsToWindow sets
    // the sizes from the shares in the next frames.
    gui::Id middle = dockId;
    gui::Id left = gui::dock::split(middle, gui::Dir::Left, 0.2f, &middle);
    // The Project panel (the game's folder) under the scene tree: always in sight.
    const gui::Id project = gui::dock::split(left, gui::Dir::Down, editor::kProjectShare, &left); // editor::defaultLayoutRooms reads the same
    gui::Id right = m_panelsTabbed ? left : gui::dock::split(middle, gui::Dir::Right, 0.3f, &middle); // room for a name and three numbers that breathe
    // The assistant at the lower right, its own node: the inspector never covers it (Kees 2026-11-24). A narrow window
    // (the inspector a tab beside the scene tree) keeps it a tab there too.
    const gui::Id assistant = m_panelsTabbed ? right : gui::dock::split(right, gui::Dir::Down, editor::kAssistantShare, &right);
    const gui::Id bottom = gui::dock::split(middle, gui::Dir::Down, 0.3f, &middle);
    gui::dock::put(kSideBar, left);
    for (const char* tab : { "###SideFiles", "###SideSearch", "###SideSystems", "###SideAssets", "###SideTools" }) gui::dock::put(tab, left);
    gui::dock::put(kProject, project);
    gui::dock::put(kInspector, right);
    gui::dock::put(kAssistant, assistant);
    gui::dock::put(kProblems, bottom);
    gui::dock::put(kOutput, bottom);
    gui::dock::put(kAnimation, bottom);
    // The State Machine, the Clip Viewer and the Studio fill the Animation view's middle (EditorViews.cpp toolPage).
    gui::dock::put(kLook, bottom);
    gui::dock::put(kCloth, bottom);
    gui::dock::put("###SceneView", middle); // the game's own panel in the middle (EditorShellUi.cpp centre)
    // A docked window is drawn as a child of its dock node's host
    // (gui::WindowFlags::ChildWindow), so a docked panel is told apart from a
    // real child window by its dock id.
    const int notPanel = gui::WindowFlags::Tooltip | gui::WindowFlags::Popup | gui::WindowFlags::NoDocking;
    gui::dock::Window w;
    for (int i = 0; gui::dock::windowAt(i, w); ++i) {
        const bool docked = w.dockId != 0 || w.dockActive;
        if ((w.flags & notPanel) || (!docked && (w.flags & gui::WindowFlags::ChildWindow)) || (!w.wasActive && !docked) || w.name[0] == '#' ||
            std::strcmp(w.name, "Debug##Default") == 0 || std::strncmp(w.name, "WindowOverViewport", 18) == 0)
            continue;
        if (std::strstr(w.name, "###Side") || std::strstr(w.name, kProject) || std::strstr(w.name, "###Inspector") || std::strstr(w.name, kAssistant) || std::strstr(w.name, "###Problems") ||
            std::strstr(w.name, "###Output") || std::strstr(w.name, kAnimation) || std::strstr(w.name, kMachine) || std::strstr(w.name, kClips) ||
            std::strstr(w.name, kLook) || std::strstr(w.name, kCloth) || std::strstr(w.name, kStudio) || std::strstr(w.name, "###SceneView"))
            continue;
        gui::dock::put(w.name, bottom);
    }
    gui::dock::finish(dockId);
    // G706 r2: said, so a run whose bottom panel goes missing later shows that the layout was made with one.
    log::get(name())->info("editor: the default layout is made: the bottom panel is dock 0x{:08x} (Problems and Output)", bottom);
    m_fitW = m_fitH = 0.0f; // fit the new layout's panels to the window once its windows are in
    m_fitSettle = 3;
}

namespace {

// A dock of this layout: a node inside the editor's dock space (the middle too: Docs beside the Scene view, the
// middle's tools). A window saved in a dock that the layout no longer has gets a floating dock of its own: not one.
bool dockInLayout(gui::Id space, gui::Id id) {
    gui::dock::Node n;
    return space != 0 && id != 0 && gui::dock::node(id, n) && gui::dock::nodeHolds(space, id);
}

// The dock node that is one side of the layout around the game for the panel
// window `id`: its own node, or the ancestor that sits next to the branch
// with the game (the central node) in a split. Its parent's axis says which
// way it can be sized. False when the window isn't docked beside the game.
// The dock Problems is in (Output's when Problems floats): where a new panel goes. 0: neither is docked.
gui::Id problemsDock() {
    gui::dock::Window w;
    if (gui::dock::window(gui::hash(kProblems), w) && w.dockId != 0) return w.dockId;
    if (gui::dock::window(gui::hash(kOutput), w) && w.dockId != 0) return w.dockId;
    return 0;
}

bool panelNode(const char* id, gui::Id central, gui::dock::Node& out) {
    gui::dock::Window w;
    gui::dock::Node node, parent;
    if (!central || !gui::dock::window(gui::hash(id), w) || !gui::dock::node(w.dockNode, node)) return false;
    if (gui::dock::nodeHolds(node.id, central)) return false; // docked in the game's own branch
    while (node.parent && gui::dock::node(node.parent, parent) && !gui::dock::nodeHolds(parent.id, central)) node = parent;
    if (!node.parent) return false;
    out = node;
    return true;
}

} // namespace

bool EditorModule::hiddenWithColumn(const char* panel, const char* column, bool columnShown) {
    static gui::Id remembered[2] = { 0, 0 }; // the side bar's column, the inspector's
    gui::Id& col = remembered[std::strcmp(column, kSideBar) == 0 ? 0 : 1];
    if (!m_app) return false;
    gui::dock::Node central;
    if (!gui::dock::centralNode(m_app->debugUi().dockSpaceId(), central)) return false;
    if (columnShown) {
        if (gui::dock::Node n; panelNode(column, central.id, n)) col = n.id;
        return false;
    }
    gui::dock::Window w;
    return col != 0 && gui::dock::window(gui::hash(panel), w) && w.dockId != 0 && gui::dock::nodeHolds(col, w.dockId);
}

void EditorModule::uncoverProblems() {
    if (!m_app) return;
    const gui::Id space = m_app->debugUi().dockSpaceId();
    const gui::Id problems = problemsDock();
    gui::dock::Window p;
    if (!problems || !gui::dock::window(gui::hash(kProblems), p)) return;
    const int notPanel = gui::WindowFlags::Tooltip | gui::WindowFlags::Popup | gui::WindowFlags::NoDocking;
    gui::dock::Window w;
    for (int wi = 0; gui::dock::windowAt(wi, w); ++wi) {
        // A docked panel is drawn as a child of its dock's host: a child window with no dock is a real child window.
        if (!w.active || w.dockHost || (w.flags & notPanel) || (w.dockId == 0 && (w.flags & gui::WindowFlags::ChildWindow)) || w.name[0] == '#' || std::strcmp(w.name, "Debug##Default") == 0 ||
            std::strncmp(w.name, "WindowOverViewport", 18) == 0 || (w.dockId != 0 && gui::dock::nodeHolds(space, w.dockId)))
            continue; // hidden, not a panel, or in the layout
        const bool over = w.pos.x < p.pos.x + p.size.x && p.pos.x < w.pos.x + w.size.x && w.pos.y < p.pos.y + p.size.y && p.pos.y < w.pos.y + w.size.y;
        if (!over) continue;
        gui::dock::put(w.name, problems);
        log::get(name())->info("Show Problems: '{}' lay over Problems, now a tab beside it", w.name);
    }
}

void EditorModule::fitPanelsToWindow() {
    const unsigned dock = m_app->debugUi().dockSpaceId();
    gui::dock::Node root, central;
    if (!gui::dock::node(dock, root) || !gui::dock::centralNode(dock, central) || root.size.x < 1.0f || root.size.y < 1.0f) return;
    // The three sides: the side bar left of the game, the inspector right of
    // it, the bottom panel (any of its tabs) under it. A layout that put a
    // panel elsewhere leaves that side alone.
    gui::dock::Node nodes[3];
    bool found[3] = { false, false, false };
    if (gui::dock::Node n; panelNode(kSideBar, central.id, n) && n.splitAxis == 0 && n.childIndex == 0) { nodes[0] = n; found[0] = true; }
    if (gui::dock::Node n; panelNode(kInspector, central.id, n) && n.splitAxis == 0 && n.childIndex == 1) { nodes[1] = n; found[1] = true; }
    for (const char* id : { kProblems, kOutput, kAnimation, kMachine, kClips, kLook })
        if (gui::dock::Node n; panelNode(id, central.id, n) && n.splitAxis == 1 && n.childIndex == 1) {
            nodes[2] = n;
            found[2] = true;
            break;
        }
    // The inspector tabbed in the side bar's node: no node of its own.
    gui::dock::Window inspector;
    const bool tabbedNow = !found[1] && found[0] && gui::dock::window(gui::hash(kInspector), inspector) && gui::dock::nodeHolds(nodes[0].id, inspector.dockNode);
    const bool tall = m_tallPanel || m_tallFrames > 0; // the taller-panel button owns the bottom's height
    const auto shown = [&](int i) { return found[i] && nodes[i].visible; };
    const float W = root.size.x, H = root.size.y;
    // G927 (shadow desktop on c53eef97d): the window was 32 x 36 for a moment; fitted for it, the inspector went in as a
    // tab behind the scene tree, the shares came out of 12 px panels and that layout was saved, so the next start had no
    // Inspector or Assistant to be seen. A dock space that small is not laid out, measured or saved; once the window is
    // back, the panels are fitted afresh from the shares kept before.
    const bool tooSmall = editor::tooSmallToLayOut(W, H, gui::fontSize());
    m_app->debugUi().holdLayoutSave(tooSmall);
    if (tooSmall) {
        if (!m_layoutHeld) log::get(name())->warn("editor: the panels' room is {:.0f} x {:.0f}: not laid out or saved until the window is back", W, H);
        m_layoutHeld = true;
        m_fitW = m_fitH = 0.0f;
        m_fitSettle = 2;
        return;
    }
    if (std::exchange(m_layoutHeld, false)) log::get(name())->info("editor: the panels' room is {:.0f} x {:.0f} again: fitted afresh", W, H);
    const bool mouseDown = gui::isMouseDown(khy::MouseButton::Left);
    // ImGui sizes the nodes in the next frames: until then they still show the old sizes.
    if (m_fitSettle > 0) {
        --m_fitSettle;
        return;
    }
    if (W == m_fitW && H == m_fitH) {
        // Same window: a size that changed is a dragged edge (or a loaded
        // layout). It becomes the panel's share; fitted once the mouse lets go.
        const float sizes[3] = { found[0] ? nodes[0].size.x : 0.0f, found[1] ? nodes[1].size.x : 0.0f, found[2] ? nodes[2].size.y : 0.0f };
        float* shares[3] = { &m_prefs.panelLeft, &m_prefs.panelRight, &m_prefs.panelBottom };
        for (int i = 0; i < 3; ++i) {
            if (!shown(i) || std::abs(sizes[i] - m_fitSeen[i]) <= 1.0f || (i == 2 && tall)) continue;
            m_fitSeen[i] = sizes[i];
            // Tabbed, the one node holds both: its width is both shares.
            const float share = editor::panelShare(sizes[i], i == 2 ? H : W);
            *shares[i] = share;
            if (i == 0 && m_panelsTabbed) m_prefs.panelRight = share;
            m_fitDirty = true;
        }
        if (!m_fitDirty || mouseDown) return;
        m_fitDirty = false;
        keepPrefs();
    }
    // A new window size (or a new layout, or a drag let go): set the sizes.
    const editor::PanelFit fit = editor::fitPanels(m_prefs.panelLeft, m_prefs.panelRight, m_prefs.panelBottom, W, H, gui::fontSize(),
                                                   m_prefs.showSideBar && shown(0), m_showInspector && (shown(1) || tabbedNow),
                                                   m_panelsTabbed);
    m_fitW = W;
    m_fitH = H;
    m_fitSettle = 2;
    // G935: say once per window size when the default layout can't keep a panel readable here (the 1080p check on the
    // shadow desktop reads this line; tests/test_editor_shell.cpp holds 1920 x 1080 to it).
    for (const std::string& p : editor::unreadablePanels(editor::defaultLayoutRooms(m_prefs, W, H, gui::fontSize(), m_panelsTabbed), gui::fontSize()))
        log::get(name())->warn("editor: at {:.0f} x {:.0f} the default layout leaves a panel too small to read: {}", W, H, p);
    // The first fit of a run, in a window wide enough for both side panels: an inspector that a narrow window put in as a tab
    // behind the scene tree (a layout saved like that, G927) goes back on the right, and so does a squeezed middle.
    if (!std::exchange(m_fitStarted, true)) {
        const bool squeezed = central.size.x < W * 0.1f || central.size.y < H * 0.1f;
        if ((tabbedNow && !fit.tabbed) || squeezed) {
            log::get(name())->info("editor: the saved layout {} at {:.0f} x {:.0f}: the panels are put back where they start",
                                   squeezed ? "squeezes the scene view" : "has the inspector as a tab behind the scene tree", W, H);
            m_panelsTabbed = false;
            defaultLayout(dock);
            return;
        }
    }
    if (fit.tabbed != m_panelsTabbed && (fit.tabbed ? found[1] : tabbedNow)) {
        // Too narrow for two side panels, or wide enough again: lay out afresh.
        m_panelsTabbed = fit.tabbed;
        log::get(name())->info("editor: {} px wide, the inspector {}", int(W), fit.tabbed ? "is a tab next to the scene tree" : "is back on the right");
        defaultLayout(dock);
        return;
    }
    m_panelsTabbed = tabbedNow; // a layout of the person's own may have neither
    const float want[3] = { fit.left, fit.right, fit.bottom };
    for (int i = 0; i < 3; ++i) {
        if (!shown(i) || want[i] <= 0.0f || (i == 2 && tall)) continue;
        const glm::vec2 size = i == 2 ? glm::vec2(nodes[i].size.x, want[i]) : glm::vec2(want[i], nodes[i].size.y);
        gui::dock::setSize(nodes[i].id, size);
        m_fitSeen[i] = want[i];
    }
}

void EditorModule::inspectorPanel() {
    if (!m_showInspector) return;
    placeNextDebugWindow(glm::vec2(340, 60), glm::vec2(360, 0));
    static const std::string title = ui::title(ui::icons::tb::PointerSearch, "Inspector");
    if (!gui::begin(title.c_str(), &m_showInspector)) {
        if (!m_showInspector) keepPrefs();
        gui::end();
        return;
    }
    // Fields outside the property grid (Components, the grip editor) start their values on the grid's column line, so
    // dragging that line moves every section's values (propertyGrid's table puts a cell padding either side of it).
    ui::setFieldLabelColumn(std::clamp(m_prefs.labelColumn, 3.0f, 30.0f) + 2.0f * gui::style().cellPadding.x / gui::fontSize());
    if (m_hasSelection || !m_inspectGroup.empty()) m_inspectFile.clear(); // a scene item or group picked after the file wins
    if (graphInspector()) {
        // The Graph tab shows: its picked node.
    } else if (animInspector() || machineInspector() || clipInspector()) {
        // A state picked in the Animation or State Machine panel, a bone, fix or note in the clip viewer.
    } else if (!m_hasSelection && !m_inspectFile.empty() && fileInspector()) {
        // A file picked in the Project panel.
    } else if (!m_hasSelection && !m_inspectGroup.empty()) {
        groupInspector();
    } else if (!m_hasSelection) {
        gameSettingsInspector();
        gameDataInspector();
    } else {
        const std::string titleHere = selectedTitle(); // the mood row follows a mood switch
        // The top (Kees 2026-11-25): its name, editable by double-click or F2, with its ID small beside it and a copy
        // button; no Identity section under it.
        std::vector<editor::Prop> list = props(m_selected);
        std::string id;
        for (const editor::Prop& p : list)
            if (p.section == "Identity" && p.name == "ID") id = editor::formatValue(p, p.get());
        std::erase_if(list, [](const editor::Prop& p) { return p.section == "Identity"; });
        inspectorTitle(titleHere, id);
        hintsBar(m_selected); // what it is missing ("This character has no collider"), each with a button that adds it
        if (list.empty()) gui::textDisabled("Nothing to show for this one (it may have just gone).");
        // A model: where it stands first, then what it does (Components, + Add component), then the rest, as other editors do.
        if (m_selected.kind == Item::Kind::Model) {
            std::vector<editor::Prop> place, rest;
            for (editor::Prop& p : list) (p.section == "Placement" || p.section == "Transform" ? place : rest).push_back(std::move(p));
            propertyGrid(place, titleHere);
            componentsInspector(m_selected);
            list = std::move(rest);
        }
        // The land a script made: how it was made, changed here and made again (EditorTerrainUi.cpp), before its body rows.
        if (m_selected.kind == Item::Kind::Body && !terrainOwnerOf(m_selected.id).empty()) terrainInspector();
        propertyGrid(list, titleHere);
        // G140 (Kees 2026-11-28): the see-through is the game's own switch (a script's tune.flag on its Inspector page),
        // not an engine setting on the Camera page.
        if (m_selected.kind == Item::Kind::Body) bodyInspectorExtras(m_selected); // Made by, View source, Save as prefab
        watchInspectorExtras(m_selected); // an effect's Play again and Stop, a script's Open and Reload
        sceneCameraExtras(m_selected); // E9: a scene camera's Look through it, Move it to the view; the game camera's Make a scene camera here
    }
    ui::setFieldLabelColumn(0.0f);
    gui::end();
}

void EditorModule::inspectorTitle(const std::string& title, const std::string& id) {
    namespace tb = ui::icons::tb;
    const bool renamable = m_selected.kind == Item::Kind::Model && m_app && m_app->getModule<ModelModule>();
    const bool focused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    m_inspectorFocused = focused;
    if (renamable && focused && !m_inspRenaming && m_f2Rename) {
        m_f2Rename = false;
        m_inspRenaming = true;
        m_inspRenameFocus = true;
        std::snprintf(m_inspRenameBuf, sizeof m_inspRenameBuf, "%s", title.c_str());
    }
    if (!renamable || m_inspRenameOf != m_selected.id) {
        m_inspRenaming = m_inspRenaming && renamable && m_inspRenameOf == m_selected.id;
        m_inspRenameOf = m_selected.id;
    }
    {
        uint32_t tint = 0;
        bool exact = false;
        const ui::Icon shown = shownIcon(m_selected, &tint, &exact);
        auto* sm = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        inspectorIcon(shown, tint, exact, false, m_selected.kind == Item::Kind::Model && sm ? sm->placedKey(m_selected.id) : std::string());
    }
    gui::sameLine();
    // The name sits in the middle of the icon's height.
    const float rowTop = gui::cursorPosY();
    ui::pushFont(ui::font(ui::Font::Heading));
    const float nameHeight = gui::frameHeight();
    gui::popFont();
    gui::setCursorPosY(rowTop + std::max(0.0f, std::round((inspectorIconSize() - nameHeight) * 0.5f)));
    if (m_inspRenaming) {
        if (m_inspRenameFocus) {
            gui::setKeyboardFocusHere();
            m_inspRenameFocus = false;
            m_inspRenameWait = 3; // the box takes the keys a frame later: don't close it before
        }
        gui::setNextItemWidth(std::max(gui::fontSize() * 8.0f, gui::contentRegionAvail().x - gui::fontSize() * 8.0f));
        const bool enter = gui::inputText("##inspName", m_inspRenameBuf, sizeof m_inspRenameBuf,
                                          gui::InputTextFlags::EnterReturnsTrue | gui::InputTextFlags::AutoSelectAll);
        ui::explain("Name", "Type its new name and press Enter (Escape keeps the old one). One undo step; Save keeps it.");
        if (m_inspRenameWait > 0) --m_inspRenameWait;
        if (enter) {
            setModelName(m_selected.id, m_inspRenameBuf);
            m_inspRenaming = false;
        } else if (gui::isKeyPressed(Key::Escape, false) || (!gui::isItemActive() && m_inspRenameWait == 0)) {
            m_inspRenaming = false;
        }
    } else {
        ui::pushFont(ui::font(ui::Font::Heading));
        gui::alignTextToFramePadding();
        gui::textUnformatted(title.c_str());
        gui::popFont();
        if (renamable) {
            if (gui::isItemHovered() && gui::isMouseDoubleClicked(khy::MouseButton::Left)) {
                m_inspRenaming = true;
                m_inspRenameFocus = true;
                std::snprintf(m_inspRenameBuf, sizeof m_inspRenameBuf, "%s", title.c_str());
            }
            ui::explain(title.c_str(), "Its name. Double-click it (or press F2 here) to give it a name of your own; the scene tree shows it too.");
        }
    }
    if (!id.empty()) // the ID, small and quiet, at the far right of the line (Kees 2026-11-26: the name needs room)
        idAtRight(id.size() > 8 ? id.substr(0, 8) + "..." : id, "Its ID " + id + ": a UUID that stays when it is renamed or moved. Scripts find it with scene.byId(id).",
                  "Copy its whole ID to the clipboard (for scene.byId in a script, or a note).", id);
    gui::separator();
}

void EditorModule::applyLight(const std::string& key, const LightOverride& o) {
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) return;
    if (const int slot = scripts->lightSlot(key); slot >= 0) {
        o.applyTo(m_app->lighting().at(slot)); // place, colour, strength, range, on and (G837) a spot's cone
    }
    scripts->setLightOverride(key, o);
}

bool EditorModule::save(std::string* message) {
    if (askOwnCopyFirst(message)) return false;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    std::string where, error, msg;
    bool ok = false;
    if (!scripts && (clothEditsDirty() || hairEditsDirty())) {
        // A game with no scripts (the cloth demo): only the Cloth and Hair panels' tunes, next to the game.
        ok = true;
        if (clothEditsDirty()) ok = saveClothEdits(&msg) && ok;
        if (hairEditsDirty()) {
            std::string hairMsg;
            ok = saveHairEdits(&hairMsg) && ok;
            msg += (msg.empty() ? "" : "; ") + hairMsg;
        }
        if (ok) m_undo.markSaved();
    } else if (!scripts) {
        msg = "Nothing to save: this game runs no scripts.";
    } else if (scripts->savePlacedOverrides(&where, &error)) {
        ok = true;
        const EditorOverrides& o = scripts->placedOverrides();
        const size_t placed = o.models.size() + o.lights.size();
        msg = placed == 0 ? std::string("Saved") : "Saved " + std::to_string(placed) + " placed model(s) and light(s) to " + where;
        if (!o.groups.empty()) msg += ", " + std::to_string(o.groups.size()) + " in groups";
        if (m_moodEdited) {
            std::string moodMsg;
            ok = saveMood(&moodMsg) && ok;
            msg += "; " + moodMsg;
        }
        if (m_terrainEdited) { // the terrain brush (EditorTerrainUi.cpp)
            std::string terrainMsg;
            ok = terrainSave(&terrainMsg) && ok;
            msg += "; " + terrainMsg;
        }
        if (!m_tlEditedIds.empty()) { // the timeline panel (EditorTimelineUi.cpp)
            std::string tlMsg;
            ok = timelineSave(&tlMsg) && ok;
            msg += "; " + tlMsg;
        }
        // Prefabs changed in the inspector (EditorPrefabUi.cpp).
        for (const std::string& p : std::vector<std::string>(m_prefabsDirty.begin(), m_prefabsDirty.end())) {
            std::string prefabMsg;
            ok = savePrefab(p, &prefabMsg) && ok;
            msg += "; " + prefabMsg;
        }
        if (std::string itemsMsg; studioSaveItems(&itemsMsg)) { // Animation Studio > Holding > Items being tried
            if (!itemsMsg.empty()) msg += "; " + itemsMsg;
        } else {
            ok = false;
            msg += "; " + itemsMsg;
        }
        if (weaponStyleDirty()) { // the Weapon Styles view (EditorWeaponStyleUi.cpp; Kees 2026-12-03: "can I not press Control S?")
            std::string styleMsg;
            ok = weaponStyleSave(&styleMsg) && ok;
            msg += "; " + styleMsg;
        }
        if (m_interactDirty) { // the Interactions section (EditorInteractUi.cpp)
            std::string interactMsg;
            ok = saveInteractions(&interactMsg) && ok;
            msg += "; " + interactMsg;
        }
        if (ok && clipEditsDirty()) {
            std::string clipMsg;
            ok = saveClipEdits(&clipMsg);
            msg += "; " + clipMsg;
        }
        if (ok && clothEditsDirty()) {
            std::string clothMsg;
            ok = saveClothEdits(&clothMsg);
            msg += "; " + clothMsg;
        }
        if (ok && hairEditsDirty()) {
            std::string hairMsg;
            ok = saveHairEdits(&hairMsg);
            msg += "; " + hairMsg;
        }
        if (ok && thingsDirty()) {
            std::string thingsMsg;
            ok = saveThings(&thingsMsg);
            msg += "; " + thingsMsg;
        }
        if (ok && levelDirty()) {
            std::string levelMsg;
            ok = saveLevel(&levelMsg);
            msg += "; " + levelMsg;
        }
        if (ok && wiresDirty()) {
            std::string wiresMsg;
            ok = saveWires(&wiresMsg);
            msg += "; " + wiresMsg;
        }
        if (ok && pathsDirty()) { // the Paths panel (EditorPathsUi.cpp, G781): beside the scene file
            std::string pathsMsg;
            ok = savePaths(&pathsMsg);
            msg += "; " + pathsMsg;
        }
        if (ok && zonesDirty()) {
            std::string zonesMsg;
            ok = saveZones(&zonesMsg);
            msg += "; " + zonesMsg;
        }
        if (ok && tableDirty()) { // the Table window (EditorMediaUi.cpp)
            std::string tableMsg;
            ok = saveTable(&tableMsg);
            msg += "; " + tableMsg;
        }
        if (ok) m_undo.markSaved();
    } else {
        msg = "Not saved: " + error;
    }
    log::get(name())->info("{}", msg);
    m_status = msg;
    m_statusUntil = float(gui::time()) + 4.0f;
    if (message) *message = msg;
    return ok;
}

void EditorModule::loadPrefsOnce() {
    if (m_prefsLoaded) return;
    m_prefsLoaded = true;
    m_prefs = editor::loadPrefs();
    ui::setColourNotation(m_prefs.colourNotation);
    m_showInspector = m_prefs.showInspector;
    restorePanels();
}

void EditorModule::renderUi() {
    if (!m_app) return;
    m_frameItemsValid = false;
    if (m_open) watchRefresh(); // effects, sounds, scripts and events as they are this frame (EditorWatchUi.cpp)
    if constexpr (dev::kEnabled) bindLua();
    if (!m_menuHooked) {
        loadPrefsOnce();
        registerCommands();
        // The menu bar, the activity bar and the status bar go before the dock space.
        m_app->debugUi().setMenuBar([this] { chrome(); });
        m_menuHooked = true;
    }
    {
        KHY_PROFILE_SCOPE("Editor.problems");
        pollProblems();
    }
    // G550 (Kees 10 Dec: the game's music went on in the editor, with no way to stop it): the game is heard while it runs
    // and the status bar's Sound is on; a paused game is silent, as in Unity and Godot. The editor's own previews still play.
    if (auto* audio = m_app->getModule<AudioModule>()) audio->setGameSilenced(m_open && (m_prefs.muteGame || m_app->isPaused()));
    playHint();
    if (installerScreen()) return; // a download's first start: only the installer (EditorInstallerUi.cpp)
    if (assistantWindow()) return; // the assistant popped out into its own window: only the chat (EditorAssistantUi.cpp)
    if (startScreen()) {           // started on its own: the projects to pick from (EditorStartUi.cpp)
        tipAuditStart();
        return;
    }
    if (!m_open) return;
    if (ui::colourNotation() != m_prefs.colourNotation) { // the chip beside a colour field switched them all: kept for the next run
        m_prefs.colourNotation = ui::colourNotation();
        editor::savePrefs(m_prefs);
    }
    shortcuts();
    // F5 (Play) in shortcuts() just closed the editor: nothing more this frame. Drawing on would put the scene view's
    // rectangle back as the game's area (centre()), and the game played in that rectangle with black round it.
    if (!m_open) return;
    syncView(); // the view follows a page opened from elsewhere; the game panels follow the view (EditorViews.cpp)
    {
        KHY_PROFILE_SCOPE("Editor.outline");
        frameItems();
    }
    const std::vector<Item>& items = frameItems();
    // Screenshots and tests: KHY_EDITOR_SELECT=Sun picks the first row whose name has that in it.
    if (!m_hasSelection && !m_selectGaveUp)
        if (const char* want = dev::env("KHY_EDITOR_SELECT"); want && *want && !select(want) && ++m_selectTries == 240) {
            // Say so once, with names that do exist, instead of a picture with nothing picked.
            m_selectGaveUp = true;
            std::string some;
            for (size_t i = 0; i < items.size() && i < 400; i += std::max<size_t>(1, items.size() / 8))
                some += (some.empty() ? "" : ", ") + items[i].label;
            log::get(name())->warn("KHY_EDITOR_SELECT='{}' found no row in 240 frames (some rows: {})", want, some);
        }
    // Panels newer than a saved layout (imgui.ini next to the game) would
    // float over the scene: note which have no saved place before they are
    // first drawn, and tab them in with Problems once the layout is there.
    if (!m_newPanelsChecked) {
        m_newPanelsChecked = true;
        const char* ids[] = { kAnimation, kMachine, kClips, kLook, kCloth, kStudio };
        for (int i = 0; i < 6; ++i) m_dockNew[i] = !gui::dock::hasSettings(gui::hash(ids[i]));
    }
    // First open: no layout saved for the dock space yet, so lay the panels out.
    if (const unsigned dock = m_app->debugUi().dockSpaceId(); dock != 0) {
        // The second frame: the other panels have been drawn once by then.
        if (!m_layoutChecked && ++m_openFrames >= 2) {
            gui::dock::Node node;
            m_resetLayout = m_resetLayout || !gui::dock::node(dock, node) || node.leaf;
            // A layout saved before the Project panel existed: lay out afresh once, so it is docked under the side bar
            // instead of floating over the game.
            if (!m_resetLayout && ((m_prefs.showProject && !gui::dock::hasSettings(gui::hash(kProject))) ||
                                   (m_prefs.showAssistant && !gui::dock::hasSettings(gui::hash(kAssistant))))) {
                log::get(name())->info("editor: the layout has no Project panel or assistant place yet: the panels are put back where they start");
                m_resetLayout = true;
            }
            // Problems or Output tabbed in the game's own node (a saved layout with no bottom panel, hard tasks 7 Dec): the
            // Animation, Graph, Procedural and Assets views lay their tool page over that node, and the docked tab was drawn
            // on top of it (voxel_demo: Problems over Voxels). They get a bottom panel again, the rest of the layout kept.
            gui::dock::Node central;
            if (!m_resetLayout && gui::dock::centralNode(dock, central)) {
                std::vector<const char*> inMiddle;
                for (const char* id : { kProblems, kOutput })
                    if (gui::dock::Window w; gui::dock::window(gui::hash(id), w) && (w.dockId == central.id || w.dockNode == central.id)) inMiddle.push_back(id);
                if (!inMiddle.empty()) {
                    gui::Id middle = central.id;
                    const gui::Id bottom = gui::dock::split(middle, gui::Dir::Down, 0.3f, &middle);
                    for (const char* id : inMiddle) gui::dock::put(id, bottom);
                    gui::dock::finish(dock);
                    m_fitW = m_fitH = 0.0f;
                    m_fitSettle = 3;
                    log::get(name())->info("editor: Problems/Output were tabs in the game's own place: back in a bottom panel under it");
                }
            }
            m_layoutChecked = true;
        }
        // (A panel in the middle is allowed now: the Scene view is a panel there, and others may be tabs beside it.)
        if (m_resetLayout) {
            defaultLayout(dock);
            m_resetLayout = false;
        }
    }
    // Screenshots and tests: KHY_EDITOR_RUN=view.problems,palette.open runs
    // those commands once the layout is in place (the third frame); an entry
    // "240:lod.flyAway" waits until the editor's 240th frame (task 158-13: a
    // show script frames the level first, then the camera flies away).
    static std::vector<std::pair<int, std::string>> later; // one editor per program
    static int editorFrames = 0;
    bool held = false;
    if (m_stepWaitSince >= 0) { // code.waitServer
        const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::string busy;
        const bool settled = codeServerSettled(code(), &busy);
        if (settled || now - m_stepWaitSince > 120000) {
            log::get(name())->info("code.waitServer: {} after {:.1f} s", settled ? "ready" : "gave up (" + busy + ")", double(now - m_stepWaitSince) / 1000.0);
            m_stepWaitSince = -1;
        } else {
            held = true;
        }
    }
    if (!held) ++editorFrames;
    for (size_t i = 0; !held && i < later.size();)
        if (later[i].first <= editorFrames) {
            if (!runCommand(later[i].second)) log::get(name())->warn("KHY_EDITOR_RUN: no command '{}' (or it is disabled now)", later[i].second);
            later.erase(later.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    machineDocTick();
    soundGraphTick();
    effectsTick();
    if (!m_runsDone && m_openFrames >= 3) {
        m_runsDone = true;
        if (const char* t = dev::env("KHY_EDITOR_TALL"); t && *t == '1') setTallPanel(true);
        // KHY_EDITOR_PAGE=projects (./khy editor): start on the Projects page, like Godot's project list (task 227).
        if (const char* page = dev::env("KHY_EDITOR_PAGE"); page && std::strcmp(page, "projects") == 0) m_tab = Tab::Projects;
        if (const char* w = dev::env("KHY_EDITOR_WORKLIGHT"); w && *w == '1') m_workLight = true;
        // KHY_EDITOR_CODE=<file>[;<file>...] opens those files in the Code tab (pictures and tests). A relative path is the
        // game's (scripts/game.lua), as the recipes write it: the program's own folder is the working folder of an editor
        // the launcher started, so it was looked for there and not found (row 62 on c53eef97d).
        if (const char* files = dev::env("KHY_EDITOR_CODE"); files && *files) {
            auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
            std::string game = scripts ? scripts->projectFolder() : std::string();
            if (game.empty()) game = currentProjectFolder().string();
            auto openOne = [&](const std::string& one) {
                std::error_code ec;
                const std::filesystem::path inGame = std::filesystem::path(game) / one;
                if (std::filesystem::path(one).is_relative() && !game.empty() && std::filesystem::is_regular_file(inGame, ec))
                    openCode(inGame.lexically_normal().string());
                else
                    openCode(one);
            };
            std::string list = files;
            for (size_t at = 0; at <= list.size();) {
                const size_t end = list.find(';', at);
                const std::string one = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
                if (!one.empty()) openOne(one);
                if (end == std::string::npos) break;
                at = end + 1;
            }
        }
        // scene.blueprint TOGGLES a saved pref, so a run on a machine whose pref is already on switched it OFF (158-9's
        // pictures): this sets it either way, for this run only (not saved).
        if (const char* b = dev::env("KHY_EDITOR_BLUEPRINT"); b && (*b == '1' || *b == '0')) m_prefs.blueprint = (*b == '1');
        if (tipAuditBegin()) m_tipAuditStep = 0;
        if (const char* run = dev::env("KHY_EDITOR_RUN"); run && *run) {
            std::string list = run;
            size_t at = 0;
            while (at <= list.size()) {
                const size_t comma = std::min(list.find(',', at), list.size());
                std::string id = list.substr(at, comma - at);
                const size_t colon = id.find(':');
                if (colon != std::string::npos && colon > 0 && std::all_of(id.begin(), id.begin() + std::ptrdiff_t(colon), [](char c) { return c >= '0' && c <= '9'; })) {
                    later.emplace_back(khy::toInt(id.substr(0, colon).c_str()), id.substr(colon + 1));
                    at = comma + 1;
                    continue;
                }
                if (!id.empty() && !runCommand(id)) log::get(name())->warn("KHY_EDITOR_RUN: no command '{}' (or it is disabled now)", id);
                at = comma + 1;
            }
        }
    }
    if (m_tipAuditStep >= 0) tipAuditStep();
    if (m_openFrames >= 3 && (m_dockNew[0] || m_dockNew[1] || m_dockNew[2] || m_dockNew[3] || m_dockNew[4] || m_dockNew[5])) {
        const char* ids[] = { kAnimation, kMachine, kClips, kLook, kCloth, kStudio };
        const gui::Id problems = problemsDock();
        for (int i = 0; i < 6; ++i) {
            if (!m_dockNew[i]) continue;
            gui::dock::Window w;
            if (!gui::dock::window(gui::hash(ids[i]), w)) continue; // not drawn yet: its view hasn't been up
            m_dockNew[i] = false;
            if (w.dockId == 0 && problems != 0) gui::dock::put(w.name, problems);
        }
    }
    // G348: a bottom panel an old layout left in the game's own node goes back to the bottom panel (EditorViews.cpp).
    if (m_openFrames >= 3) bottomPanelsOutOfTheMiddle();
    // A module's panel that opens later (a demo's Scripts window, a panel
    // a key brings up), a game's own panel (ui::Panel: the showcase's) and the demo's settings: a tab in the bottom
    // panel, with Problems, not floating over the scene tree or the game (task 158).
    // G706 + G908 (Windows list E on 49e3e11e1: the showcase's panel at (10, 75) over the scene tree, its rows cut off;
    // the destruction demo's settings over it too): it was looked at once, the first frame it was there, and that one
    // look was spent when there was no bottom dock yet, or when an earlier run's imgui.ini had it in a dock that the
    // layout no longer has (a dock of its own, floating: dockId set, so it counted as docked). Now a panel counts as
    // placed only in a dock of this layout, and one that isn't is tried again each frame until the bottom panel is up.
    // One a person pulls out (or floats from its tab menu) is left alone for the run. Not while Play's layout comes back
    // (m_redockAfterPlay puts those back where they were).
    if (m_openFrames >= 3 && m_redockAfterPlay == 0) {
        const gui::Id space = m_app->debugUi().dockSpaceId();
        const gui::Id problems = problemsDock();
        // G706 + G908 round 1 (Windows a5bb6ba30: still floating, and no "docked as a tab" line in any of 6 logs): a panel
        // seen once in the layout was left alone for the run, so one that came out of its dock again afterwards stayed out.
        // Now a panel counts as placed while it is a tab of the layout; one that comes out with no person dragging it goes
        // back (editor::panelSweepStep, at most editor::kPanelPutBacks times), and every frame a panel is left floating the
        // log says why, once for each reason.
        gui::dock::Node bottomNode, central;
        const bool bottomReady = problems != 0 && dockInLayout(space, problems) && gui::dock::node(problems, bottomNode) && bottomNode.leaf;
        const gui::Id middle = gui::dock::centralNode(space, central) ? central.id : 0;
        const bool personHolds = gui::isMouseDown(khy::MouseButton::Left) || gui::isMouseDown(khy::MouseButton::Right) ||
                                 gui::isMouseDown(khy::MouseButton::Middle);
        // Popups, tooltips and real child windows are not panels; a docked panel is a ChildWindow of its dock's host.
        const int notPanel = gui::WindowFlags::Tooltip | gui::WindowFlags::Popup | gui::WindowFlags::NoDocking |
                             // G706 r2 (Windows 0520: ImGuizmo's full-screen "gizmo" layer was taken for a panel): no title bar or
                             // no mouse is an overlay, never a tab.
                             gui::WindowFlags::NoTitleBar | gui::WindowFlags::NoMouseInputs;
        bool waitingForBottom = false; // a panel in sight waits for a bottom panel that is not there
        auto say = [this](const gui::dock::Window& win, const std::string& why) {
            if (m_panelSweepSaid.emplace(win.id, why).second) log::get(name())->info("editor: '{}' {}", win.name, why);
        };
        gui::dock::Window w;
        for (int wi = 0; gui::dock::windowAt(wi, w); ++wi) {
            if (m_seenWindows.count(w.id)) continue; // not a panel, or let go: left alone for the rest of the run
            // A child window with no dock: a real child window, or a panel let go of its dock at the start of this frame that
            // still has the flags of its last (docked) Begin. Not written off for the run (it was: one more way a panel stayed
            // out for good with no line in the log); looked at again next frame.
            if (w.dockId == 0 && !w.dockActive && (w.flags & gui::WindowFlags::ChildWindow)) continue;
            editor::PanelLook look;
            look.panel = !((w.flags & notPanel) || w.name[0] == '#' ||
                std::strcmp(w.name, "Debug##Default") == 0 ||
                std::strncmp(w.name, "WindowOverViewport", 18) == 0 || std::strstr(w.name, "###Side") || std::strstr(w.name, "###SceneView") || std::strstr(w.name, kInspector) ||
                std::strstr(w.name, kProblems) || std::strstr(w.name, kOutput) || std::strstr(w.name, kAnimation) || std::strstr(w.name, kMachine) ||
                std::strstr(w.name, kClips) || std::strstr(w.name, kStudio) || std::strstr(w.name, kLook) ||
                std::strstr(w.name, kWorldBlueprint) || // three panes side by side: big, over the scene (task 174)
                std::strstr(w.name, kDependencies) || std::strstr(w.name, kProcess) || std::strstr(w.name, kWfc) || std::strstr(w.name, kVoxels) ||
                std::strstr(w.name, kEvents) || std::strstr(w.name, kKit) || std::strstr(w.name, kSound) || std::strstr(w.name, kWeaponStyles) ||
                std::strstr(w.name, kProceduralAnim) || // the middle's tools (EditorViews.cpp)
                std::strstr(w.name, kHouse)); // big, over the scene: its plan and the Livable line in view (G433 PC n125)
            look.shown = w.active || w.wasActive;
            // A tool in the middle's own dock space (EditorViews.cpp toolPage) is in its place too.
            look.inLayout = dockInLayout(space, w.dockId) || dockInLayout(gui::hash("khy.editor.middle"), w.dockId);
            // Docs may sit beside the Scene view on purpose (G169); any other panel there was put by an old layout.
            look.inMiddle = middle != 0 && (w.dockId == middle || w.dockNode == middle) && !std::strstr(w.name, kDocs);
            look.placed = m_placedWindows.count(w.id) > 0;
            look.personHolds = personHolds || ui::floatedByPerson(w.id); // dragged out, or floated from its tab menu
            look.bottomReady = bottomReady;
            const auto tries = m_panelPutBacks.find(w.id);
            look.putBacks = tries == m_panelPutBacks.end() ? 0 : tries->second;
            switch (editor::panelSweepStep(look)) {
            case editor::PanelStep::Ignore:
                m_seenWindows.insert(w.id);
                // A floating window in sight that the sweep never docks: said once, so a panel wrongly taken for one of the
                // editor's own (its name, or no-docking flags) shows in the log.
                if (look.shown && w.dockId == 0 && !(w.flags & (gui::WindowFlags::Tooltip | gui::WindowFlags::Popup | gui::WindowFlags::ChildWindow)) &&
                    w.name[0] != '#' && std::strcmp(w.name, "Debug##Default") != 0 && std::strncmp(w.name, "WindowOverViewport", 18) != 0)
                    log::get(name())->info("editor: '{}' floats and is never docked by the editor: one of its own windows, or it asks for no docking (flags 0x{:x})",
                                           w.name, unsigned(w.flags));
                break;
            case editor::PanelStep::Home:
                m_placedWindows.insert(w.id);
                break;
            case editor::PanelStep::Wait:
                // Only a panel that floats in sight is worth a line: one not drawn says nothing new.
                if (look.shown) say(w, std::string("is not a tab of the layout yet: ") + editor::panelWaitWhy(look));
                if (look.shown && !look.bottomReady) waitingForBottom = true;
                break;
            case editor::PanelStep::Dock:
                gui::dock::put(w.name, problems);
                ++m_panelPutBacks[w.id];
                log::get(name())->info("editor: '{}' docked as a tab in the bottom panel ({})", w.name,
                                       look.inMiddle ? "it was a tab in the game's own place"
                                       : w.dockId != 0 ? "an earlier layout's dock, gone from this one" : "it was floating");
                break;
            case editor::PanelStep::DockAgain:
                gui::dock::put(w.name, problems);
                ++m_panelPutBacks[w.id];
                log::get(name())->info("editor: '{}' came out of the layout with no one dragging it (dock 0x{:08x}): back in the bottom panel ({} of {})",
                                       w.name, w.dockId, m_panelPutBacks[w.id], editor::kPanelPutBacks);
                break;
            case editor::PanelStep::LetGo:
                m_seenWindows.insert(w.id);
                log::get(name())->info("editor: '{}' left where it is for this run ({})", w.name,
                                       look.putBacks >= editor::kPanelPutBacks ? "it keeps leaving the bottom panel: its own code, or another part of the editor, places it"
                                                                               : "pulled out of its dock by a person");
                break;
            }
        }
        // G706 + G908 round 2 (Windows 0520 on fe29952fc, all 3 runs: every game and demo panel "is not a tab of the layout
        // yet: no bottom panel yet", and Problems and Output each floated on their own at the bottom, flags 0): the sweep
        // waited for a bottom panel that never came. Now, when a panel in sight has waited two frames for one, the bottom
        // panel is made: a dock under the game's own place, with Problems and Output in it (at most kPanelPutBacks times a
        // run). The log says what Problems and Output were, to find out what lost it.
        m_bottomWaitFrames = waitingForBottom ? m_bottomWaitFrames + 1 : 0;
        if (editor::makeBottomPanelNow(waitingForBottom, middle != 0, m_bottomBuilds, m_bottomWaitFrames)) {
            m_bottomWaitFrames = 0;
            ++m_bottomBuilds;
            auto was = [&](const char* id) {
                gui::dock::Window p;
                if (!gui::dock::window(gui::hash(id), p)) return std::string("not drawn yet");
                char line[96];
                gui::dock::Node n;
                std::snprintf(line, sizeof line, "dock 0x%08x%s%s", unsigned(p.dockId), p.dockId == 0 ? " (floating)" : "",
                              p.dockId == 0 ? "" : !gui::dock::node(p.dockId, n) ? " (gone)" : !dockInLayout(space, p.dockId) ? " (outside the layout)" : !n.leaf ? " (split)" : "");
                return std::string(line);
            };
            const std::string problemsWas = was(kProblems), outputWas = was(kOutput);
            gui::Id rest = middle;
            const gui::Id made = gui::dock::split(middle, gui::Dir::Down, 0.3f, &rest);
            gui::dock::put(kProblems, made);
            gui::dock::put(kOutput, made);
            gui::dock::finish(space);
            m_fitW = m_fitH = 0.0f; // fit the new bottom panel to its share of the window
            m_fitSettle = 3;
            log::get(name())->info("editor: no bottom panel in the layout (Problems: {}; Output: {}): made one under the game, "
                                   "dock 0x{:08x} ({} of {}); the waiting panels go in next",
                                   problemsWas, outputWas, made, m_bottomBuilds, editor::kPanelPutBacks);
        }
    }
    // Back from Play (F2): a panel that was docked when Play started and that the hidden layout let go of goes back
    // where it was, a few frames on, once the docks are up again. One a person pulled out before Play stays out.
    // Not only a panel left floating: one whose dock was lost while the layout was hidden sits in a dock of its own over
    // the others (b44, lesson 1 step 13: the Scripts (Lua) panel lay over the whole Problems tab), and one whose dock was
    // split now shares it. Each goes back into its own dock when that is still a whole dock of the layout, else in with
    // Problems: a tab, never over another panel.
    if (m_redockAfterPlay > 0 && --m_redockAfterPlay == 0) {
        const gui::Id space = m_app->debugUi().dockSpaceId();
        const auto inLayout = [space](gui::Id id) {
            gui::dock::Node n;
            return id != 0 && gui::dock::node(id, n) && n.leaf && !n.central && gui::dock::nodeHolds(space, id);
        };
        gui::dock::Window w;
        for (int wi = 0; gui::dock::windowAt(wi, w); ++wi) {
            const auto was = m_dockedBeforePlay.find(w.id);
            // Nothing moves a panel while the layout is hidden: a dock that changed was changed by hiding it.
            if (was == m_dockedBeforePlay.end() || (w.dockId == was->second && inLayout(w.dockId))) continue;
            if (std::strstr(w.name, "###SceneView") || (w.dockId == was->second && gui::dock::nodeHolds(space, w.dockId))) continue; // the middle's own
            const gui::Id to = inLayout(was->second) ? was->second : problemsDock();
            if (to == 0) continue;
            gui::dock::put(w.name, to);
            log::get(name())->info("back from Play: '{}' docked again{}", w.name, to == was->second ? "" : " (with Problems: its own dock was gone)");
        }
        m_retabAfterPlay = 3; // the tabs are back in their docks a frame or two later
    }
    // Then each dock's tabs in the order they had, and the tab that was shown in front again.
    if (m_retabAfterPlay > 0 && --m_retabAfterPlay == 0)
        for (const auto& [dock, tabs] : m_tabsBeforePlay) gui::dock::setTabs(dock, tabs.first, tabs.second);
    if (m_openFrames < 3) ++m_openFrames;
    {
        KHY_PROFILE_SCOPE("Editor.sideBar");
        sideBar(items);
        drawPart("Project", [this] { projectPanel(); });
    }
    if (m_view == Workspace::Scene || m_view == Workspace::Animation || m_view == Workspace::Assets || m_view == Workspace::Ui ||
        (m_view == Workspace::Graph && m_tab == Tab::Graph)) { // the Node Graph page: a picked node, the variables, a block's pins
        KHY_PROFILE_SCOPE("Editor.inspector");
        drawPart("Inspector", [this] { inspectorPanel(); });
    }
    m_f2Rename = false; // a rename F2 that neither the tree nor the Inspector took (no model picked) is not kept for later
    problemsPanel();
    drawPart("A media window", [this] { mediaWindows(); }); // the sound preview and the table view (EditorMediaUi.cpp)
    drawPart("Import", [this] { importWindow(); }); // files picked with Import or dropped on the window (EditorImportUi.cpp)
    drawPart("Export", [this] { exportWindow(); }); // File > Export Game (EditorExportUi.cpp)
    rewindWindow(); // View > Motion Recorder (EditorRewindUi.cpp)
    drawPart("Source Control", [this] { sourceControlTick(); sourceControlPanel(); }, &m_showSourceControl); // EditorSourceControlUi.cpp, G151
    ownCopyWindow(); // a game that came with the engine: "Make my own copy" (EditorOwnCopyUi.cpp)
    closeAskWindow(); // closing with unsaved changes asks first
    objectAnimWindow(); // a thing's own Animations screen (EditorObjectUi.cpp)
    drawPart("The assistant", [this] { assistantPanel(); }); // the AI assistant at the lower right (EditorAssistantUi.cpp)
    aiTick();         // the AI's pulses on controls (EditorAiUi.cpp)
    {
        KHY_PROFILE_SCOPE("Editor.panels");
        { KHY_PROFILE_SCOPE("Editor.p.output"); outputPanel(); }
        { KHY_PROFILE_SCOPE("Editor.p.hooks"); drawPart("A tool", [this] { timelineTick(); behaviourTick(); cityTick(); twodTick(); worldTick(); cityPlansTick(); }); } // hooks and test steps of the tools the views draw
        { KHY_PROFILE_SCOPE("Editor.p.view"); viewPanels(); } // the view's own bottom windows (EditorViews.cpp)
    }
    if (m_tallFrames > 0) {
        --m_tallFrames;
        applyTallPanel();
    }
    if (m_openFrames >= 3) fitPanelsToWindow();
    {
        KHY_PROFILE_SCOPE("Editor.centre");
        centre();
        paintGaps();
        watchLostPanels();
    }
    {
        KHY_PROFILE_SCOPE("Editor.sceneOverlay");
        sceneOverlay();
        padOverlay();
    }
    {
        KHY_PROFILE_SCOPE("Editor.blueprint");
        blueprintPanes();
    }
    ui::panelEdges(); // every panel outlined (R6), after all of them are drawn
    gui::dockSplitterGrips(ui::colour(ui::Colour::Slate), ui::colour(ui::Colour::Night)); // E6: a grip on every panel edge, dark on the lit gap while hovered
    palette(items);
    if (!m_focusLater.empty() && --m_focusLaterFrames >= 0) {
        const std::string laterHere = m_focusLater;
        focusWindow(laterHere.c_str());
        if (m_focusLaterFrames <= 0) m_focusLater.clear();
    }
    if (!m_focusWindow.empty()) {
        gui::setWindowFocus(m_focusWindow.c_str());
        m_focusWindow.clear();
    }
    // The frame rate readout over the game's picture, not over the scene tree.
    if (m_app) m_app->debugUi().setFpsCorner(m_sceneUi.z > 0.0f ? m_sceneUi.x : -1.0f, m_sceneUi.y);
    m_frameItemsValid = false; // outside the UI the scene changes: outline() again
}

const std::vector<EditorModule::Item>& EditorModule::frameItems() const {
    if (m_frameItemsValid) return m_frameItems;
    m_frameItemsValid = true;
    std::vector<Item> rest;
    size_t at = 0;
    buildOutline(rest, &at);
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const size_t count = models ? models->instanceCount() : 0;
    ModelRows& m = m_modelRows;
    if (count != m.count || ++m.age > 30) {
        // The model rows again: when the count changes, and every half second
        // (an instance gone since is skipped by whoever reads its row: it has
        // no bounds and no props). A town's 30,000 cost milliseconds a frame.
        std::vector<Item> rows;
        appendModelRows(rows);
        m.count = count;
        m.age = 0;
        m.prefix = at;
        m.size = rows.size();
        m_frameItems = std::move(rest);
        m_frameItems.insert(m_frameItems.begin() + std::ptrdiff_t(at), std::make_move_iterator(rows.begin()), std::make_move_iterator(rows.end()));
        return m_frameItems;
    }
    // The rest around the kept model rows: everything after them, then everything before.
    const auto blockEnd = m_frameItems.begin() + std::ptrdiff_t(m.prefix + m.size);
    m_frameItems.erase(blockEnd, m_frameItems.end());
    m_frameItems.insert(m_frameItems.end(), std::make_move_iterator(rest.begin() + std::ptrdiff_t(at)), std::make_move_iterator(rest.end()));
    m_frameItems.erase(m_frameItems.begin(), m_frameItems.begin() + std::ptrdiff_t(m.prefix));
    m_frameItems.insert(m_frameItems.begin(), std::make_move_iterator(rest.begin()), std::make_move_iterator(rest.begin() + std::ptrdiff_t(at)));
    m.prefix = at;
    return m_frameItems;
}

// KHY_EDITOR_TIP_AUDIT=file (task 158-11): show every view in turn for a few
// frames while the tooltip audit listens, then write which controls drawn had
// no tooltip (khy/TooltipAudit.h; tools/editor/tip_audit.sh runs it per demo) and close the program.
bool EditorModule::tipAuditBegin() {
    const char* audit = dev::env("KHY_EDITOR_TIP_AUDIT");
    if (!audit || !*audit) return false;
    m_tipAuditPath = audit;
    isolation::allowWritesIn(std::filesystem::absolute(audit).parent_path()); // asked for by name on the command line
    tipaudit::start();
    return true;
}

// khy_editor on its own shows the project picker and none of the editor's views: that screen alone is looked at.
void EditorModule::tipAuditStart() {
    if (m_tipAuditFrames < 0) return; // done, the window is closing
    if (m_tipAuditPath.empty() && !tipAuditBegin()) return;
    if (++m_tipAuditFrames < 60) return;
    m_tipAuditFrames = -1;
    tipAuditReport();
}

void EditorModule::tipAuditStep() {
    static constexpr const char* kViews[] = { "view.scene", "view.files", "view.search", "view.systems", "view.problems", "view.output",
                                              "view.console", "view.animation", "view.machine", "view.clips", "view.lighting", "view.voxels", "view.terrain", "view.timeline", "view.behaviour", "view.city",
                                              "view.wfc", "view.events", "view.lod", "view.pathTrace", "view.worldBlueprint", "view.assets", "view.welcome", "view.settings", "view.code", "view.graph",
                                              "view.ui", "view.sceneTab", "view.dependencies", "dependencies.openBroken", "dependencies.matrix",
                                              "dependencies.time", "dependencies.kids", "dependencies.kids", "palette.open" };
    static constexpr int kFramesPerView = 12;
    constexpr int views = int(sizeof kViews / sizeof kViews[0]);
    if (m_tipAuditFrames++ % kFramesPerView != 0) return;
    if (m_tipAuditStep < views) {
        runCommand(kViews[m_tipAuditStep++]);
        return;
    }
    // Then every other docked panel, brought to the front in turn: a module's
    // own window (Performance, Rigid bodies, a demo's settings) behind a tab
    // draws nothing, so its controls would never be seen otherwise.
    if (m_tipAuditStep == views) {
        m_tipAuditWindows.clear();
        gui::dock::Window w;
        for (int i = 0; gui::dock::windowAt(i, w); ++i)
            if (w.dockId != 0 && !(w.flags & gui::WindowFlags::ChildWindow) && w.name[0] != '#' && !w.dockTabVisible)
                m_tipAuditWindows.emplace_back(w.name);
    }
    if (const size_t i = size_t(m_tipAuditStep - views); i < m_tipAuditWindows.size()) {
        gui::setWindowFocus(m_tipAuditWindows[i].c_str());
        ++m_tipAuditStep;
        return;
    }
    m_tipAuditWindows.clear();
    m_tipAuditStep = -1;
    tipAuditReport();
}

void EditorModule::tipAuditReport() {
    tipaudit::stop();
    std::string summary;
    if (tipaudit::writeReport(m_tipAuditPath, &summary)) log::get(name())->info("Tooltip audit written to {}: {}", m_tipAuditPath, summary);
    else log::get(name())->error("KHY_EDITOR_TIP_AUDIT: could not write {}", m_tipAuditPath);
    m_app->window().requestClose(); // the run was for the report: however many panels there are, it ends when all were seen
}

} // namespace khy
