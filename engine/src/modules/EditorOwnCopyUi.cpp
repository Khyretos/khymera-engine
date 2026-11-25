// "Make my own copy" (coordinator 2026-11-25, R7): a game that came with the engine (the Showcase, a demo) opened from
// the launcher is the engine's own files. Saving there changed the build's runtime copy, so Save and History quietly
// did not work for a beginner. Now the first change (or Save) asks once: make your own copy in your projects folder
// (the editor opens it, with what you changed so far), keep editing without saving, or save into the engine's files
// (for people working on the engine itself).
#include "kke/modules/EditorModule.h"

#include "../ProjectList.h"
#include "kke/Application.h"
#include "kke/EditorIcons.h"
#include "kke/EditorShell.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"
#include "kke/Window.h"
#include "kke/modules/ScriptModule.h"

#include <cstdlib>
#include <filesystem>
#include <string>

namespace kke {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

constexpr const char* kOwnCopyPopup = "Make your own copy?##ownCopy";

void setProjectDir(const fs::path& dir) {
#ifdef _WIN32
    _putenv_s("KKE_PROJECT_DIR", dir.string().c_str());
#else
    setenv("KKE_PROJECT_DIR", dir.string().c_str(), 1);
#endif
}

} // namespace

bool EditorModule::shippedGame() {
    if (!m_shippedKnown) {
        m_shippedKnown = true;
        m_shipped = projects::shippedProject(currentProjectFolder(), programsRoot());
        // KKE_OWN_COPY=0 (engine work, tests, mouse crawls of the demos): no question, saves go into the engine's files.
        if (const char* ask = std::getenv("KKE_OWN_COPY"); ask && std::string(ask) == "0") m_saveIntoEngine = true;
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
    if (m_askOwnCopy) {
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

} // namespace kke
