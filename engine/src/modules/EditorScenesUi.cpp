// The editor's scenes (Kees 2026-11-25: "save multiple scenes in a scenes folder and switch seamlessly"): File > New Scene,
// Open Scene, Save Scene, Save Scene As and Start the game here. A scene with unsaved changes asks "Save changes to
// <scene>?" (Save, Don't Save, Cancel) before another opens, and its name in the menu bar and the window's title gets a *
// while it has them, as in other editors. The scenes themselves: ScriptEditorScenes.cpp.
#include "khy/modules/EditorModule.h"

#include "../ProjectList.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/GameManifest.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/Window.h"
#include "khy/modules/ScriptModule.h"

#include <cstdio>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;

namespace {
constexpr const char* kAskPopup = "Save changes?##sceneAsk";
constexpr const char* kNamePopup = "Scene name##sceneName";
} // namespace

// Opening or making another scene: first asks about unsaved changes to the open one.
void EditorModule::sceneRequest(const std::string& action, const std::string& target, bool keepStart) {
    m_sceneKeepStart = keepStart;
    m_sceneAction = action;
    m_sceneTarget = target;
    m_sceneProblem.clear();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    if (action == "new" || action == "saveas") {
        m_sceneName[0] = 0;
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
    if (m_sceneAction == "open") ok = scripts->openScene(m_sceneTarget, &why);
    else if (m_sceneAction == "new") ok = scripts->newScene(m_sceneTarget, &why);
    else if (m_sceneAction == "saveas") ok = scripts->saveSceneAs(m_sceneTarget, &where, &why);
    if (!ok) {
        m_status = "Scene " + m_sceneTarget + ": " + why;
        m_statusUntil = float(gui::time()) + 8.0f;
        return;
    }
    if (m_sceneAction == "saveas") {
        m_undo.markSaved();
        m_status = "Saved the scene as scenes/" + m_sceneTarget + ".scene.json";
    } else {
        sceneChangedUnderUs(); // the things the undo steps name are gone
        std::string w, e;
        if (!scripts->savePlacedOverrides(&w, &e)) // editor_placed.json names the open scene: the editor reopens it next time
            log::get("Editor")->warn("scene {}: the open scene not remembered: {}", m_sceneTarget, e);
        if (m_sceneAction == "new") {
            m_status = "New scene " + m_sceneTarget + ": empty. + Add or drag models in, then Save (Ctrl+S).";
        } else {
            m_status = "Opened the scene " + m_sceneTarget;
        }
    }
    m_statusUntil = float(gui::time()) + 6.0f;
    // A game's first scene starts the game unless it already starts in one (not a scene to try a thing in).
    const bool keepStart = m_sceneKeepStart;
    m_sceneKeepStart = false;
    const std::filesystem::path project = scripts->projectFolder();
    if (!keepStart && currentProjectManifest(project.string()).startScene.empty()) {
        std::string w2;
        if (projects::setManifestText(project, "startScene", scripts->openSceneName(), &w2))
            log::get("Editor")->info("game.json startScene: {}", scripts->openSceneName());
    }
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
        if (scenes.empty()) gui::textDisabled("No scenes yet. File > Save Scene As makes the first.");
        for (const std::string& s : scenes)
            if (ui::menuItem(tb::Map, s.c_str(), nullptr, s == open, s == open ? "The scene open now." : "Open this scene: its things replace the ones placed now.") && s != open)
                sceneRequest("open", s);
        gui::endMenu();
    }
    gui::beginDisabled(open.empty());
    if (ui::menuItem(tb::DeviceFloppy, "Save Scene", "Ctrl+S", false, "Write the open scene's things to its file in scenes/ (Ctrl+S saves it with everything else)."))
        save();
    gui::endDisabled();
    if (ui::menuItem(tb::FileExport, "Save Scene As...", nullptr, false,
                     "Save what is placed now as a scene under a new name in scenes/. That scene is the open one from then on."))
        sceneRequest("saveas", "");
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
    // A scene switched by a script (scene.switch) or by the editor itself: the undo steps name things that are gone.
    if (scripts->openSceneName() != m_sceneSeen) {
        if (!m_sceneSeen.empty()) sceneChangedUnderUs();
        m_sceneSeen = scripts->openSceneName();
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
            sceneRun();
        }
        gui::sameLine();
        if (ui::button(tb::X, "Cancel", "Stay in this scene with its changes.")) gui::closeCurrentPopup();
        if (!m_sceneProblem.empty()) ui::message(ui::Colour::Bad, m_sceneProblem.c_str());
        gui::endPopup();
    }
    if (gui::beginPopupModal(kNamePopup, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::text(m_sceneAction == "new" ? "New scene" : "Save the scene as");
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        gui::setNextItemWidth(fs * 14.0f);
        const bool enter = gui::inputTextWithHint("##sceneNameText", "level_2", m_sceneName, sizeof m_sceneName, gui::InputTextFlags::EnterReturnsTrue);
        ui::tip("Letters, digits, _ and -. It is saved as scenes/<name>.scene.json in the game's folder.");
        const std::string name = projects::folderNameOf(m_sceneName);
        if (!name.empty()) gui::textDisabled("scenes/%s.scene.json", name.c_str());
        if (!m_sceneProblem.empty()) ui::message(ui::Colour::Bad, m_sceneProblem.c_str());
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
        if (ui::button(tb::X, "Cancel", "Close without a new scene.")) gui::closeCurrentPopup();
        gui::endPopup();
    }
}

} // namespace khy
