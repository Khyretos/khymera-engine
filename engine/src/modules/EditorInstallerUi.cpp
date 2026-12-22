// The installer screen (task 158-40j, docs/INSTALL.md): what a downloaded Kreative Kompas shows on its first start
// (the AppImage, the Windows setup) instead of the editor. One calm screen: the logo, where it goes (a folder field
// with Browse), three choices, a list of what goes where, one Install button; then the steps as they run, and
// "Open the editor". The layout idea, one clear page that says where things go and what is happening, is the
// Longshot launcher's (longshot.magicbean.dev, GPL-3.0-or-later; ideas only, no code or art). The copying itself is
// khy::installer (engine/src/Installer.cpp), on its own thread.
#include "khy/Branding.h"
#include "khy/modules/EditorModule.h"

#include "../Installer.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Platform.h"
#include "khy/Window.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>

namespace khy {

namespace {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace fs = std::filesystem;

struct InstallerState {
    bool checked = false, active = false;
    std::string folder;
    installer::Options options;
    std::unique_ptr<installer::Run> run;
    std::mutex picked; // the folder dialog answers on another thread
    std::string pickedFolder;
    bool hasPick = false;
    std::string openError;
    int frames = 0;
};

InstallerState& state() {
    static InstallerState s;
    return s;
}

// A row of the "what goes where" list: the folder in the code face, what it holds, a mark when updates keep it.
void partRow(const installer::Part& p) {
    gui::tableNextRow();
    gui::tableNextColumn();
    ui::pushFont(ui::Font::Code);
    gui::textUnformatted(p.folder.c_str());
    gui::popFont();
    gui::tableNextColumn();
    gui::textWrapped("%s", p.what.c_str());
    gui::tableNextColumn();
    if (p.kept) {
        ui::icon(tb::Lock, ui::colour(ui::Colour::Good));
        ui::itemTip("Yours: an update keeps what you changed here.");
    }
}

} // namespace

bool EditorModule::installerActive() {
    InstallerState& s = state();
    if (!s.checked) {
        s.checked = true;
        const char* want = std::getenv("KHY_INSTALLER");
        s.active = want && *want && std::string(want) != "0" && installer::canInstall();
        s.folder = installer::defaultFolder().string();
        // Proof pictures (tools/editor/installer_shots.sh): KHY_INSTALLER_TO picks the folder, KHY_INSTALLER_GO=1
        // presses Install.
        if (const char* to = std::getenv("KHY_INSTALLER_TO"); to && *to) s.folder = to;
        if (const char* go = std::getenv("KHY_INSTALLER_GO"); s.active && go && std::string(go) == "1") {
            s.options.to = installer::landingFolder(s.folder);
            s.options.shortcut = false;
            s.run = std::make_unique<installer::Run>(s.options);
        }
    }
    return s.active;
}

bool EditorModule::installerScreen() {
    if (!installerActive()) return false;
    InstallerState& s = state();
    {
        std::lock_guard<std::mutex> hold(s.picked);
        if (s.hasPick) {
            if (!s.pickedFolder.empty()) s.folder = s.pickedFolder;
            s.hasPick = false;
        }
    }
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos);
    gui::setNextWindowSize(vp->size);
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Night));
    // In front of everything (a game's own panels draw too: the program behind the screen is the editor's). Only at
    // the start: nothing can be clicked past a window that covers the whole screen, and focusing every frame would
    // take the keyboard from the folder field.
    if (s.frames < 10) {
        ++s.frames;
        gui::setNextWindowFocus();
    }
    gui::begin("Install Khymera Engine###Installer", nullptr,
               gui::WindowFlags::NoDecoration | gui::WindowFlags::NoMove | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking);
    gui::popStyleColor();
    // One centred column, as wide as reads well.
    const float width = std::min(vp->size.x - 4.0f * fs, 46.0f * fs);
    const float left = (vp->size.x - width) * 0.5f;
    gui::setCursorPos(glm::vec2(left, 2.5f * fs));
    gui::beginChild("##column", glm::vec2(width, vp->size.y - 4.0f * fs));

    // The logo and the name.
    editor::engineLogo(5.0f * fs);
    gui::sameLine(0.0f, 1.2f * fs);
    gui::beginGroup();
    gui::dummy(glm::vec2(0.0f, 0.9f * fs));
    ui::pushFont(ui::Font::Big);
    gui::textUnformatted(branding::kEngineName);
    gui::popFont();
    gui::textDisabled("%s.", branding::kTagline);
    editor::kompasSignature(16.0f * fs);
    gui::textDisabled("The engine and its editor: make games, with your own AI if you like.");
    gui::endGroup();
    gui::dummy(glm::vec2(0.0f, 1.2f * fs));

    installer::Run* run = s.run.get();
    if (!run) {
        // Where it goes.
        ui::heading(tb::Folder, "Where it goes");
        gui::setNextItemWidth(-(gui::calcTextSize("Browse").x + gui::calcTextSize("Default").x + 9.0f * fs));
        gui::inputText("##folder", s.folder);
        ui::itemTip("The folder Khymera Engine is installed in. Your games go in its games/ folder.");
        gui::sameLine();
        if (ui::button(tb::FolderOpen, "Browse", "Pick the folder with your system's folder dialog.") && m_app)
            m_app->window().openFolderDialog(fs::path(s.folder).parent_path().string(), [&s](const std::string& f) {
                std::lock_guard<std::mutex> hold(s.picked);
                s.pickedFolder = f;
                s.hasPick = true;
            });
        gui::sameLine();
        if (ui::button(tb::ArrowBackUp, "Default", "Back to the usual place for programs of your own.")) s.folder = installer::defaultFolder().string();
        // A folder with the person's own things in it is never written over: the engine gets a folder of its own in it.
        const fs::path landing = installer::landingFolder(s.folder);
        const bool fits = installer::mayInstallIn(landing);
        s.options.to = landing;
        if (!fits)
            ui::message(ui::Colour::Bad, ("There are other files in " + s.folder + " and in " + landing.string() + ". Pick an empty folder, or type a new one.").c_str());
        else if (landing != fs::path(s.folder))
            ui::message(ui::Colour::Info, ("There are other files in that folder, so Khymera Engine goes in a folder of its own: " + landing.string()).c_str());
        if (fits && installer::isInstalled(landing))
            ui::message(ui::Colour::Info, "Khymera Engine is in this folder already: it is updated. Your games, skills and AI settings stay as they are.");
        gui::dummy(glm::vec2(0.0f, 0.6f * fs));

        // The choices.
        ui::heading(tb::ListCheck, "What to install");
        ui::toggle(tb::Book, "The manual", &s.options.manual, "The whole manual as web pages that work offline (about 12 MB): Help > Manual in the editor.",
                   "Without it, the manual's pages are still there as text in docs/.");
        gui::sameLine();
        ui::toggle(tb::Flask, "The feature demos", &s.options.demos, "One small project per engine feature, to learn from and copy.",
                   "They take the most room; the example games are always installed.");
        gui::sameLine();
        ui::toggle(tb::Pinned, "Add to the menu", &s.options.shortcut,
#ifdef _WIN32
                   "A Khymera Engine entry in the Start menu.",
#else
                   "A Khymera Engine entry with its logo in your desktop's menu.",
#endif
                   "You can always start it with khy editor in the folder too.");
        gui::dummy(glm::vec2(0.0f, 0.6f * fs));

        // What goes where.
        ui::heading(tb::ListTree, "What goes where");
        if (gui::beginTable("##parts", 3, gui::TableFlags::RowBg | gui::TableFlags::BordersInnerH)) {
            gui::tableSetupColumn("Folder", gui::TableColumnFlags::WidthFixed, 12.0f * fs);
            gui::tableSetupColumn("What", gui::TableColumnFlags::WidthStretch);
            gui::tableSetupColumn("Kept", gui::TableColumnFlags::WidthFixed, 1.5f * fs);
            for (const installer::Part& p : installer::parts(s.options)) partRow(p);
            gui::endTable();
        }
        gui::dummy(glm::vec2(0.0f, 1.0f * fs));

        const bool update = installer::isInstalled(landing);
        gui::beginDisabled(!fits);
        ui::pushIconTint(ui::colour(ui::Colour::Orange));
        const bool go = ui::button(tb::Download, update ? "Update" : "Install", ("Copy everything into " + landing.string() + ".").c_str());
        ui::popIconTint();
        gui::endDisabled();
        if (go && !s.folder.empty()) s.run = std::make_unique<installer::Run>(s.options);
    } else {
        // The steps as they run.
        ui::heading(tb::PlayerTrackNext, run->finished() && run->error().empty() ? "Installed" : "Installing");
        const std::vector<installer::Run::Step> steps = run->steps();
        for (size_t i = 0; i < steps.size(); ++i) {
            const bool now = int(i) == run->current() && !run->finished();
            if (steps[i].done) ui::icon(tbf::CircleCheck, ui::colour(ui::Colour::Good));
            else if (now) ui::icon(tb::Loader2, ui::colour(ui::Colour::Orange));
            else ui::icon(tb::Circle, ui::colour(ui::Colour::Muted));
            gui::sameLine();
            if (steps[i].done || now) gui::textUnformatted(steps[i].title.c_str());
            else gui::textDisabled("%s", steps[i].title.c_str());
            if (now && run->filesTotal() > 0) {
                const std::string over = std::to_string(run->filesDone()) + " of " + std::to_string(run->filesTotal()) + " files";
                gui::progressBar(float(double(run->filesDone()) / double(run->filesTotal())), glm::vec2(-1.0f, 0.0f), over.c_str());
            }
        }
        gui::dummy(glm::vec2(0.0f, 1.0f * fs));
        if (run->finished()) {
            if (const std::string why = run->error(); !why.empty()) {
                ui::message(ui::Colour::Bad, why.c_str());
                if (ui::button(tb::ArrowLeft, "Back", "Change the folder or the choices and try again.")) s.run.reset();
            } else {
                const std::string where = "Khymera Engine is in " + run->options().to.string() + ".";
                ui::message(ui::Colour::Good, where.c_str());
                ui::pushIconTint(ui::colour(ui::Colour::Orange));
                const bool open = ui::button(tb::PlayerPlay, "Open the editor", "Start the installed editor on your projects, and close this window.");
                ui::popIconTint();
                if (open && installer::openInstalled(run->options().to, &s.openError) && m_app) m_app->window().postQuit();
                gui::sameLine();
                if (ui::button(tb::FolderOpen, "Show the folder", "Open the install folder in your file manager."))
                    platform::openUrl("file://" + fs::absolute(run->options().to).generic_string());
                gui::sameLine();
                if (ui::button(tb::X, "Close", "Close the installer.") && m_app) m_app->window().postQuit();
                if (!s.openError.empty()) ui::message(ui::Colour::Bad, ("Couldn't start the editor: " + s.openError).c_str());
            }
        }
    }
    gui::endChild();
    gui::end();
    return true;
}

} // namespace khy
