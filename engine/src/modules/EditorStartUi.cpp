// The start screen (Kees, 2026-11-24: "on start show a project launcher"): what the editor shows when it is started
// on its own (./kke editor, the menu entry, the desktop icon) instead of a game. One screen, as a person expects from
// VS Code's or Godot's: the projects you opened last, every game and demo, Open folder (any folder with a game.json,
// anywhere) and New game. Double-click one and it opens in its own editor window; this one closes. Started with a
// folder (KKE_OPEN: ./kke editor <folder>, right-click a folder > Open with Kreative Kompas) it opens that one straight
// away. Each project runs in its own program, so two projects can be open side by side.
//
// The list is the same one ./kke projects prints and the Projects page shows (ProjectList.h).
//
// Learned from, written anew (nothing copied): the layout of the start pages of Visual Studio Code (Microsoft, "Welcome
// page", https://code.visualstudio.com/docs/getstarted/userinterface) and Godot's Project Manager (Godot Engine
// contributors, https://docs.godotengine.org/en/stable/tutorials/editor/project_manager.html): recent first, open a folder,
// make a new one.
#include "kke/modules/EditorModule.h"

#include "../ProjectList.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIcons.h"
#include "kke/EditorShell.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/Platform.h"
#include "kke/RuntimeFolder.h"
#include "kke/Window.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace kke {

namespace {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

struct StartState {
    bool checked = false, active = false;
    fs::path repo, programs;
    std::vector<projects::Project> recent, all;
    int selected = -1;  // in `shown` below
    char filter[96] = {};
    std::string status;
    bool statusBad = false;
    char newName[64] = {};
    std::string newProblem;
    std::mutex picked; // the folder dialog answers on another thread
    std::string pickedFolder;
    bool hasPick = false;
    int frames = 0;
    // A game's program being built (Build, or Open on a game that is not built yet), and whether to open it after.
    std::unique_ptr<projects::BuildJob> build;
    fs::path buildDir;
    bool openWhenBuilt = false;
};

StartState& state() {
    static StartState s;
    return s;
}

fs::path recentFile() { return editor::prefsPath().parent_path() / "recent.json"; }

void load(StartState& s) {
    s.programs = programsRoot();
    s.repo = projects::findRepo(s.programs);
    s.all = s.repo.empty() ? std::vector<projects::Project>{} : projects::list(s.repo, s.programs);
    s.recent.clear();
    for (const fs::path& f : projects::readRecent(recentFile()))
        if (auto p = projects::projectAt(f, s.programs)) s.recent.push_back(*p);
}

std::string lower(std::string t) {
    std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return t;
}

bool matches(const projects::Project& p, const std::string& filter) {
    if (filter.empty()) return true;
    std::string all = p.name + " " + p.title + " " + p.description;
    for (const std::string& t : p.tags) all += " " + t;
    return lower(all).find(lower(filter)) != std::string::npos;
}

// Opens a project in its own editor window; true when it started (this window then closes).
bool openProject(StartState& s, const projects::Project& p) {
    std::string error;
    if (!projects::open(p, &error)) {
        s.status = error;
        s.statusBad = true;
        log::get("Editor")->warn("can't open {}: {}", p.dir.string(), error);
        return false;
    }
    projects::addRecent(recentFile(), p.dir);
    log::get("Editor")->info("opened {} ({})", p.dir.string(), p.program.string());
    return true;
}

// Starts building a game's program (Build, or Open on one that is not built); `thenOpen` opens it once it is built.
void startBuild(StartState& s, const projects::Project& p, bool thenOpen) {
    std::string why;
    s.build = projects::BuildJob::start(p, s.programs, &why);
    if (!s.build) {
        s.status = why;
        s.statusBad = true;
        return;
    }
    s.buildDir = p.dir;
    s.openWhenBuilt = thenOpen;
    s.status = "Building " + p.title + "...";
    s.statusBad = false;
    log::get("Editor")->info("building {} ({})", p.name, p.target);
}

// Follows a build: the list again once it is done (its program is there now), and the game opened when asked.
// True when it opened the game (this window then closes).
bool followBuild(StartState& s) {
    if (!s.build || !s.build->poll()) return false;
    const bool ok = s.build->ok();
    s.status = ok ? "Built " + s.build->target() + "." : "Not built: " + s.build->status();
    s.statusBad = !ok;
    if (!ok) log::get("Editor")->warn("build of {} failed:\n{}", s.build->target(), s.build->output().substr(s.build->output().size() > 4000 ? s.build->output().size() - 4000 : 0));
    s.build.reset();
    load(s);
    if (!ok || !s.openWhenBuilt) return false;
    for (const projects::Project& p : s.all)
        if (p.dir == s.buildDir && !p.program.empty()) return openProject(s, p);
    return false;
}

bool openFolder(StartState& s, const fs::path& folder) {
    std::string why;
    const std::optional<projects::Project> p = projects::projectAt(folder, s.programs, &why);
    if (!p) {
        s.status = why;
        s.statusBad = true;
        return false;
    }
    return openProject(s, *p);
}

} // namespace

bool EditorModule::startScreenActive() {
    StartState& s = state();
    if (!s.checked) {
        s.checked = true;
        const char* project = std::getenv("KKE_PROJECT_DIR");
        const bool ownProject = project && *project;
        // Every editor that opens a project remembers it for the Recent list, however it was opened.
        if (ownProject) projects::addRecent(recentFile(), project);
        const char* page = std::getenv("KKE_EDITOR_PAGE");
        // A folder to open: KKE_OPEN (./kke editor <folder>), or the program's first argument (Open with Kreative
        // Kompas on a folder, a folder dropped on the program).
        std::string open;
        if (const char* asked = std::getenv("KKE_OPEN"); asked && *asked) open = asked;
        else if (!ownProject) open = projects::folderArgument();
        s.active = !ownProject && ((page && std::string(page) == "projects") || !open.empty() || projects::startedAsEditor());
        if (s.active) {
            load(s);
            if (!open.empty() && openFolder(s, open) && m_app) m_app->window().postQuit();
        }
    }
    return s.active;
}

bool EditorModule::startScreen() {
    if (followBuild(state()) && m_app) { // a game built for Open: it opens, this window closes
        m_app->window().postQuit();
        return true;
    }
    if (!startScreenActive()) return false;
    StartState& s = state();
    {
        std::lock_guard<std::mutex> hold(s.picked);
        if (s.hasPick) {
            s.hasPick = false;
            if (!s.pickedFolder.empty() && openFolder(s, s.pickedFolder) && m_app) m_app->window().postQuit();
        }
    }
    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos);
    gui::setNextWindowSize(vp->size);
    if (s.frames < 10) {
        ++s.frames;
        gui::setNextWindowFocus(); // in front of the game's own panels (the program behind is a game)
    }
    gui::pushStyleColor(gui::StyleColor::WindowBg, ui::colour(ui::Colour::Night));
    gui::begin("Kreative Kompas###Start", nullptr,
               gui::WindowFlags::NoDecoration | gui::WindowFlags::NoMove | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoDocking);
    gui::popStyleColor();
    const float width = std::min(vp->size.x - 4.0f * fs, 72.0f * fs);
    gui::setCursorPos(glm::vec2((vp->size.x - width) * 0.5f, 2.0f * fs));
    gui::beginChild("##start", glm::vec2(width, vp->size.y - 3.5f * fs));

    // The logo, the name, what this is.
    editor::kompasLogo(4.0f * fs, 1);
    gui::sameLine(0.0f, 1.0f * fs);
    gui::beginGroup();
    gui::dummy(glm::vec2(0.0f, 0.5f * fs));
    ui::pushFont(ui::Font::Big);
    gui::textUnformatted("Kreative Kompas");
    gui::popFont();
    gui::textDisabled("Pick a game to work on. It opens in its own window.");
    gui::endGroup();
    gui::dummy(glm::vec2(0.0f, 0.8f * fs));

    // What you can do.
    if (ui::button(tb::FolderOpen, "Open folder...", "Open a game's folder from anywhere on this computer (the folder with its game.json)."))
        if (m_app)
            m_app->window().openFolderDialog(s.repo.empty() ? std::string() : (s.repo / "games").string(), [&s](const std::string& f) {
                std::lock_guard<std::mutex> hold(s.picked);
                s.pickedFolder = f;
                s.hasPick = true;
            });
    gui::sameLine();
    if (ui::button(tb::FolderPlus, "New game", "Make a new game from the starter template: its own folder in games/, ready to open.")) {
        s.newProblem.clear();
        gui::openPopup("New game");
    }
    gui::setNextWindowPos(glm::vec2(gui::itemRectMin().x, gui::itemRectMax().y + fs * 0.2f), gui::Cond::Appearing);
    if (gui::beginPopup("New game")) {
        gui::textUnformatted("A new game from the starter template");
        ui::hintf("Its own folder, games/<name>, with scripts/, assets/ and docs/.");
        gui::setNextItemWidth(fs * 16.0f);
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        const bool enter = gui::inputTextWithHint("##newName", "my_game", s.newName, sizeof s.newName, gui::InputTextFlags::EnterReturnsTrue);
        ui::explain("Name", "Lower-case letters, digits and _, starting with a letter (my_game becomes My Game).");
        const std::string problem = s.repo.empty() ? std::string("the engine's folder was not found") : projects::nameProblem(s.repo, s.newName);
        gui::sameLine();
        gui::beginDisabled(!problem.empty());
        if ((ui::button(tb::Check, "Make and open", "Copy the template to games/<name> and open it.") || enter) && problem.empty()) {
            std::string error;
            if (projects::make(s.repo, s.newName, &error)) {
                gui::closeCurrentPopup();
                if (openFolder(s, s.repo / "games" / s.newName) && m_app) m_app->window().postQuit();
                else load(s);
            } else {
                s.newProblem = error;
            }
        }
        gui::endDisabled();
        if (!problem.empty() && s.newName[0]) ui::message(ui::Colour::Warn, problem.c_str());
        if (!s.newProblem.empty()) ui::message(ui::Colour::Bad, s.newProblem.c_str());
        gui::endPopup();
    }
    gui::sameLine();
    gui::setNextItemWidth(fs * 16.0f);
    gui::inputTextWithHint("##startFilter", "Find a game (name, tag, idea)", s.filter, sizeof s.filter);
    ui::explain("Find", "Shows the games whose name, title, tags or description hold these letters.");
    gui::sameLine();
    if (ui::iconButton(tb::Refresh, "##startReload", "Reload", "Read the games/ and demos/ folders again.")) load(s);
    if (!s.status.empty()) ui::message(s.statusBad ? ui::Colour::Bad : ui::Colour::Good, s.status.c_str());
    gui::dummy(glm::vec2(0.0f, 0.4f * fs));

    // The list: recent first, then games, then demos.
    std::vector<const projects::Project*> shown;
    const std::string filter = s.filter;
    const float listWidth = std::max(fs * 24.0f, width * 0.45f);
    gui::beginChild("##startList", glm::vec2(listWidth, -2.0f * fs), gui::ChildFlags::Borders);
    auto section = [&](const char* title, ui::Icon icon, const std::vector<projects::Project>& list, const char* kind) {
        bool any = false;
        for (const projects::Project& p : list) {
            if ((kind && p.kind != kind) || !matches(p, filter)) continue;
            if (!any) {
                gui::dummy(glm::vec2(0.0f, 0.2f * fs));
                ui::heading(icon, title);
                any = true;
            }
            const int at = int(shown.size());
            shown.push_back(&p);
            gui::pushId(at);
            const bool runs = !p.program.empty();
            const std::string label = p.title + (p.title == p.name ? "" : "   " + p.name);
            const std::string tip = (p.description.empty() ? p.title : p.description) +
                                    (runs ? " Double-click to open it." : p.library ? " A library: other games build it in." : " Its program is not built yet.");
            if (!runs) gui::pushStyleColor(gui::StyleColor::Text, gui::toVec4(ui::colour(ui::Colour::Muted)));
            if (ui::selectable(p.kind == "demo" ? tb::Flask : tb::DeviceGamepad2, label.c_str(), s.selected == at, tip.c_str())) s.selected = at;
            if (!runs) gui::popStyleColor();
            if (gui::isItemHovered() && gui::isMouseDoubleClicked(kke::MouseButton::Left) && runs && openProject(s, p) && m_app)
                m_app->window().postQuit();
            gui::popId();
        }
    };
    section("Recent", tb::History, s.recent, nullptr);
    section("Games", tb::DeviceGamepad2, s.all, "game");
    section("Feature demos", tb::Flask, s.all, "demo");
    if (shown.empty())
        ui::emptyState(tb::Folder, s.repo.empty() ? "No games here" : "Nothing matches",
                       s.repo.empty() ? "The engine's folder was not found next to this program. Use Open folder... to pick a game's folder."
                                      : "Clear the search box to see every game.");
    gui::endChild();
    gui::sameLine();

    // The one picked.
    gui::beginChild("##startInfo", glm::vec2(0.0f, -2.0f * fs));
    if (s.selected >= int(shown.size())) s.selected = -1;
    if (s.selected < 0 && !shown.empty()) s.selected = 0;
    if (s.selected >= 0) {
        const projects::Project& p = *shown[size_t(s.selected)];
        ui::pushFont(ui::Font::Heading);
        gui::textUnformatted(p.title.c_str());
        gui::popFont();
        gui::textDisabled("%s", p.kind == "demo" ? "Feature demo" : "Game");
        ui::pushFont(ui::Font::Code);
        gui::textWrapped("%s", p.dir.string().c_str());
        gui::popFont();
        if (!p.description.empty()) gui::textWrapped("%s", p.description.c_str());
        gui::dummy(glm::vec2(0.0f, 0.6f * fs));
        const bool runs = !p.program.empty();
        const bool buildable = !p.library && !p.target.empty();
        const bool building = s.build != nullptr;
        // Open works on a game that is not built yet too: it builds it first, then opens it (no terminal needed).
        gui::beginDisabled(building || (!runs && !buildable));
        ui::pushIconTint(ui::colour(ui::Colour::Orange));
        const bool go = ui::button(tb::PlayerPlay, "Open", runs ? "Open this game in the editor, in its own window."
                                                                : "Build this game's program (a few minutes the first time), then open it in the editor.");
        ui::popIconTint();
        gui::endDisabled();
        if (go && runs && openProject(s, p) && m_app) m_app->window().postQuit();
        if (go && !runs) startBuild(s, p, true);
        gui::sameLine();
        gui::beginDisabled(building || !buildable || !p.scripts.empty());
        if (ui::button(tb::Hammer, "Build", "Compile this game's C++ program again (after changing its C++ code). Lua changes need no build."))
            startBuild(s, p, false);
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::FolderOpen, "Show the folder", "Open the game's folder in your file manager."))
            platform::openUrl("file://" + fs::absolute(p.dir).generic_string());
        if (building) {
            gui::progressBar(std::max(0.0f, s.build->progress()), glm::vec2(-1.0f, 0.0f), s.build->progress() < 0.0f ? "Starting..." : nullptr);
            ui::textEllipsis(s.build->status().c_str(), gui::contentRegionAvail().x);
        } else if (!runs) {
            ui::message(ui::Colour::Warn, p.library ? "A library: other games build it in, there is nothing to open."
                                                    : "Not built yet: press Open and it is built first (or Build).");
        } else if (!p.scripts.empty()) {
            ui::hintf("Made in Lua: it runs in %s with its own scripts/ folder.", p.target.c_str());
        }
    }
    gui::endChild();
    gui::textDisabled("Tip: right-click a game's folder in your file manager > Open with Kreative Kompas.");
    gui::endChild();
    gui::end();
    return true;
}

} // namespace kke
