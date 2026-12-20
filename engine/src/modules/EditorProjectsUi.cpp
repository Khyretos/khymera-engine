// Credit: see khy/EditorShell.h.
// The Projects page (task 227, was task 53): every demo and game as a
// project, the way Godot's project manager lists them. Pick one to see what
// it is made of (its notes, how many scripts, models, animations, sounds);
// double-click it (or Open) to start it with the editor around it. The
// program it opens is the project's own, so every system it uses is there.
//
// The list is the same one ./khy projects prints (ProjectList.h,
// tools/agent/khy_agent.py); a project opened here has the live link on, so
// an AI agent can work in it next to you (docs/AGENT_TOOLS.md).
#include "khy/modules/EditorModule.h"

#include "../ProjectList.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorOpenLock.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/Window.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

struct ProjectsState {
    bool loaded = false;
    fs::path repo;
    std::vector<projects::Project> list;
    std::vector<std::vector<std::pair<std::string, int>>> counts; // per project, filled when first shown
    int selected = -1;
    char filter[96] = {};
    std::string status;
    char newName[64] = {};  // the New game window's name
    std::string newProblem; // why that name won't do, or why making it failed
    // Row 33 (Open in editor started a second editor, the first left running with unsaved work): the project to ask
    // about on the next frame, the one being asked about, and why Save and switch could not save.
    int askOpen = -1;
    int asking = -1;
    std::string askWhy;
    // Each game folder this page started an editor on, and when: that editor claims the game a few seconds later, and a
    // second Open before then started another editor on the same game (row 33, shadow desktop 19 Dec).
    std::map<std::string, double> started;
};

ProjectsState& state() {
    static ProjectsState s;
    return s;
}

void load(ProjectsState& s) {
    s.loaded = true;
    s.repo = projects::findRepo(programsRoot());
    s.list = s.repo.empty() ? std::vector<projects::Project>{} : projects::list(s.repo, programsRoot());
    s.counts.assign(s.list.size(), {});
    s.selected = s.list.empty() ? -1 : std::clamp(s.selected, 0, int(s.list.size()) - 1);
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

glm::vec4 hue(ui::Colour c) { return gui::toVec4(ui::colour(c)); }

} // namespace

void EditorModule::projectsPage() {
    ProjectsState& s = state();
    if (!s.loaded) load(s);
    const float fs = gui::fontSize();
    ui::heading(tb::LayoutKanban, "Projects");
    if (s.repo.empty()) {
        gui::textWrapped("The engine's source folder was not found next to the programs, so there are no projects to list. "
                           "Start the editor from the engine folder (./khy editor), or set KHY_REPO to it.");
        return;
    }
    ui::hintf("Every demo and game in %s. Double-click one to open it in the editor.", s.repo.string().c_str());
    gui::setNextItemWidth(fs * 18.0f);
    gui::inputTextWithHint("##projectFilter", "Find a project (name, tag, idea)", s.filter, sizeof s.filter);
    ui::explain("Find", "Shows the projects whose name, title, tags or description hold these letters.");
    gui::sameLine();
    if (ui::iconButton(tb::Refresh, "##projectsReload", "Reload", "Read the demos/ and games/ folders again (after ./khy new or a build).")) load(s);
    gui::sameLine();
    // New game: a copy of games/template under a name of your own (tools/new_game.cmake, the same as ./khy new).
    bool makeNow = false;
    if (!m_newProjectAsk.empty()) {
        std::snprintf(s.newName, sizeof s.newName, "%s", m_newProjectAsk.c_str());
        m_newProjectAsk.clear();
        gui::openPopup("New game");
        makeNow = true;
    }
    if (ui::button(tb::FolderPlus, "New game", "Make a new game from the starter template (games/template): its own folder in games/, ready to build and open.")) {
        s.newProblem.clear();
        gui::openPopup("New game");
    }
    gui::setNextWindowPos(glm::vec2(gui::itemRectMin().x, gui::itemRectMax().y + fs * 0.2f), gui::Cond::Appearing); // under the button
    if (gui::beginPopup("New game")) {
        gui::textUnformatted("A new game from the starter template");
        ui::hintf("It gets its own folder, games/<name>, with scripts/, assets/, docs/ and a task list.");
        gui::setNextItemWidth(fs * 16.0f);
        if (gui::isWindowAppearing()) gui::setKeyboardFocusHere();
        const bool enter = gui::inputTextWithHint("##newName", "my_game", s.newName, sizeof s.newName, gui::InputTextFlags::EnterReturnsTrue);
        ui::explain("Name", "Lower-case letters, digits and _, starting with a letter. The window title is made from it (my_game: My Game).");
        const std::string problem = projects::nameProblem(s.repo, s.newName);
        gui::sameLine();
        gui::beginDisabled(!problem.empty());
        if ((ui::button(tb::Check, "Make", "Copy the template to games/<name> and add it to the build.") || enter || makeNow) && problem.empty()) {
            std::string error;
            const std::string made = s.newName;
            if (projects::make(s.repo, made, &error)) {
                log::get(name())->info("made games/{} from the template", made);
                load(s);
                for (size_t i = 0; i < s.list.size(); ++i)
                    if (s.list[i].name == made) s.selected = int(i);
                std::snprintf(s.filter, sizeof s.filter, "%s", "");
                s.status = "Made games/" + made + ". Build it next: ./khy build " + made + " (then double-click it here).";
                gui::closeCurrentPopup();
            } else {
                log::get(name())->warn("can't make games/{}: {}", made, error);
                s.newProblem = error;
            }
        }
        gui::endDisabled();
        if (!problem.empty() && s.newName[0]) ui::message(ui::Colour::Warn, problem.c_str());
        if (!s.newProblem.empty()) ui::message(ui::Colour::Bad, s.newProblem.c_str());
        gui::endPopup();
    }
    if (!s.status.empty()) {
        gui::sameLine();
        gui::textColored(hue(ui::Colour::Warn), "%s", s.status.c_str());
    }
    gui::separator();

    // Starts the project's program; `closeThis`: this editor closes once it has started (Switch).
    auto launch = [&](const projects::Project& p, bool closeThis) {
        std::string error;
        if (projects::open(p, &error)) {
            log::get(name())->info("opened {} ({}){}; its log: {}", p.name, p.program.string(), closeThis ? ", closing this editor" : "",
                                   (p.dir / "logs" / "editor-run.log").string()); // G927: where the rest of the session is
            s.status = "Opened " + p.title + ".";
            s.started[p.dir.string()] = gui::time();
            if (closeThis && m_app) m_app->window().requestClose();
        } else {
            log::get(name())->warn("can't open {}: {}", p.name, error);
            s.status = error;
        }
    };
    // Row 33: the game open here is not started again; with a game open here, or the project open in another editor,
    // it asks first (Switch, Open beside, Cancel). The launcher with nothing open starts it at once, as before.
    // Seconds since this page started an editor on `p` that has not claimed the game yet (still starting); below 0: none.
    auto startingFor = [&](const projects::Project& p) {
        const auto at = s.started.find(p.dir.string());
        if (at == s.started.end()) return -1.0;
        const double since = gui::time() - at->second;
        return since < 60.0 && editorlock::heldBy(p.dir) == 0 ? since : -1.0;
    };
    auto openSelected = [&] {
        if (s.selected < 0 || !matches(s.list[size_t(s.selected)], s.filter)) return; // hidden by the filter: nothing to open
        const projects::Project& p = s.list[size_t(s.selected)];
        const fs::path here = currentProjectFolder();
        std::error_code ec;
        if (!here.empty() && fs::equivalent(here, p.dir, ec)) {
            s.status = p.title + " is open in this editor already.";
            return;
        }
        if (here.empty() && editorlock::heldBy(p.dir) == 0 && startingFor(p) < 0.0) launch(p, false);
        else s.askOpen = s.selected;
    };
    static constexpr const char* kAskOpen = "Open another project";
    if (s.askOpen >= 0) {
        s.asking = s.askOpen;
        s.askOpen = -1;
        s.askWhy.clear();
        gui::openPopup(kAskOpen);
    }
    gui::setNextWindowSize(glm::vec2(fs * 34.0f, 0.0f));
    if (gui::beginPopupModal(kAskOpen, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        if (s.asking < 0 || s.asking >= int(s.list.size())) {
            gui::closeCurrentPopup();
        } else {
            const projects::Project p = s.list[size_t(s.asking)]; // a copy: Reload may change the list under it
            const long other = editorlock::heldBy(p.dir);
            const bool gameHere = !currentProjectFolder().empty();
            std::string unsaved;
            if (gameHere) {
                if (m_undo.dirty()) unsaved = "scene";
                if (const std::string more = unsavedWork(); !more.empty()) unsaved += (unsaved.empty() ? "" : ", ") + more;
            }
            gui::pushTextWrapPos(fs * 33.0f);
            if (const double since = startingFor(p); other == 0 && since >= 0.0)
                gui::textWrapped("%s was opened from here %.0f s ago and its editor is still starting. Opening it again starts a second "
                                 "editor on the same game, and two editors overwrite each other's saves.",
                                 p.title.c_str(), since);
            if (other != 0)
                gui::textWrapped("%s is open in another editor already (process %ld). Two editors on one game overwrite each other's saves: "
                                 "go to that window, or open it anyway.",
                                 p.title.c_str(), other);
            if (gameHere) gui::textWrapped("Switch closes this editor and opens %s in its place. Open beside keeps both open.", p.title.c_str());
            if (!unsaved.empty()) gui::textWrapped("This editor has unsaved changes (%s).", unsaved.c_str());
            if (!s.askWhy.empty()) gui::textWrapped("Not saved: %s", s.askWhy.c_str());
            gui::popTextWrapPos();
            gui::separator();
            bool go = false, closeThis = false;
            if (gameHere) {
                if (unsaved.empty()) {
                    if (ui::button(tb::ArrowsExchange, "Switch", "Opens it and closes this editor.")) go = closeThis = true;
                } else {
                    ui::pushIconTint(ui::colour(ui::Colour::Orange));
                    const bool keep = ui::button(tb::DeviceFloppy, "Save and switch", "Saves every change here, opens it and closes this editor.");
                    ui::popIconTint();
                    if (keep) {
                        std::string why;
                        const bool saved = (!m_undo.dirty() || save(&why)) && saveAllCode(&why);
                        const std::string left = unsavedWork();
                        if (saved && left.empty()) go = closeThis = true;
                        else s.askWhy = !why.empty() ? why : "save your " + left + " in its own panel first.";
                    }
                    ui::sameLineIfFits(ui::buttonWidth(tb::X, "Switch without saving"));
                    if (ui::button(tb::X, "Switch without saving", "Opens it and closes this editor. The changes since the last save are lost."))
                        go = closeThis = true;
                }
                ui::sameLineIfFits(ui::buttonWidth(tb::AppWindow, "Open beside"));
                if (ui::button(tb::AppWindow, "Open beside", "Opens it in a window of its own; this editor stays open.")) go = true;
            } else if (ui::button(tb::PlayerPlay, "Open anyway", "Opens it in a window of its own, next to the editor that has it.")) {
                go = true;
            }
            // Each button on the row while it fits, else on the next (row 33: with four, Cancel was cut off at the edge).
            ui::sameLineIfFits(ui::buttonWidth(tb::ArrowBack, "Cancel"));
            if (ui::button(tb::ArrowBack, "Cancel", "Opens nothing.") || gui::isKeyPressed(khy::Key::Escape, false)) gui::closeCurrentPopup();
            if (go) {
                gui::closeCurrentPopup();
                launch(p, closeThis);
            }
        }
        gui::endPopup();
    }

    const float listWidth = std::max(fs * 22.0f, gui::contentRegionAvail().x * 0.42f);
    gui::beginChild("##projectList", glm::vec2(listWidth, 0.0f), gui::ChildFlags::Borders);
    const std::string filter = s.filter;
    const char* lastKind = "";
    bool indented = false;
    for (size_t i = 0; i < s.list.size(); ++i) {
        const projects::Project& p = s.list[i];
        if (!matches(p, filter)) continue;
        if (p.kind != lastKind) {
            lastKind = p.kind == "demo" ? "demo" : "game";
            // R6 (Kees 2026-11-24: "Feature demos" and "Games" looked like list items): a heading with its count, the
            // projects indented under it.
            if (indented) gui::unindent();
            if (i > 0) gui::spacing();
            size_t count = 0;
            for (const projects::Project& q : s.list) count += (q.kind == "demo") == (p.kind == "demo") && matches(q, filter);
            const std::string head = std::string(p.kind == "demo" ? "Feature demos" : "Games") + " (" + std::to_string(count) + ")";
            ui::heading(p.kind == "demo" ? tb::Flask : tb::DeviceGamepad2, head.c_str());
            gui::indent();
            indented = true;
        }
        gui::pushId(int(i));
        const bool built = !p.program.empty();
        char tip[768];
        std::snprintf(tip, sizeof tip, "%s (%s). %s%s", p.title.c_str(), p.name.c_str(), p.description.c_str(),
                      built ? " Double-click to open it in the editor."
                      : p.library ? " A library: other projects build it in." : " Not built yet: ./khy build <name>.");
        if (!built) gui::pushStyleColor(gui::StyleColor::Text, hue(ui::Colour::Muted));
        // Not built: greyed and said in words too (meaning never by colour alone).
        const std::string label = p.title + "   " + p.name + (built ? std::string() : p.library ? "   (library)" : "   (not built)") +
                                  (p.process.empty() ? std::string() : p.processOk ? "   (game process)" : "   (game process: can't be finished)");
        if (ui::selectable(p.kind == "demo" ? tb::Flask : tb::DeviceGamepad2, label.c_str(), s.selected == int(i), tip)) s.selected = int(i);
        if (!built) gui::popStyleColor();
        if (gui::isItemHovered() && gui::isMouseDoubleClicked(khy::MouseButton::Left)) {
            s.selected = int(i);
            openSelected();
        }
        gui::popId();
    }
    if (indented) gui::unindent();
    gui::endChild();
    gui::sameLine();

    gui::beginChild("##projectInfo", glm::vec2(0.0f, 0.0f));
    // A picked project the filter hides shows nothing here, so its Open in editor button can't open what the list doesn't
    // show (shadow desktop 19 Dec).
    const bool pickedShown = s.selected >= 0 && s.selected < int(s.list.size()) && matches(s.list[size_t(s.selected)], filter);
    if (pickedShown) {
        const projects::Project& p = s.list[size_t(s.selected)];
        ui::pushFont(ui::font(ui::Font::Heading));
        gui::textUnformatted(p.title.c_str());
        gui::popFont();
        gui::textDisabled("%s  ·  %s", p.kind == "demo" ? "feature demo" : "game", p.dir.string().c_str());
        if (!p.description.empty()) gui::textWrapped("%s", p.description.c_str());
        if (!p.tags.empty()) {
            std::string tags;
            for (const std::string& t : p.tags) tags += (tags.empty() ? "" : ", ") + t;
            gui::textColored(hue(ui::Colour::Lilac), "%s", tags.c_str());
        }
        gui::dummy(glm::vec2(0.0f, fs * 0.3f));
        const bool built = !p.program.empty();
        if (!built) gui::beginDisabled();
        if (ui::button(tb::PlayerPlay, "Open in editor", "Start this project with the editor around it (and the live link on, for AI agents).")) openSelected();
        if (!built) {
            gui::endDisabled();
            if (p.library) ui::hint("A library: other projects build it in.");
            else ui::message(ui::Colour::Warn, ("Not built yet: ./khy build " + (p.target.empty() ? p.name : p.target)).c_str());
        }
        if (!p.scripts.empty()) ui::hintf("Lua only: runs in %s with its scripts/ folder.", p.target.c_str());
        // Task 209h: a game made from a process diagram says whether it can be finished, as the mini-game launcher does.
        if (!p.process.empty()) {
            if (p.processOk) ui::message(ui::Colour::Good, "Game process: can be finished from start to end (process.gpmn.json).");
            else ui::message(ui::Colour::Warn, ("Game process can't be finished: " + p.processProblem).c_str());
            ui::hint("View > Game process opens the diagram; KHY_PROCESS_FILE names the file to open.");
        }
        ui::gap();
        // What it holds, by kind (counted once, the first time it is picked): name / count rows in a section.
        auto& counts = s.counts[size_t(s.selected)];
        if (counts.empty()) counts = projects::countFiles(p.dir);
        if (ui::section(tb::Files, "What it is made of", true, "The project's files by kind.")) {
            if (ui::beginProps("##madeOf")) {
                for (const auto& [kind, n] : counts) {
                    ui::prop(kind.c_str(), nullptr);
                    gui::alignTextToFramePadding();
                    gui::text("%d", n);
                }
                ui::endProps();
            }
            ui::hint(("./khy refs " + p.name + " lists the shared models, animations, textures and sounds it loads.").c_str());
            ui::endSection();
        }
        // Its notes: README (how it works, how to make a game like it), DESIGN, TASKS.
        if (!ui::section(tb::Book, "Notes", true, "The project's Markdown notes: README, IDEA, TASKS. Click one to open it in the Code tab.")) {
            gui::endChild();
            return;
        }
        std::error_code ec;
        std::vector<fs::path> notes;
        for (fs::directory_iterator it(p.dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == ".md") notes.push_back(it->path());
        std::sort(notes.begin(), notes.end());
        if (notes.empty()) ui::hint("None yet.");
        for (const fs::path& n : notes) {
            const std::string file = n.filename().string();
            if (ui::selectable(tb::Book, file.c_str(), false, "Open it in the Code tab (Markdown shows a preview beside the text).")) openCode(n.string());
        }
        ui::endSection();
    } else {
        if (s.selected >= 0 && s.selected < int(s.list.size()))
            ui::emptyState(tb::Filter, "The filter hides the picked project", "Clear the filter, or pick one of the projects it shows.");
        else
            ui::emptyState(tb::LayoutKanban, "No project picked", "Pick a demo or game on the left to see what it is, what it is made of and its notes.");
    }
    gui::endChild();
}

} // namespace khy
