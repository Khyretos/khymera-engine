// The editor's scenes (Kees 2026-11-25: "save multiple scenes in a scenes folder and switch seamlessly"): File > New Scene,
// Open Scene, Save Scene, Save Scene As and Start the game here. A scene with unsaved changes asks "Save changes to
// <scene>?" (Save, Don't Save, Cancel) before another opens, and its name in the menu bar and the window's title gets a *
// while it has them, as in other editors. The scenes themselves: ScriptEditorScenes.cpp.
#include "khy/modules/EditorModule.h"

#include "../ProjectList.h"
#include "khy/Application.h"
#include "khy/AssetIds.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/GameManifest.h"
#include "khy/Gui.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/Prefab.h"
#include "khy/ShapeMesh.h"
#include "khy/Uuid.h"
#include "khy/Window.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/net/ScriptSpawns.h"
#if KHY_ENABLE_JOLT
#include "khy/BreakableBake.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/RigidBodyModule.h"
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <exception>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {
constexpr const char* kAskPopup = "Save changes?##sceneAsk";

// G984 round 2: Move into Scene, its undo and its redo take bodies out of the physics and put copies in their place, and
// RigidWorld wakes what rests round a body it takes out or puts in. In a paused editor nothing steps, so what woke stayed
// awake until the next run (KD: 522 awake against 7, on 23ff9c932). The copy stands where its original stood, so what
// was at rest is put back to rest: every body awake after the edit that was not awake before. Running, physics settles it.
std::unordered_set<uint32_t> awakeNow(Application* app) {
    std::unordered_set<uint32_t> out;
#if KHY_ENABLE_JOLT
    if (auto* rbm = app ? app->getModule<RigidBodyModule>() : nullptr)
        for (const RigidWorld::BodyId a : rbm->world().activeBodies()) out.insert(uint32_t(a));
#else
    (void)app;
#endif
    return out;
}

// Every body the physics keeps, the taken-out ones too (the Inspector's Physics now: Bodies).
size_t bodiesNow(Application* app) {
#if KHY_ENABLE_JOLT
    if (auto* rbm = app ? app->getModule<RigidBodyModule>() : nullptr) return rbm->world().bodyCount();
#else
    (void)app;
#endif
    return 0;
}

size_t restAgain(Application* app, const std::unordered_set<uint32_t>& awakeBefore) {
    size_t slept = 0;
#if KHY_ENABLE_JOLT
    if (auto* rbm = app && app->isPaused() ? app->getModule<RigidBodyModule>() : nullptr)
        for (const RigidWorld::BodyId a : rbm->world().activeBodies())
            if (!awakeBefore.count(uint32_t(a))) {
                rbm->world().sleep(a);
                ++slept;
            }
#else
    (void)app;
    (void)awakeBefore;
#endif
    return slept;
}
constexpr const char* kNamePopup = "Scene name##sceneName";

// game.json "levels" (GameManifest::LevelEntry: the levels the game's scripts build from a level file, KD's site, yard and
// town 1), read again at most every 2 s while a list shows them, so an edit to game.json shows without a restart.
const std::vector<GameManifest::LevelEntry>& manifestLevels(const std::string& game) {
    static std::vector<GameManifest::LevelEntry> cached;
    static std::string cachedFor;
    static double readAt = -10.0;
    const double now = gui::time();
    if (game != cachedFor || now - readAt > 2.0) {
        cached.clear();
        try {
            if (!game.empty()) cached = loadGameManifest(game).levels;
        } catch (const std::exception&) {
            cached = {}; // no or a broken game.json: no list (the Problems panel names the file's fault)
        }
        cachedFor = game;
        readAt = now;
    }
    return cached;
}

// KHY_OPTION_<NAME>, as khy.option(name) reads it (ScriptModule::bindOptions).
std::string optionVariable(const std::string& name) {
    std::string var = "KHY_OPTION_";
    for (const char c : name) var += char(std::toupper(static_cast<unsigned char>(c)));
    return var;
}

// Sets (or, with an empty value, clears) a run option for this program and the scripts it loads next.
void setRunOption(const std::string& var, const std::string& value) {
#ifdef _WIN32
    _putenv_s(var.c_str(), value.c_str()); // "" removes it on Windows
#else
    if (value.empty()) unsetenv(var.c_str());
    else setenv(var.c_str(), value.c_str(), 1);
#endif
}
} // namespace

// The game's levels (game.json "levels"), each a submenu: open its file, play from it, the scripts that build it
// (Kees 19 Dec 16:21 NL: "I have no idea how you get to those scenes or how you actually open them").
void EditorModule::gameLevelsItems() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string game = scripts ? scripts->projectFolder() : std::string();
    const std::vector<GameManifest::LevelEntry>& levels = manifestLevels(game);
    if (levels.empty()) return;
    gui::textDisabled("The game's levels (game.json \"levels\")");
    for (const GameManifest::LevelEntry& l : levels) {
        std::string by;
        for (const std::string& b : l.builtBy) by += (by.empty() ? "" : ", ") + b;
        const bool playing = !m_playLevel.empty() && m_playLevel == l.name;
        const std::string label = l.label + (playing ? "  (Play starts here)" : "") + "##level_" + l.name;
        const std::string tip = l.file + (by.empty() ? std::string() : ", built by " + by) + ". Open it, or play the game from it.";
        if (!ui::beginMenu(tb::LayoutDashboard, label.c_str(), tip.c_str())) continue;
        const bool layout = l.file.ends_with(".layout.json");
        if (ui::menuItem(layout ? tb::BuildingCommunity : tb::LayoutDashboard, ("Open " + l.file).c_str(), nullptr, false,
                         layout ? "A town layout: opens in the Town layout panel (each house a lot to move, turn or change)."
                                : "A level file: opens in the Level panel, where it is drawn and changed.")) {
            if (layout) m_showTown = true;
            else openByKind((std::filesystem::path(game) / l.file).string());
        }
        if (ui::menuItem(tb::PlayerPlay, "Play from here", nullptr, playing,
                         l.optionName.empty()
                             ? "Starts the game over and plays it (the game has no switch for this level: it starts where it always does)."
                             : ("Starts the game over in this level and plays it (sets KHY_OPTION_" + optionVariable(l.optionName).substr(11) + "=" +
                                l.optionValue + " for this editor's runs, until you pick another level or Play from the start).")
                                   .c_str()))
            playFromLevel(l.name);
        if (!l.builtBy.empty()) {
            gui::separator();
            gui::textDisabled("Built by");
            for (const std::string& b : l.builtBy)
                if (ui::menuItem(tb::FileCode, b.c_str(), nullptr, false, "Opens the script in the code editor."))
                    openByKind((std::filesystem::path(game) / "scripts" / b).string());
        }
        gui::endMenu();
    }
    if (!m_playLevel.empty() && ui::menuItem(tb::PlayerSkipBack, "Play from the start", nullptr, false,
                                             "Clears the level Play starts in: the game starts where it always does."))
        playFromLevel("");
    gui::separator();
}

// Play from a level of game.json "levels": its option set (the other levels' cleared), the scripts loaded again, played.
// "" clears every level's option: the game starts where it always does.
void EditorModule::playFromLevel(const std::string& name) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    const std::vector<GameManifest::LevelEntry>& levels = manifestLevels(scripts->projectFolder());
    const GameManifest::LevelEntry* pick = nullptr;
    for (const GameManifest::LevelEntry& l : levels) {
        if (!l.optionName.empty()) setRunOption(optionVariable(l.optionName), "");
        if (l.name == name) pick = &l;
    }
    m_playLevel = pick ? pick->name : std::string();
    if (pick && !pick->optionName.empty()) setRunOption(optionVariable(pick->optionName), pick->optionValue);
    if (name.empty()) {
        m_status = "Play starts where the game always does.";
        m_statusUntil = float(gui::time()) + 5.0f;
        return;
    }
    if (!pick) return;
    scripts->reloadAll(); // the game's scripts again, reading the option
    m_playedBefore = true;
    startPlaying();
    m_status = "Playing from " + pick->label +
               (pick->optionName.empty() ? std::string(" (no level switch: the game's usual start)") : " (KHY_OPTION_" + optionVariable(pick->optionName).substr(11) + "=" + pick->optionValue + ")") +
               ". F2 brings the editor back.";
    m_statusUntil = float(gui::time()) + 8.0f;
}

// Opening or making another scene: first asks about unsaved changes to the open one.
void EditorModule::sceneRequest(const std::string& action, const std::string& target, bool keepStart) {
    m_sceneKeepStart = keepStart;
    m_sceneAction = action;
    m_sceneTarget = target;
    m_sceneProblem.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    keepUnsavedScene(false); // a scene kept aside while the game played: the question is about that one
    if (action == "new" || action == "saveas") {
        m_sceneName[0] = 0;
        // Save As starts from the open scene's name (row 3: an empty box gave no hint what was being copied).
        if (const std::string open = scripts->openSceneName(); action == "saveas" && !open.empty())
            std::snprintf(m_sceneName, sizeof m_sceneName, "%s_copy", open.c_str());
        m_scenePopup = kNamePopup;
        return;
    }
    if (m_undo.dirty()) m_scenePopup = kAskPopup;
    else sceneRun();
}

// The asked action, after Save or Don't Save (or with nothing unsaved).
void EditorModule::sceneRun() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    std::string why, where;
    bool ok = false;
    if (m_sceneAction == "open") ok = m_sceneTarget.empty() ? scripts->closeScene(&why) : scripts->openScene(m_sceneTarget, &why);
    else if (m_sceneAction == "new") ok = scripts->newScene(m_sceneTarget, &why);
    else if (m_sceneAction == "saveas") ok = scripts->saveSceneAs(m_sceneTarget, &where, &why);
    if (!ok) {
        m_sceneNewTab = false;
        m_status = "Scene " + m_sceneTarget + ": " + why;
        m_statusUntil = float(gui::time()) + 8.0f;
        return;
    }
    if (m_sceneAction == "saveas") {
        pathsSceneSavedAs(m_sceneTarget); // its paths go along, as its placed things do (G781)
        m_undo.markSaved();
        m_sceneRenamed = scripts->openSceneName() != m_sceneSeen;
        m_status = "Saved the scene as scenes/" + m_sceneTarget + ".scene.json";
    } else {
        sceneChangedUnderUs(); // the things the undo steps name are gone
        std::string e;
        // editor_placed.json names the open scene, so the editor reopens it next time. Only that: after Don't Save the
        // unsaved edits must stay out of the file (Scenes 3: a script tile's change was written at the tab switch).
        if (!scripts->rememberOpenScene(&e))
            log::get("Editor")->warn("scene {}: the open scene not remembered: {}", m_sceneTarget, e);
        if (m_sceneAction == "new") {
            m_status = "New scene " + m_sceneTarget + ": empty. + Add or drag models in, then Save (Ctrl+S).";
        } else {
            m_status = m_sceneTarget.empty() ? std::string("Back in the game's own world: what scripts build, and what you placed with no scene open")
                                             : "Opened the scene " + m_sceneTarget;
        }
    }
    m_statusUntil = float(gui::time()) + 6.0f;
    // The game's start (game.json "startScene") changes only by File > Start the Game Here: a scene opened, made or saved
    // as here is for working in, and the game keeps starting where it did (usability check 19 Dec: Save Scene As on a
    // scratch copy had made the scratch scene the game's start).
    m_sceneKeepStart = false;
    log::get("Editor")->info("scene {}: {}", m_sceneAction, m_sceneTarget);
}

void EditorModule::sceneChangedUnderUs() {
    m_undo.clear();
    m_hasSelection = false;
    m_inspectGroup.clear();
}

void EditorModule::sceneMenuItems() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    gui::beginDisabled(!scripts);
    const std::string open = scripts ? scripts->openSceneName() : std::string();
    if (ui::menuItem(tb::FilePlus, "New Scene...", nullptr, false,
                     "Start an empty scene: a level of its own in the game's scenes/ folder. What scripts place stays in every scene."))
        sceneRequest("new", "");
    const std::vector<std::string> scenes = scripts ? scripts->projectScenes() : std::vector<std::string>{};
    if (ui::beginMenu(tb::FolderOpen, "Open Scene", "Open another of the game's scenes (scenes/<name>.scene.json). Asks first when this one has unsaved changes.")) {
        // The way back to the world the game builds by itself (usability check 19 Dec: KD's script-built level had no entry).
        if (ui::menuItem(tb::World, "The Game's Own World (no scene file)", nullptr, open.empty(),
                         "What the game's scripts build, with what you placed while no scene was open (kept in scripts/editor_placed.json).") &&
            !open.empty())
            sceneRequest("open", "");
        gui::separator();
        gameLevelsItems(); // the levels scripts build (KD's site, yard, town 1): open, play from here, built by
        if (scenes.empty()) gui::textDisabled("No scenes yet. File > Save Scene As makes the first.");
        for (const std::string& s : scenes)
            if (ui::menuItem(tb::Map, s.c_str(), nullptr, s == open, s == open ? "The scene open now." : "Open this scene: its things replace the ones placed now.") && s != open)
                sceneRequest("open", s);
        gui::endMenu();
    }
    sceneTabsRecall();
    if (ui::beginMenu(tb::History, "Open Recent Scene", "The scenes you opened last, newest first.")) {
        if (m_recentScenes.empty()) gui::textDisabled("None yet.");
        for (const std::string& s : m_recentScenes)
            if (ui::menuItem(tb::Map, s.c_str(), nullptr, s == open, s == open ? "The scene open now." : "Open this scene in the current tab.") && s != open)
                openSceneIn(s, false);
        gui::endMenu();
    }
    gui::beginDisabled(open.empty());
    if (ui::menuItem(tb::DeviceFloppy, "Save Scene", nullptr, false,
                     "Write only the open scene's things to its file in scenes/. File > Save (Ctrl+S) saves it too, with everything else."))
        save();
    gui::endDisabled();
    if (ui::menuItem(tb::FileExport, "Save Scene As...", nullptr, false,
                     "Save what is placed now as a scene under a new name in scenes/. That scene is the open one from then on."))
        sceneRequest("saveas", "");
    // G899: a script's whole level content (its models and static boxes) into the scene, to edit it there.
    if (ui::beginMenu(tb::FileImport, "Move Script Content into Scene",
                      "A script's models and static boxes become the scene's own things: delete, move and swap them like anything placed "
                      "here (the script's own are kept unseen, so it still works). What a script moves or animates stays with it.")) {
        std::vector<std::pair<std::string, size_t>> files = scripts ? scripts->scriptsWithContent() : std::vector<std::pair<std::string, size_t>>{};
        // The scripts that made breakables too (G906: a shed's furniture, the meteor house), counted with the rest.
        for (const auto& [file, n] : breakableScripts()) {
            const auto at = std::find_if(files.begin(), files.end(), [&f = file](const auto& e) { return e.first == f; });
            if (at != files.end()) at->second += n;
            else files.emplace_back(file, n);
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) gui::textDisabled("No script has placed models, static boxes, lights or breakables.");
        for (const auto& [file, count] : files) {
            const std::string label = file + " (" + std::to_string(count) + ")";
            if (ui::menuItem(tb::FileCode, label.c_str(), nullptr, false,
                             ("Move what " + file + " placed into the " + (open.empty() ? std::string("editor's placed things") : "scene " + open) +
                              ". One undo step; Save (Ctrl+S) keeps it.").c_str())) {
                std::string msg;
                moveScriptIntoScene(file, &msg);
                m_status = msg;
                m_statusUntil = float(gui::time()) + 12.0f;
            }
        }
        gui::endMenu();
    }
    if (!open.empty()) {
        const std::string start = scripts ? currentProjectManifest(scripts->projectFolder()).startScene : std::string();
        if (ui::menuItem(tb::PlayerPlay, "Start the Game Here", nullptr, start == open,
                         "The game opens in this scene when it starts (game.json \"startScene\"). Scripts move between scenes with scene.switch(name).") &&
            start != open) {
            std::string why;
            if (projects::setManifestText(scripts->projectFolder(), "startScene", open, &why)) m_status = "The game starts in the scene " + open + " now.";
            else m_status = why;
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    }
    gui::endDisabled();
}

// The scene's name in the menu bar, with * while it has unsaved changes; a click lists the scenes.
void EditorModule::sceneBadge() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || scripts->openSceneName().empty()) return;
    const std::string label = scripts->openSceneName() + (m_undo.dirty() ? " *" : "");
    gui::sameLine();
    if (ui::button(tb::Map, (label + "##openScene").c_str(), m_undo.dirty() ? "The open scene, with unsaved changes (*): Save (Ctrl+S) writes them. Click to open another scene."
                                                                             : "The open scene. Click to open another, or to make a new one."))
        gui::openPopup("sceneList");
    if (gui::beginPopup("sceneList")) {
        sceneMenuItems();
        gui::endPopup();
    }
}

// The scene's popups and the window's title; once a frame, outside the menus.
void EditorModule::scenePopups() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    // A script that switches while the editor is open on unsaved changes: the same question as File > Open Scene.
    if (!scripts->sceneSwitchAsk)
        scripts->sceneSwitchAsk = [this](const std::string& name) {
            if (!m_open || m_gameInput || !m_undo.dirty()) return false;
            sceneRequest("open", name);
            return true;
        };
    // A scene switched by a script (scene.switch) or by the editor itself: the undo steps name things that are gone.
    // During Play with unsaved changes the scene from before is kept aside and comes back, so its undo steps stay (R30).
    if (scripts->openSceneName() != m_sceneSeen && !scripts->sceneKeptAside()) {
        // From the game's own world too (no scene name): its undo steps and the * stayed, and a Save then wrote its things
        // into the other scene's file (review R30). Save Scene As only gives the same things a new name.
        if (!std::exchange(m_sceneRenamed, false)) sceneChangedUnderUs();
        // The tabs follow: the new scene takes the old one's tab, or a tab of its own when asked (Open in new tab, +).
        sceneTabsRecall();
        const std::string now = scripts->openSceneName();
        if (!now.empty()) {
            if (std::find(m_sceneTabs.begin(), m_sceneTabs.end(), now) == m_sceneTabs.end()) {
                const auto was = std::find(m_sceneTabs.begin(), m_sceneTabs.end(), m_sceneSeen);
                if (!m_sceneNewTab && was != m_sceneTabs.end()) *was = now;
                else m_sceneTabs.push_back(now);
            }
            std::erase(m_recentScenes, now);
            m_recentScenes.insert(m_recentScenes.begin(), now);
            if (m_recentScenes.size() > 8) m_recentScenes.resize(8);
            sceneTabsRemember();
        }
        m_sceneNewTab = false;
        m_sceneSeen = now;
    }
    // The window's title: the game, the scene, and * for unsaved changes.
    {
        if (m_gameTitle.empty()) m_gameTitle = currentProjectManifest(scripts->projectFolder()).title;
        std::string title = m_gameTitle;
        if (!m_sceneSeen.empty()) title += " - " + m_sceneSeen + (m_undo.dirty() ? " *" : "");
        if (title != m_titleShown) {
            m_titleShown = title;
            m_app->window().setTitle(title);
        }
    }
    if (!m_scenePopup.empty()) {
        gui::openPopup(m_scenePopup.c_str());
        m_scenePopup.clear();
    }
    const float fs = gui::fontSize();
    if (gui::beginPopupModal(kAskPopup, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::text("Save changes to %s?", scripts->openSceneName().empty() ? "the scene" : scripts->openSceneName().c_str());
        gui::textDisabled("They are lost if you don't save them.");
        ui::gap();
        if (ui::button(tb::DeviceFloppy, "Save", "Save the changes, then open the other scene.")) {
            std::string msg;
            if (save(&msg)) {
                gui::closeCurrentPopup();
                sceneRun();
            } else {
                m_sceneProblem = msg;
            }
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Don't Save", "Leave the changes out and open the other scene. The scene's file stays as it was last saved.")) {
            gui::closeCurrentPopup();
            // The changes are taken back first: a script's model or box edited here is kept for every scene, so left in
            // place it would come along into the next one and go out with its next Save.
            if (!m_undo.revertToSaved())
                log::get("Editor")->warn("scene {}: Don't Save could not take every change back (the undo history is shorter); the files keep the last save",
                                         scripts->openSceneName());
            sceneRun();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Stay in this scene with its changes.")) {
            m_sceneNewTab = false;
            gui::closeCurrentPopup();
        }
        if (!m_sceneProblem.empty()) ui::message(ui::Colour::Bad, m_sceneProblem.c_str());
        gui::endPopup();
    }
    // Row 3 (tester: a tiny window whose path line appeared only after typing and pushed Save down under the click):
    // a fixed width, the folder and the open scene shown from the start, and every line always there, so the buttons
    // never move while you type.
    gui::setNextWindowSize(glm::vec2(fs * 30.0f, 0.0f));
    if (gui::beginPopupModal(kNamePopup, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::text(m_sceneAction == "new" ? "New scene" : "Save the scene as");
        const std::string openNow = scripts->openSceneName();
        gui::textDisabled("Open now: %s", openNow.empty() ? "no scene file (the editor's placed things)" : (openNow + ".scene.json").c_str());
        gui::pushTextWrapPos(0.0f); // a long folder wraps at the window's edge, not past it (shadow desktop 19 Dec)
        gui::textDisabled("Saved in: %s", scripts->sceneFileOf("x").parent_path().string().c_str());
        gui::popTextWrapPos();
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        gui::setNextItemWidth(-1.0f);
        const bool enter = gui::inputTextWithHint("##sceneNameText", "level_2", m_sceneName, sizeof m_sceneName, gui::InputTextFlags::EnterReturnsTrue);
        ui::tip("Letters, digits, _ and -. It is saved as scenes/<name>.scene.json in the game's folder.");
        const std::string name = projects::folderNameOf(m_sceneName);
        gui::textDisabled("File: %s", name.empty() ? "type a name" : ("scenes/" + name + ".scene.json").c_str());
        if (!m_sceneProblem.empty()) ui::message(ui::Colour::Bad, m_sceneProblem.c_str());
        else gui::textUnformatted(" "); // the problem's line, kept so the buttons stay put
        gui::beginDisabled(name.empty());
        if ((ui::button(tb::Check, m_sceneAction == "new" ? "Make" : "Save", "Use this name.") || enter) && !name.empty()) {
            std::error_code ec;
            if (std::filesystem::exists(scripts->sceneFileOf(name), ec)) m_sceneProblem = "scenes/" + name + ".scene.json is already there. Pick another name.";
            else {
                m_sceneTarget = name;
                gui::closeCurrentPopup();
                if (m_sceneAction == "new" && m_undo.dirty()) m_scenePopup = kAskPopup; // then asks about this scene's changes
                else sceneRun();
            }
        }
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Close without a new scene.")) {
            m_sceneNewTab = false;
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    }
}

// ---------------------------------------------------------------- scene tabs (Kees 19 Dec 16:21 NL)

std::string EditorModule::sceneViewTitle() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string open = scripts ? scripts->openSceneName() : std::string();
    // The open scene in brackets on the panel's tab, * while it has unsaved changes; "no scene file" when the game builds
    // its world from scripts alone (File > Save Scene As makes one). The ### id stays, so the panel keeps its place.
    const std::string what = open.empty() ? std::string("no scene file") : open + (m_undo.dirty() ? " *" : "");
    return std::string(ui::utf8(tb::Movie).s) + "  Scene view [" + what + "]###SceneView";
}

std::string EditorModule::projectSceneOf(const std::string& path) const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || scripts->projectFolder().empty()) return {};
    const std::string file = std::filesystem::path(path).filename().string();
    constexpr std::string_view kEnd = ".scene.json";
    if (file.size() <= kEnd.size() || !file.ends_with(kEnd)) return {};
    std::string name = file.substr(0, file.size() - kEnd.size());
    std::error_code ec;
    if (!std::filesystem::equivalent(scripts->sceneFileOf(name), path, ec)) return {}; // a scene file elsewhere (a prefab's, a test's)
    return name;
}

void EditorModule::openSceneIn(const std::string& scene, bool newTab) {
    if (scene.empty()) return;
    m_sceneNewTab = newTab;
    sceneRequest("open", scene);
}

void EditorModule::sceneTabsRecall() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string game = scripts ? scripts->projectFolder() : std::string();
    if (game == m_sceneTabsGame) return;
    m_sceneTabsGame = game;
    m_sceneTabs.clear();
    m_recentScenes.clear();
    if (game.empty()) return;
    std::ifstream in(std::filesystem::path(game) / ".khy" / "scene_tabs.json");
    if (!in) return;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object()) return;
    const std::vector<std::string> have = scripts->projectScenes();
    auto known = [&](const nlohmann::json& v) { return v.is_string() && std::find(have.begin(), have.end(), v.get<std::string>()) != have.end(); };
    for (const auto& v : j.value("tabs", nlohmann::json::array()))
        if (known(v)) m_sceneTabs.push_back(v.get<std::string>());
    for (const auto& v : j.value("recent", nlohmann::json::array()))
        if (known(v)) m_recentScenes.push_back(v.get<std::string>());
}

void EditorModule::sceneTabsRemember() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || scripts->projectFolder().empty()) return;
    const std::filesystem::path dir = std::filesystem::path(scripts->projectFolder()) / ".khy";
    std::error_code ec;
    isolation::makeFolders(dir, ec);
    isolation::ofstream out(dir / "scene_tabs.json", std::ios::binary | std::ios::trunc); // the editor's own note in the game's scratch folder
    if (!out) return;
    out << nlohmann::json{ { "tabs", m_sceneTabs }, { "recent", m_recentScenes } }.dump(2) << "\n";
}

void EditorModule::sceneTabs() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    sceneTabsRecall();
    const std::string open = scripts->openSceneName();
    const std::vector<std::string> scenes = scripts->projectScenes();
    // A tab whose scene file went away (renamed or deleted outside) goes too.
    const size_t before = m_sceneTabs.size();
    std::erase_if(m_sceneTabs, [&](const std::string& t) { return t != open && std::find(scenes.begin(), scenes.end(), t) == scenes.end(); });
    if (m_sceneTabs.size() != before) sceneTabsRemember();
    if (m_sceneTabs.empty()) return; // no scene open: nothing to show tabs for (the panel's title says "no scene file")
    const float fs = gui::fontSize();
    const uint32_t fill = gui::colorU32(gui::StyleColor::WindowBg); // the panels' grey, as the toolbar strip under it
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.3f, 2.0f));
    gui::pushStyleColor(gui::StyleColor::WindowBg, fill);
    gui::pushStyleColor(gui::StyleColor::ChildBg, fill);
    if (gui::beginChild("##sceneTabs", glm::vec2(0.0f, gui::frameHeight() + 4.0f), gui::ChildFlags::AlwaysUseWindowPadding,
                        gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse)) {
        if (gui::beginTabBar("##scenes", gui::TabBarFlags::FittingPolicyScroll | gui::TabBarFlags::NoTooltip)) {
            std::string pick, close;
            for (const std::string& name : m_sceneTabs) {
                const bool here = name == open;
                bool keep = true;
                const std::string label = std::string(ui::utf8(tb::Map).s) + "  " + name + (here && m_undo.dirty() ? " *" : "") + "###scene_" + name;
                // The open scene's tab is the selected one, always: another tab is a scene one click away, not open yet.
                const int flags = here ? gui::TabItemFlags::SetSelected : 0;
                if (gui::beginTabItem(label.c_str(), m_sceneTabs.size() > 1 ? &keep : nullptr, flags)) gui::endTabItem();
                if (gui::isItemClicked() && !here) pick = name;
                ui::tip(here ? (m_undo.dirty() ? "The scene open now, with unsaved changes (*): Ctrl+S saves them." : "The scene open now.")
                             : "Click to open this scene (asks to save the open one's changes first). Its x closes the tab.");
                if (!keep) close = name;
            }
            if (gui::tabItemButton("+##sceneTabAdd", gui::TabItemFlags::Trailing | gui::TabItemFlags::NoTooltip)) gui::openPopup("##sceneTabAdd");
            ui::tip("Open another of the game's scenes in a new tab, or make a new scene.");
            if (gui::beginPopup("##sceneTabAdd")) {
                bool any = false;
                for (const std::string& sc : scenes)
                    if (std::find(m_sceneTabs.begin(), m_sceneTabs.end(), sc) == m_sceneTabs.end()) {
                        any = true;
                        if (ui::menuItem(tb::Map, sc.c_str(), nullptr, false, "Open this scene in a new tab.")) openSceneIn(sc, true);
                    }
                if (!any) gui::textDisabled("Every scene of the game has a tab.");
                gui::separator();
                if (ui::menuItem(tb::FilePlus, "New Scene...", nullptr, false, "An empty scene of its own, in a new tab.")) {
                    m_sceneNewTab = true;
                    sceneRequest("new", "");
                }
                gui::endPopup();
            }
            gui::endTabBar();
            if (!close.empty()) {
                const auto at = std::find(m_sceneTabs.begin(), m_sceneTabs.end(), close);
                const size_t i = size_t(at - m_sceneTabs.begin());
                m_sceneTabs.erase(at);
                // Closing the open scene's tab opens its neighbour (asking about unsaved changes first).
                if (close == open && !m_sceneTabs.empty()) pick = m_sceneTabs[std::min(i, m_sceneTabs.size() - 1)];
                sceneTabsRemember();
            }
            if (!pick.empty()) openSceneIn(pick, false);
        }
    }
    gui::endChild();
    gui::popStyleColor(2);
    gui::popStyleVar();
}

// ---------------------------------------------------------------- G899: Move into Scene

std::string EditorModule::sceneBoxPrefab(float friction, float bounce, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || scripts->projectFolder().empty()) {
        if (why) *why = "open a project first (File > Open Project): the scene's boxes are a prefab in its folder";
        return {};
    }
    // Friction and bounce in hundredths: the defaults keep the plain name (boxes moved in before friction was carried).
    const prefab::BodyInfo defaults;
    const long f = std::lround(std::clamp(friction, 0.0f, 10.0f) * 100.0f), b = std::lround(std::clamp(bounce, 0.0f, 1.0f) * 100.0f);
    const bool plain = f == std::lround(defaults.friction * 100.0f) && b == std::lround(defaults.bounce * 100.0f);
    const std::string kName = plain ? std::string("scene_box") : "scene_box_f" + std::to_string(f) + "_b" + std::to_string(b);
    prefab::Library& lib = scripts->prefabs();
    lib.refresh();
    if (lib.get(kName)) return "prefab:" + kName;
    prefab::Prefab p;
    p.name = kName;
    if (!plain) { // a prefab keeps its body's friction and bounce only with a body (a static one: it stands still as the collider alone does)
        p.body.motion = prefab::Motion::Static;
        p.body.friction = float(f) / 100.0f;
        p.body.bounce = float(b) / 100.0f;
    }
    p.shape.kind = "cube";
    p.shape.size = glm::vec3(1.0f);
    p.shape.hasColour = true;
    p.shape.colour = glm::vec3(1.0f); // white: each copy's tint is its colour
    p.model = std::string("assets/shapes/") + kName + ".obj";
    p.collider.on = true; // a collider alone: a static body (a road, a pavement, an invisible wall)
    p.collider.shape = prefab::ColliderShape::Box;
    p.collider.autoFit = true;
    p.collider.halfSize = glm::vec3(0.5f);
    p.collider.center = glm::vec3(0.0f, 0.5f, 0.0f);
    p.about = "The boxes a script made (physics.box), moved into the scene with Move into Scene: a white 1 m cube with a collider, "
              "its origin the middle of its bottom. Each copy is sized by its scale and coloured by its tint; a hidden copy is an "
              "invisible wall that still collides.";
    p.id = Uuid::make().str();
    std::string err;
    if (!scripts->writeShapeModel(p, &err) || !lib.save(p, &err)) {
        if (why) *why = err;
        return {};
    }
    if (!assetids::write(lib.fileOf(kName), Uuid::parse(p.id).value_or(Uuid{}))) log::get(name())->warn("could not write the id file beside {}", kName);
    lib.refresh();
    ++m_projectFilesSerial;
    return "prefab:" + kName;
}

std::string EditorModule::sceneLightPrefab(const Light& light, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || scripts->projectFolder().empty()) {
        if (why) *why = "open a project first (File > Open Project): the scene's lights are prefabs in its folder";
        return {};
    }
    // One prefab per look: colour as hex, strength in hundredths, reach in tenths of a metre.
    auto byte = [](float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char colour[8];
    std::snprintf(colour, sizeof colour, "%02x%02x%02x", byte(light.color.r), byte(light.color.g), byte(light.color.b));
    const long strength = std::lround(std::max(0.0f, light.intensity) * 100.0f), reach = std::lround(std::max(0.1f, light.range) * 10.0f);
    // G837: a spot's cone and aim in whole degrees: the prefab's name and its part's numbers alike.
    const glm::vec3 aim = light.isSpot() ? glm::round(prefab::rotationForTravels(light.direction)) : glm::vec3(0.0f);
    const float inner = std::round(light.spotInner), outer = std::max(1.0f, std::round(light.spotOuter));
    const std::string spotName = light.isSpot() ? "_s" + std::to_string(int(inner)) + "-" + std::to_string(int(outer)) + "_p" +
                                                      std::to_string(int(aim.x)) + "_y" + std::to_string(int(aim.y))
                                                : std::string();
    const std::string kName = std::string("scene_light_") + colour + "_i" + std::to_string(strength) + "_r" + std::to_string(reach) +
                              (light.inverseSquare ? "_sq" : "") + (light.castsShadows ? "_sh" : "") + spotName;
    prefab::Library& lib = scripts->prefabs();
    lib.refresh();
    if (lib.get(kName)) return "prefab:" + kName;
    prefab::Prefab p;
    p.name = kName;
    p.shape.kind = shapes::name(shapes::Kind::Marker);
    p.shape.size = shapes::defaultSize(shapes::Kind::Marker);
    p.model = "assets/shapes/marker.obj";
    prefab::Part part;
    part.name = "light";
    part.kind = prefab::PartKind::Light;
    part.color = light.color;
    part.intensity = float(strength) / 100.0f;
    part.range = float(reach) / 10.0f;
    part.shadows = light.castsShadows;
    part.inverseSquare = light.inverseSquare;
    if (light.isSpot()) { // G837: the part shines down its -y, turned to where the light pointed
        part.spotInner = inner;
        part.spotOuter = outer;
        part.rotationDegrees = aim;
    }
    p.parts.push_back(part);
    p.about = "A light a script placed (light.point), moved into the scene with Move into Scene: the diamond marks it in the editor, "
              "the game shows only the light. Every copy of this prefab shines the same; change one copy's look by making it a "
              "prefab of its own, or edit the \"light\" part to change them all.";
    p.id = Uuid::make().str();
    std::string err;
    if (!scripts->writeShapeModel(p, &err) || !lib.save(p, &err)) {
        if (why) *why = err;
        return {};
    }
    if (!assetids::write(lib.fileOf(kName), Uuid::parse(p.id).value_or(Uuid{}))) log::get(name())->warn("could not write the id file beside {}", kName);
    lib.refresh();
    ++m_projectFilesSerial;
    return "prefab:" + kName;
}

size_t EditorModule::moveIntoScene(const std::vector<Item>& items, std::string* note) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto say = [note](const std::string& m) {
        if (note) *note = m;
        return size_t(0);
    };
    if (!scripts || !models) return say("Move into Scene needs the game's scripts and models running.");
    // What stays with its maker, and why: counted for the note.
    std::map<std::string, size_t> left;
    // One copy to make: its key, asset and place, and what it stands for (a script model's bake key, a body's key).
    struct Copy {
        std::string asset, group;
        PlacedOverride at;
        std::string baked, body, light;       // the script model's bake key, the static box's body key, or the light's bake key
        ModelModule::InstanceId from = 0;     // the script model (its texture and name go to the copy)
    };
    std::vector<Copy> copies;
    // Breakables (G906: a town's houses): each written as a wreck file the scene puts back, the original deleted by key.
    struct Wreck {
        uint32_t id = 0;
        std::string key, label;
    };
    std::vector<Wreck> wrecks;
    std::unordered_set<uint32_t> seenModels, seenBodies, seenLights, seenBreakables;
    std::map<std::string, std::string> boxAssets; // "friction,bounce" (hundredths) -> its prefab ("" when it could not be made)
    std::map<std::string, std::string> boxWhys;
#if KHY_ENABLE_JOLT
    std::unordered_map<uint32_t, RigidWorld::BodyBox> boxes;
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
        std::vector<RigidWorld::BodyBox> all;
        rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), all);
        for (const RigidWorld::BodyBox& b : all) boxes[b.id] = b;
    }
#endif
    for (const Item& it : items) {
        if (it.kind == Item::Kind::Model) {
            if (!seenModels.insert(it.id).second) continue;
            const std::string key = scripts->placedKey(it.id);
            if (key.empty()) { ++left["made by the game's C++"]; continue; }
            if (scripts->isEditorKey(key)) continue; // the scene's already
            const std::string bakeKey = scripts->bakeKeyOf(it.id);
            const std::string asset = scripts->assetOf(it.id);
            if (scripts->modelBakedAway(it.id)) continue;
            if (bakeKey.empty()) { ++left["placed by a generator or a prefab"]; continue; }
            if (scripts->prefabOf(it.id)) { ++left["placed by a generator or a prefab"]; continue; }
            if (scripts->modelDriven(it.id) || !scripts->placedParent(key).empty()) { ++left["moved, shown or animated by its script"]; continue; }
            if (!models->instanceVisible(it.id)) { ++left["hidden"]; continue; }
            const glm::mat4 m = models->transform(it.id);
            if (asset.empty()) { ++left["its file is not in the game's folder or a pack"]; continue; }
            Copy c;
            c.asset = asset;
            c.at = decomposePlacement(m);
            c.at.tint = models->instanceTint(it.id);
            c.at.visible = true;
            c.group = models->group(it.id);
            c.baked = bakeKey;
            c.from = it.id;
            copies.push_back(std::move(c));
        } else if (it.kind == Item::Kind::Body) {
            if (!seenBodies.insert(it.id).second) continue;
#if KHY_ENABLE_JOLT
            ScriptModule::ScriptBodyInfo info;
            const auto box = boxes.find(it.id);
            if (!scripts->scriptBody(it.id, info)) { ++left["made by the game's C++"]; continue; }
            if (box == boxes.end() || box->second.motion != RigidWorld::Motion::Static || scripts->bodyTakenOut(it.id)) { ++left["not standing still"]; continue; }
            if (scripts->bodyBreakable(it.id)) { ++left["breakable pieces (pick the breakable's own row to move it)"]; continue; }
            if (!info.box) { ++left["a sphere, capsule or wedge"]; continue; }
            if (info.look == script_net::BodySpawn::Glass) { ++left["glass"]; continue; }
            auto* rbm = m_app->getModule<RigidBodyModule>();
            if (rbm && rbm->world().surface(it.id).layers != 1u) { ++left["on a collision layer of its own"]; continue; }
            Copy c;
            if (!boxCopyPlacement(box->second.center, box->second.halfExtents, box->second.rotation, c.at)) { ++left["tilted"]; continue; }
            // its friction and bounce go with it (an icy ramp stays icy): one prefab per pair
            const RigidWorld::Surface feel = rbm ? rbm->world().surface(it.id) : RigidWorld::Surface{};
            const std::string feelKey = std::to_string(std::lround(feel.friction * 100.0f)) + "," + std::to_string(std::lround(feel.restitution * 100.0f));
            if (!boxAssets.count(feelKey)) boxAssets[feelKey] = sceneBoxPrefab(feel.friction, feel.restitution, &boxWhys[feelKey]);
            if (boxAssets[feelKey].empty()) { ++left["no scene box prefab (" + boxWhys[feelKey] + ")"]; continue; }
            c.asset = boxAssets[feelKey];
            c.at.tint = info.color;
            c.body = scripts->bodyKey(it.id);
            // an invisible wall stays one, and still collides; so does a box hidden in the editor
            c.at.visible = info.look != script_net::BodySpawn::Hidden && !scripts->bodyHidden(c.body);
            c.group = std::filesystem::path(info.source).filename().string() + " boxes";
            copies.push_back(std::move(c));
#else
            ++left["physics is off in this build"];
#endif
        } else if (it.kind == Item::Kind::Soft) {
#if KHY_ENABLE_JOLT
            const uint32_t object = breakableObject(it.id);
            ScriptBreakables* sb = scripts->rigidBreakables();
            if (!object || !sb) { ++left["soft bodies and melting things"]; continue; }
            if (!seenBreakables.insert(object).second) continue;
            if (sb->bakedFrom(object).rfind("scenes/parts/", 0) == 0 || sb->sourceOf(object) == "scene") continue; // the scene's already
            const std::string key = sb->keyOf(object);
            if (key.empty()) { ++left["breakables with no saved key"]; continue; }
            if (scripts->bodyHidden(key)) { ++left["hidden"]; continue; }
            wrecks.push_back({ object, key, it.label });
#else
            ++left["physics is off in this build"];
#endif
        } else if (it.kind == Item::Kind::Light) {
            if (!seenLights.insert(it.id).second) continue;
            const int slot = int(it.id);
            const std::string bakeKey = scripts->lightBakeKey(slot);
            if (bakeKey.empty()) { ++left["lights the game's C++ or a prefab made"]; continue; }
            if (scripts->lightBakedAway(slot)) continue;
            if (scripts->lightDriven(slot)) { ++left["lights their script moves or changes"]; continue; }
            const Light& light = m_app->lighting().at(slot);
            if (light.isDirectional) continue;
            if (!light.enabled) { ++left["lights switched off"]; continue; }
            std::string why;
            Copy c;
            c.asset = sceneLightPrefab(light, &why);
            if (c.asset.empty()) { ++left["no scene light prefab (" + why + ")"]; continue; }
            c.at.position = light.position;
            c.at.visible = true;
            const std::string key = scripts->lightKey(slot); // "town1.lua light#3"
            c.group = key.substr(0, key.find(' ')) + " lights";
            c.light = bakeKey;
            copies.push_back(std::move(c));
        }
    }
    if (copies.empty() && wrecks.empty()) {
        std::string why;
        for (const auto& [what, n] : left) why += (why.empty() ? "" : ", ") + std::to_string(n) + " " + what;
        return say(why.empty() ? "Nothing to move: pick models, static boxes, lights or breakables a script made (or use File > Move Script Content into Scene)."
                               : "Nothing moved: " + why + ".");
    }
    // The breakables: each as it lies now into scenes/parts/<its key>.json, put back from there (the scene's own from now
    // on), the script's original deleted by its key. Undo takes the scene's away and brings the original back.
    struct MadeWreck {
        std::string file, key;
    };
    auto wrecked = std::make_shared<std::vector<MadeWreck>>();
    const std::unordered_set<uint32_t> awakeBefore = awakeNow(m_app);
    const size_t bodiesBefore = bodiesNow(m_app);
#if KHY_ENABLE_JOLT
    if (ScriptBreakables* sb = scripts->rigidBreakables())
        for (const Wreck& w : wrecks) {
            std::string name;
            for (const char ch : w.key) name += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
            const std::string file = "scenes/parts/" + name + ".json";
            std::string why;
            if (saveWreckFile(*sb, { w.id }, (std::filesystem::path(scripts->projectFolder()) / file).string(), &why) == 0) {
                ++left["breakables not written (" + why + ")"];
                continue;
            }
            scripts->setBodyRemoved(w.key, true);
            const std::vector<uint32_t> put = scripts->addSceneWreck(file, w.key, &why);
            if (put.empty()) {
                scripts->setBodyRemoved(w.key, false);
                ++left["breakables not put back (" + why + ")"];
                continue;
            }
            // Its deleted and moved pieces are in the file as they lie; its hidden ones stay hidden on the copy (G943).
            if (put.size() == 1) scripts->carryHiddenPieces(w.key, sb->keyOf(put.front()));
            wrecked->push_back({ file, w.key });
        }
#endif
    // The copies, made one by one so each gets a key of its own; what they stand for is baked away.
    struct Made {
        std::string key, asset, group, baked, body;
        PlacedOverride at;
        std::string label; // the script model's name (models.name or one given in the tree)
        std::string light; // a script light's bake key
        ModelModule::InstanceId from = 0; // the script model: its look goes to the copy again on redo
    };
    auto made = std::make_shared<std::vector<Made>>();
    size_t boxesMoved = 0, modelsMoved = 0, lightsMoved = 0;
    for (const Copy& c : copies) {
        Made m{ scripts->newEditorKey(), c.asset, c.group, c.baked, c.body, c.at, c.from ? models->name(c.from) : std::string(), c.light, c.from }; // one key each
        if (!m.group.empty()) scripts->setPlacedGroup(m.key, m.group);
        if (!m.label.empty()) scripts->setPlacedName(m.key, m.label);
        if (c.from) scripts->giveSurfaceTo(c.from, m.key);
        std::string why;
        if (!scripts->addEditorModel(m.key, m.asset, m.at, &why)) {
            scripts->setPlacedGroup(m.key, "");
            scripts->setPlacedName(m.key, "");
            ++left["not placed (" + why + ")"];
            continue;
        }
        (!c.body.empty() ? boxesMoved : !c.light.empty() ? lightsMoved : modelsMoved) += 1;
        made->push_back(std::move(m));
    }
    if (made->empty() && wrecked->empty()) {
        std::string why;
        for (const auto& [what, n] : left) why += (why.empty() ? "" : ", ") + std::to_string(n) + " " + what;
        return say("Nothing moved: " + why + ".");
    }
    // What they stand for goes all at once (one pass over the script's models and the physics, not one per copy).
    auto bakedKeys = std::make_shared<std::set<std::string>>();
    auto bodyKeys = std::make_shared<std::vector<std::string>>();
    auto lightKeys = std::make_shared<std::set<std::string>>();
    for (const Made& m : *made) {
        if (!m.baked.empty()) bakedKeys->insert(m.baked);
        if (!m.body.empty()) bodyKeys->push_back(m.body);
        if (!m.light.empty()) lightKeys->insert(m.light);
    }
    scripts->setModelsBaked(*bakedKeys, true);
    scripts->setBodiesRemoved(*bodyKeys, true);
    scripts->setLightsBaked(*lightKeys, true);
    const size_t rested = restAgain(m_app, awakeBefore);
    m_hasSelection = false;
    m_alsoPicked.clear();
    m_frameItemsValid = false;
    auto undo = [this, made, bakedKeys, bodyKeys, lightKeys, wrecked, bodiesBefore] {
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return;
        const std::unordered_set<uint32_t> before = awakeNow(m_app);
        for (const Made& m : *made) {
            s->removeEditorModel(m.key);
            s->setPlacedName(m.key, "");
        }
        for (const MadeWreck& w : *wrecked) {
            s->removeSceneWreck(w.file);
            s->setBodyRemoved(w.key, false);
        }
        s->setModelsBaked(*bakedKeys, false);
        s->setBodiesRemoved(*bodyKeys, false);
        s->setLightsBaked(*lightKeys, false);
        if (const size_t n = restAgain(m_app, before)) log::get(name())->info("move into scene undone: {} bodies it woke are at rest again", n);
        // Undone, the physics holds what it held before the move (a check for proof runs: KD on 23ff9c932 ended 24 over).
        if (const size_t now = bodiesNow(m_app); now != bodiesBefore)
            log::get(name())->warn("move into scene undone: {} bodies, {} before the move", now, bodiesBefore);
        m_hasSelection = false;
        m_frameItemsValid = false;
    };
    auto redo = [this, made, bakedKeys, bodyKeys, lightKeys, wrecked] {
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return;
        const std::unordered_set<uint32_t> before = awakeNow(m_app);
        for (const Made& m : *made) {
            if (!m.group.empty()) s->setPlacedGroup(m.key, m.group);
            if (!m.label.empty()) s->setPlacedName(m.key, m.label);
            if (m.from) s->giveSurfaceTo(m.from, m.key);
            s->addEditorModel(m.key, m.asset, m.at);
        }
        for (const MadeWreck& w : *wrecked) {
            s->setBodyRemoved(w.key, true);
            s->addSceneWreck(w.file, w.key);
        }
        s->setModelsBaked(*bakedKeys, true);
        s->setBodiesRemoved(*bodyKeys, true);
        s->setLightsBaked(*lightKeys, true);
        if (const size_t n = restAgain(m_app, before)) log::get(name())->info("move into scene again: {} bodies it woke are at rest again", n);
        m_hasSelection = false;
        m_frameItemsValid = false;
    };
    m_undo.push({ "Move " + std::to_string(made->size() + wrecked->size()) + " things into the scene", undo, redo });
    std::string msg = "Moved " + std::to_string(modelsMoved) + " model(s) and " + std::to_string(boxesMoved) + " box(es)" +
                      (lightsMoved ? ", plus " + std::to_string(lightsMoved) + " light(s)," : std::string()) +
                      (wrecked->empty() ? std::string() : ", plus " + std::to_string(wrecked->size()) + " breakable(s) (scenes/parts/)," ) + " into " +
                      (scripts->openSceneName().empty() ? std::string("the editor's placed things (File > Save Scene As puts them in a scene file)")
                                                        : "the scene " + scripts->openSceneName()) +
                      ": delete, move and swap them like anything placed here; Save (Ctrl+S) keeps it, Ctrl+Z takes it back.";
    std::string stays;
    for (const auto& [what, n] : left) stays += (stays.empty() ? "" : ", ") + std::to_string(n) + " " + what;
    if (!stays.empty()) msg += " Left with their maker: " + stays + ".";
    log::get(name())->info("move into scene: {}", msg);
    if (rested) log::get(name())->info("move into scene: {} bodies it woke are at rest again (the editor is paused)", rested);
    if (note) *note = msg;
    return made->size() + wrecked->size();
}

size_t EditorModule::moveScriptIntoScene(const std::string& file, std::string* note) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        if (note) *note = "Move into Scene needs the game's scripts running.";
        return 0;
    }
    const ScriptModule::ScriptContent c = scripts->scriptContent(file);
    std::vector<Item> items;
    items.reserve(c.models.size() + c.bodies.size() + c.lights.size());
    for (const ModelModule::InstanceId id : c.models) items.push_back({ Item::Kind::Model, uint32_t(id), {} });
    for (const uint32_t id : c.bodies) items.push_back({ Item::Kind::Body, id, {} });
    for (const int slot : c.lights) items.push_back({ Item::Kind::Light, uint32_t(slot), {} });
    for (const uint32_t row : breakableRowsOf(file)) items.push_back({ Item::Kind::Soft, row, {} }); // its houses too (G906)
    if (items.empty()) {
        if (note) *note = file + " has made no models, static boxes, lights or breakables that are still in the scene.";
        return 0;
    }
    return moveIntoScene(items, note);
}

} // namespace khy
