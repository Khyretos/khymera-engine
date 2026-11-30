// "Make my own copy" (coordinator 2026-11-25, R7): a game that came with the engine (the Showcase, a demo) opened from
// the launcher is the engine's own files. Saving there changed the build's runtime copy, so Save and History quietly
// did not work for a beginner. Now the first change (or Save) asks once: make your own copy in your projects folder
// (the editor opens it, with what you changed so far), keep editing without saving, or save into the engine's files
// (for people working on the engine itself).
#include "khy/modules/EditorModule.h"

#include "../ProjectList.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/GitRepo.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/Window.h"
#include "khy/modules/ScriptModule.h"

#include <cstdlib>
#include <filesystem>
#include <string>

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

constexpr const char* kOwnCopyPopup = "Make your own copy?##ownCopy";

void setProjectDir(const fs::path& dir) {
#ifdef _WIN32
    _putenv_s("KHY_PROJECT_DIR", dir.string().c_str());
#else
    setenv("KHY_PROJECT_DIR", dir.string().c_str(), 1);
#endif
}

} // namespace

bool EditorModule::shippedGame() {
    if (!m_shippedKnown) {
        m_shippedKnown = true;
        m_shipped = projects::shippedProject(currentProjectFolder(), programsRoot());
        // KHY_OWN_COPY=0 (engine work, tests, mouse crawls of the demos): no question, saves go into the engine's files.
        if (const char* ask = std::getenv("KHY_OWN_COPY"); ask && std::string(ask) == "0") m_saveIntoEngine = true;
        // A game inside the engine's Git repository saves in place: Git keeps every change and branches are the way to try
        // things, never a copied folder (Kees 2026-11-29: no copies, ever). Only a game without a repository is asked.
        if (m_shipped && git::isRepo(currentProjectFolder())) m_saveIntoEngine = true;
    }
    return m_shipped && !m_saveIntoEngine;
}

bool EditorModule::askOwnCopyFirst(std::string* message) {
    if (!shippedGame()) return false;
    m_askOwnCopy = true;
    const std::string why = "Not saved: this game came with the engine. Make your own copy to keep your changes.";
    if (message) *message = why;
    m_status = why;
    m_statusUntil = float(gui::time()) + 6.0f;
    return true;
}

void EditorModule::ownCopyWindow() {
    // The first change in a game that came with the engine asks once; Save asks every time until it is answered.
    if (!m_ownCopyAsked && m_undo.dirty() && shippedGame()) m_askOwnCopy = true;
    // Never in the middle of a drag or a typed value (BUILD 2026-11-30: it opened mid-edit and ate the next drag): it waits
    // until the mouse and keys let go of the field.
    if (m_askOwnCopy && !gui::isAnyItemActive()) {
        m_askOwnCopy = false;
        m_ownCopyAsked = true;
        gui::openPopup(kOwnCopyPopup);
    }
    const float fs = gui::fontSize();
    gui::setNextWindowSize(glm::vec2(fs * 30.0f, 0.0f));
    if (!gui::beginPopupModal(kOwnCopyPopup, nullptr, gui::WindowFlags::AlwaysAutoResize)) return;
    const fs::path own = currentProjectFolder();
    const fs::path into = projects::myProjectsFolder();
    gui::pushTextWrapPos(fs * 29.0f);
    gui::textWrapped("This game came with the engine, so its files are the engine's own. To keep your changes, make your own "
                     "copy: it goes in %s, and the editor opens it with what you changed so far.",
                     into.string().c_str());
    gui::textDisabled("From: %s", own.string().c_str());
    gui::popTextWrapPos();
    gui::separator();
    ui::pushIconTint(ui::colour(ui::Colour::Orange));
    const bool copy = ui::button(tb::Copy, "Make my own copy", "Copies this game into your projects folder, saves what you changed there "
                                                               "and opens the copy. The game that came with the engine stays as it was.");
    ui::popIconTint();
    gui::sameLine();
    if (ui::button(tb::Pencil, "Keep trying things", "Closes this. You can keep changing things to try them, but nothing is saved: "
                                                       "Save asks again.")) gui::closeCurrentPopup();
    if (ui::button(tb::Tool, "Save into the engine's files", "For people working on the engine itself: Save changes the game that came "
                                                              "with the engine (its folder above).")) {
        m_saveIntoEngine = true;
        gui::closeCurrentPopup();
        save();
    }
    if (copy) {
        std::string why;
        std::optional<fs::path> made;
        if (std::optional<projects::Project> from = projects::projectAt(own, programsRoot(), &why)) {
            auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
            const fs::path scriptsNow = scripts ? fs::absolute(scripts->scriptsDir()) : fs::path();
            made = projects::makeOwnCopy(*from, scriptsNow, into, &why);
        }
        if (!made) {
            m_status = "Could not make your own copy: " + why;
            m_statusUntil = float(gui::time()) + 10.0f;
            log::get(name())->warn("{}", m_status);
        } else {
            // From now on this editor's saves go into the copy (ScriptModule::projectFolder() and editsDir()).
            setProjectDir(*made);
            m_shipped = false;
            save();
            projects::addRecent(editor::prefsPath().parent_path() / "recent.json", *made);
            std::optional<projects::Project> copyProject = projects::projectAt(*made, programsRoot(), &why);
            if (copyProject && projects::open(*copyProject, &why)) {
                m_status = "Your own copy is in " + made->string() + ": it opens now.";
                if (m_app) m_app->window().postQuit();
            } else {
                m_status = "Your own copy is in " + made->string() + " and has your changes. Open it from Recent (" + why + ").";
            }
            m_statusUntil = float(gui::time()) + 10.0f;
            log::get(name())->info("{}", m_status);
        }
        gui::closeCurrentPopup();
    }
    gui::endPopup();
}

// Learned from (idea only, no code copied): Godot's "Handling quit requests", https://docs.godotengine.org/en/stable/tutorials/inputs/handling_quit_requests.html
// Closing with unsaved changes (Kees's PC 2026-11-30: the close button quit at once with 2 unsaved changes). As Godot,
// Unity and Blender do: the window stays open and asks. True when it asked (the window stays open).
bool EditorModule::askBeforeClose() {
    if (!m_open) return false; // the game alone, without the editor, closes as games do
    if (!m_undo.dirty() && unsavedWork().empty()) return false;
    m_askClose = true;
    m_closeWhy.clear();
    return true;
}

void EditorModule::closeAskWindow() {
    static constexpr const char* kClosePopup = "Close with unsaved changes?";
    if (m_askClose) {
        m_askClose = false;
        gui::openPopup(kClosePopup);
    }
    const float fs = gui::fontSize();
    gui::setNextWindowSize(glm::vec2(fs * 34.0f, 0.0f));
    if (!gui::beginPopupModal(kClosePopup, nullptr, gui::WindowFlags::AlwaysAutoResize)) return;
    std::string what;
    if (m_undo.dirty()) what = "scene";
    if (const std::string more = unsavedWork(); !more.empty()) what += (what.empty() ? "" : ", ") + more;
    gui::pushTextWrapPos(fs * 33.0f);
    gui::textWrapped("You have unsaved changes (%s). Save them before closing?", what.empty() ? "none left" : what.c_str());
    if (!m_closeWhy.empty()) gui::textWrapped("Not saved: %s", m_closeWhy.c_str());
    gui::popTextWrapPos();
    gui::separator();
    ui::pushIconTint(ui::colour(ui::Colour::Orange));
    const bool keep = ui::button(tb::DeviceFloppy, "Save and close", "Saves every change, then closes the editor.");
    ui::popIconTint();
    gui::sameLine();
    const bool drop = ui::button(tb::X, "Close without saving", "Closes the editor. The changes since the last save are lost.");
    gui::sameLine();
    if (ui::button(tb::ArrowBack, "Cancel", "Keeps the editor open.") || gui::isKeyPressed(khy::Key::Escape, false)) gui::closeCurrentPopup();
    if (keep) {
        std::string why;
        const bool saved = (!m_undo.dirty() || save(&why)) && saveAllCode(&why);
        const std::string left = unsavedWork();
        if (saved && left.empty()) {
            gui::closeCurrentPopup();
            if (m_app) m_app->window().requestClose();
        } else {
            m_closeWhy = !why.empty() ? why : "save your " + left + " in its own panel first.";
        }
    }
    if (drop) {
        gui::closeCurrentPopup();
        if (m_app) m_app->window().requestClose();
    }
    gui::endPopup();
}

} // namespace khy
