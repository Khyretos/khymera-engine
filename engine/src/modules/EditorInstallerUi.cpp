// The installer screen (task 158-40j, docs/INSTALL.md): what a downloaded Kreative Kompas shows on its first start
// (the AppImage, the Windows setup) instead of the editor. One calm screen: the logo, where it goes (a folder field
// with Browse), three choices, a list of what goes where, one Install button; then the steps as they run, and
// "Open the editor". The layout idea, one clear page that says where things go and what is happening, is the
// Longshot launcher's (longshot.magicbean.dev, GPL-3.0-or-later; ideas only, no code or art). The copying itself is
// kke::installer (engine/src/Installer.cpp), on its own thread.
#include "kke/modules/EditorModule.h"

#include "../Installer.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Platform.h"
#include "kke/Window.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>

namespace kke {

namespace {

namespace nf = ui::icons::nf;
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
        ui::icon(nf::CodLock, ui::colour(ui::Colour::Good));
        ui::itemTip("Yours: an update keeps what you changed here.");
    }
}

} // namespace

bool EditorModule::installerActive() {
    InstallerState& s = state();
    if (!s.checked) {
        s.checked = true;
        const char* want = std::getenv("KKE_INSTALLER");
        s.active = want && *want && std::string(want) != "0" && installer::canInstall();
        s.folder = installer::defaultFolder().string();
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
    gui::begin("Install Kreative Kompas###Installer", nullptr,
               gui::WindowFlags::NoDecoration | gui::WindowFlags::NoMove | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking |
                   gui::WindowFlags::NoBringToFrontOnFocus);
    gui::popStyleColor();
    // One centred column, as wide as reads well.
    const float width = std::min(vp->size.x - 4.0f * fs, 46.0f * fs);
    const float left = (vp->size.x - width) * 0.5f;
    gui::setCursorPos(glm::vec2(left, 2.5f * fs));
    gui::beginChild("##column", glm::vec2(width, vp->size.y - 4.0f * fs));

    // The logo and the name.
    editor::kompasLogo(5.0f * fs, 1);
    gui::sameLine(0.0f, 1.2f * fs);
    gui::beginGroup();
    gui::dummy(glm::vec2(0.0f, 0.9f * fs));
    ui::pushFont(ui::Font::Big);
    gui::textUnformatted("Kreative Kompas");
    gui::popFont();
    gui::textDisabled("The engine and its editor: make games, with your own AI if you like.");
    gui::endGroup();
    gui::dummy(glm::vec2(0.0f, 1.2f * fs));

    installer::Run* run = s.run.get();
    if (!run) {
        // Where it goes.
        ui::heading(nf::CodFolder, "Where it goes");
        gui::setNextItemWidth(-(gui::calcTextSize("Browse").x + gui::calcTextSize("Default").x + 6.0f * fs));
        gui::inputText("##folder", s.folder);
        ui::itemTip("The folder Kreative Kompas is installed in. Your games go in its games/ folder.");
        gui::sameLine();
        if (ui::button(nf::CodFolderOpened, "Browse", "Pick the folder with your system's folder dialog.") && m_app)
            m_app->window().openFolderDialog(fs::path(s.folder).parent_path().string(), [&s](const std::string& f) {
                std::lock_guard<std::mutex> hold(s.picked);
                s.pickedFolder = f;
                s.hasPick = true;
            });
        gui::sameLine();
        if (ui::button(nf::CodDiscard, "Default", "Back to the usual place for programs of your own.")) s.folder = installer::defaultFolder().string();
        if (installer::isInstalled(s.folder))
            ui::message(ui::Colour::Info, "Kreative Kompas is in this folder already: it is updated. Your games, skills and AI settings stay as they are.");
        gui::dummy(glm::vec2(0.0f, 0.6f * fs));

        // The choices.
        ui::heading(nf::CodChecklist, "What to install");
        ui::toggle(nf::CodBook, "The manual", &s.options.manual, "The whole manual as web pages that work offline (about 12 MB): Help > Manual in the editor.",
                   "Without it, the manual's pages are still there as text in docs/.");
        gui::sameLine();
        ui::toggle(nf::CodBeaker, "The feature demos", &s.options.demos, "One small project per engine feature, to learn from and copy.",
                   "They take the most room; the example games are always installed.");
        gui::sameLine();
        ui::toggle(nf::CodPinned, "Add to the menu", &s.options.shortcut,
#ifdef _WIN32
                   "A Kreative Kompas entry in the Start menu.",
#else
                   "A Kreative Kompas entry with its logo in your desktop's menu.",
#endif
                   "You can always start it with kke editor in the folder too.");
        gui::dummy(glm::vec2(0.0f, 0.6f * fs));

        // What goes where.
        ui::heading(nf::CodListTree, "What goes where");
        s.options.to = s.folder;
        if (gui::beginTable("##parts", 3, gui::TableFlags::RowBg | gui::TableFlags::BordersInnerH)) {
            gui::tableSetupColumn("Folder", gui::TableColumnFlags::WidthFixed, 12.0f * fs);
            gui::tableSetupColumn("What", gui::TableColumnFlags::WidthStretch);
            gui::tableSetupColumn("Kept", gui::TableColumnFlags::WidthFixed, 1.5f * fs);
            for (const installer::Part& p : installer::parts(s.options)) partRow(p);
            gui::endTable();
        }
        gui::dummy(glm::vec2(0.0f, 1.0f * fs));

        const bool update = installer::isInstalled(s.folder);
        ui::pushIconTint(ui::colour(ui::Colour::Orange));
        const bool go = ui::button(nf::CodCloudDownload, update ? "Update" : "Install", "Copy everything into the folder above.");
        ui::popIconTint();
        if (go && !s.folder.empty()) s.run = std::make_unique<installer::Run>(s.options);
    } else {
        // The steps as they run.
        ui::heading(nf::CodRunAll, run->finished() && run->error().empty() ? "Installed" : "Installing");
        const std::vector<installer::Run::Step> steps = run->steps();
        for (size_t i = 0; i < steps.size(); ++i) {
            const bool now = int(i) == run->current() && !run->finished();
            if (steps[i].done) ui::icon(nf::CodPassFilled, ui::colour(ui::Colour::Good));
            else if (now) ui::icon(nf::CodLoading, ui::colour(ui::Colour::Orange));
            else ui::icon(nf::CodCircleLarge, ui::colour(ui::Colour::Muted));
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
                if (ui::button(nf::CodArrowLeft, "Back", "Change the folder or the choices and try again.")) s.run.reset();
            } else {
                const std::string where = "Kreative Kompas is in " + run->options().to.string() + ".";
                ui::message(ui::Colour::Good, where.c_str());
                ui::pushIconTint(ui::colour(ui::Colour::Orange));
                const bool open = ui::button(nf::CodPlay, "Open the editor", "Start the installed editor on your projects, and close this window.");
                ui::popIconTint();
                if (open && installer::openInstalled(run->options().to, &s.openError) && m_app) m_app->window().postQuit();
                gui::sameLine();
                if (ui::button(nf::CodFolderOpened, "Show the folder", "Open the install folder in your file manager."))
                    platform::openUrl("file://" + fs::absolute(run->options().to).generic_string());
                gui::sameLine();
                if (ui::button(nf::CodClose, "Close", "Close the installer.") && m_app) m_app->window().postQuit();
                if (!s.openError.empty()) ui::message(ui::Colour::Bad, ("Couldn't start the editor: " + s.openError).c_str());
            }
        }
    }
    gui::endChild();
    gui::end();
    return true;
}

} // namespace kke
