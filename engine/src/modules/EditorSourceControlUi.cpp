// Source Control (G151, docs/EDITOR.md "Source Control"): the project's history for everyone, as VS Code's Source Control
// panel and status bar show it, kept as simple as GitHub Desktop. Ideas (not code) also from Theo's T3 Code: the
// changes count on the Git icon, "file +12 -3" rows that open the file, a refresh every 15 seconds and after each action.
//
//  - Git on (the project has a .git): its changes with their line counts, Commit all with a message, the history, and
//    the branches (switch, new). The status bar shows the branch and +added / -removed lines.
//  - Git off: the engine's own history (task 233, kke/ProjectHistory.h): every save keeps the file's version, and a
//    restore point is a snapshot of the whole project. The panel shows what changed since the last restore point, saves
//    a new one, opens the History panel, and turns Git on with one button (the engine's history stays as it is).
//    When the editor closes it keeps a restore point of the project as it is ("When the editor closed"), so nothing of
//    a session is lost; the next session shows what changed since.

#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/GitRepo.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/ProjectHistory.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/ScriptModule.h"

#include "EditorWindows.h"

#include <chrono>
#include <future>
#include <string>
#include <vector>

namespace kke {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

// What the panel shows, read off the UI thread.
struct ScRead {
    std::string folder;
    git::State git;                          // repo: Git is on
    bool gitThere = false;                   // the git program is installed
    std::string point, pointTime;            // Git off: the newest restore point (its label and time)
    project::snapshots::PointDiff sincePoint; // Git off: what changed since it
    bool hasPoint = false;
};

struct ScState {
    std::string folder;
    std::future<ScRead> reading;
    ScRead last;
    bool haveLast = false;
    double nextRead = 0.0;
    std::string message;                     // the commit message, or the restore point's name
    std::string branchName;                  // New branch
    std::future<std::string> action;         // a commit, branch switch or Git turned on: "" or what went wrong
    std::string actionWhat;
    std::string note;                        // the last action's outcome, in words
    bool noteBad = false;
};

ScState& sc() {
    static ScState s;
    return s;
}

std::string projectFolder(Application* app) {
    if (const fs::path open = currentProjectFolder(); !open.empty()) return open.string();
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->projectFolder() : std::string();
}

ScRead readNow(const std::string& folder) {
    ScRead r;
    r.folder = folder;
    r.gitThere = git::available();
    std::error_code ec;
    if (r.gitThere && fs::exists(fs::path(folder) / ".git", ec)) r.git = git::read(folder, 50);
    if (!r.git.repo) {
        std::vector<project::snapshots::Point> points = project::snapshots::points(folder);
        if (!points.empty()) {
            const project::snapshots::Point& p = points.back();
            r.hasPoint = true;
            r.point = p.label;
            r.pointTime = p.time;
            project::snapshots::diffPoint(folder, p.id, r.sincePoint);
        }
    }
    return r;
}

const char* kindWord(char kind) {
    switch (kind) {
    case 'A': return "new";
    case 'D': return "deleted";
    case 'R': return "renamed";
    case '?': return "new, not in Git yet";
    case 'U': return "conflict: both sides changed it";
    default: return "changed";
    }
}

ui::Colour kindColour(char kind) {
    switch (kind) {
    case 'A':
    case '?': return ui::Colour::Good;
    case 'D':
    case 'U': return ui::Colour::Bad;
    default: return ui::Colour::Warn;
    }
}

} // namespace

void EditorModule::sourceControlTick() {
    ScState& s = sc();
    const std::string folder = projectFolder(m_app);
    if (folder != s.folder) {
        s.folder = folder;
        s.haveLast = false;
        s.nextRead = 0.0;
    }
    if (s.folder.empty()) return;
    using namespace std::chrono_literals;
    if (s.reading.valid() && s.reading.wait_for(0s) == std::future_status::ready) {
        s.last = s.reading.get();
        s.haveLast = s.last.folder == s.folder;
    }
    if (s.action.valid() && s.action.wait_for(0s) == std::future_status::ready) {
        const std::string why = s.action.get();
        s.note = why.empty() ? s.actionWhat : why;
        s.noteBad = !why.empty();
        s.nextRead = 0.0; // show what it did at once
        log::get("Editor")->info("source control: {}", s.note);
    }
    // Every 15 seconds while the editor is open (T3 Code's pace), at once after an action or a save.
    const double now = gui::time();
    if (!s.reading.valid() && now >= s.nextRead) {
        s.nextRead = now + 15.0;
        s.reading = std::async(std::launch::async, [folder = s.folder] { return readNow(folder); });
    }
}

void EditorModule::sourceControlRefresh() { sc().nextRead = 0.0; }

EditorModule::SourceSummary EditorModule::sourceControlSummary() const {
    const ScState& s = sc();
    SourceSummary out;
    if (!s.haveLast) return out;
    out.known = true;
    out.git = s.last.git.repo;
    out.branch = s.last.git.branch;
    out.hasPoint = s.last.hasPoint;
    if (out.git) {
        out.files = int(s.last.git.changes.size());
        out.added = s.last.git.added;
        out.removed = s.last.git.removed;
    } else {
        const auto& d = s.last.sincePoint;
        out.files = int(d.changed.size() + d.missing.size() + d.added.size());
    }
    return out;
}

void EditorModule::sourceControlPanel() {
    if (!m_showSourceControl) return;
    ScState& s = sc();
    if (m_sideDock != 0) gui::setNextWindowDockId(m_sideDock, gui::Cond::FirstUseEver);
    const std::string title = std::string(ui::utf8(tb::GitBranch).s) + "  Source Control###SourceControl";
    if (!gui::begin(title.c_str(), &m_showSourceControl)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    if (s.folder.empty()) {
        ui::emptyState(tb::FolderOff, "No project folder", "Open a game (File > Projects) to keep its history here.");
        gui::end();
        return;
    }
    if (!s.haveLast) {
        gui::textDisabled("Reading the project's history...");
        gui::end();
        return;
    }
    const ScRead& r = s.last;
    const bool busy = s.action.valid();
    if (!s.note.empty()) ui::message(s.noteBad ? ui::Colour::Bad : ui::Colour::Good, s.note.c_str());
    gui::beginDisabled(busy);
    if (r.git.repo) {
        // The branch: switch, or make a new one from here.
        ui::fieldLabel("Branch");
        gui::setNextItemWidth(-1.0f);
        if (gui::beginCombo("##branch", r.git.branch.empty() ? "(no branch)" : r.git.branch.c_str())) {
            for (const std::string& b : r.git.branches)
                if (gui::selectable(b.c_str(), b == r.git.branch) && b != r.git.branch) {
                    s.actionWhat = "Now on " + b + ".";
                    s.action = std::async(std::launch::async, [folder = s.folder, b] {
                        std::string why;
                        return git::switchBranch(folder, b, &why) ? std::string() : why;
                    });
                }
            gui::endCombo();
        }
        ui::explain("Branch", "Your line of work. Switching shows the project as that branch has it (Git refuses while changes would be lost: commit first).");
        gui::setNextItemWidth(-(gui::calcTextSize("New branch").x + fs * 3.2f)); // the button beside it fits whole
        gui::inputTextWithHint("##newbranch", "new branch name", s.branchName);
        gui::sameLine();
        gui::beginDisabled(s.branchName.empty());
        if (ui::button(tb::GitBranch, "New branch", "Make a branch from here and switch to it; your changes come along.")) {
            s.actionWhat = "Made " + s.branchName + " and switched to it.";
            s.action = std::async(std::launch::async, [folder = s.folder, name = s.branchName] {
                std::string why;
                return git::newBranch(folder, name, &why) ? std::string() : why;
            });
            s.branchName.clear();
        }
        gui::endDisabled();
        gui::separator();
        // Commit: everything, with a message (as GitHub Desktop's one box).
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##message", "What did you change? (the commit message)", s.message);
        const std::string commitLabel = "Commit all (" + std::to_string(r.git.changes.size()) + ")";
        gui::beginDisabled(r.git.changes.empty());
        if (ui::button(tb::GitCommit, commitLabel.c_str(), "Keep every change below in the history as one commit, with your message.")) {
            s.actionWhat = "Committed " + std::to_string(r.git.changes.size()) + " file(s).";
            s.action = std::async(std::launch::async, [folder = s.folder, msg = s.message] {
                std::string why;
                return git::commitAll(folder, msg, &why) ? std::string() : why;
            });
            s.message.clear();
        }
        gui::endDisabled();
        if (ui::section(tb::FileDiff, "Changes", true, "What differs from the last commit, with its lines added (green) and removed (red). Click one to open it.")) {
            if (r.git.changes.empty()) ui::hint("Nothing changed since the last commit.");
            for (size_t i = 0; i < r.git.changes.size(); ++i) {
                const git::Change& c = r.git.changes[i];
                gui::pushId(int(i));
                gui::textColored(gui::toVec4(ui::colour(kindColour(c.kind))), "%c", c.kind == '?' ? 'U' : c.kind);
                ui::tip(kindWord(c.kind));
                gui::sameLine();
                if (gui::selectable(c.path.c_str(), false, 0, glm::vec2(gui::contentRegionAvail().x - fs * 6.0f, 0.0f)) && c.kind != 'D')
                    openCode((fs::path(s.folder) / c.path).string());
                gui::sameLine();
                if (c.added < 0) gui::textDisabled("binary");
                else {
                    gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "+%d", c.added);
                    gui::sameLine();
                    gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "-%d", c.removed);
                }
                gui::popId();
            }
        }
        if (ui::section(tb::History, "History", false, "The commits on this branch, newest first.")) {
            for (const git::Commit& c : r.git.log) {
                gui::textUnformatted(c.message.c_str());
                gui::textDisabled("%s  %s  %.8s", c.when.c_str(), c.author.c_str(), c.id.c_str());
            }
        }
    } else {
        // Git off: the engine keeps the history (every save keeps a version; restore points keep the whole project).
        gui::pushTextWrapPos(0.0f);
        gui::textWrapped("Git is off for this project, but nothing is lost: every save keeps the file's old version, and a restore "
                         "point keeps the whole project. The editor also keeps one when it closes.");
        gui::popTextWrapPos();
        const auto& d = r.sincePoint;
        const size_t changed = d.changed.size() + d.missing.size() + d.added.size();
        if (r.hasPoint) gui::textDisabled("Since \"%s\" (%s): %zu file(s) changed", r.point.c_str(), r.pointTime.c_str(), changed);
        else gui::textDisabled("No restore point yet.");
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##pointname", "Name the restore point (what did you do?)", s.message);
        if (ui::button(tb::Camera, "Save a restore point", "Keep every text file of the project as it is now, under this name (like a commit).")) {
            s.actionWhat = "Saved the restore point.";
            s.action = std::async(std::launch::async, [folder = s.folder, name = s.message.empty() ? std::string("Saved by hand") : s.message] {
                return project::snapshots::takePoint(folder, name).empty() ? std::string("Nothing could be kept (no text files?)") : std::string();
            });
            s.message.clear();
        }
        gui::sameLine();
        if (ui::button(tb::History, "Open History", "Every kept version of each file, and the restore points, with Restore.")) showHistory();
        if (changed && ui::section(tb::FileDiff, "Changes since the restore point", true, "Click a file to open it; History puts it back as it was.")) {
            auto rows = [&](const std::vector<std::string>& files, char kind) {
                for (const std::string& f : files) {
                    gui::pushId(f.c_str());
                    gui::textColored(gui::toVec4(ui::colour(kindColour(kind))), "%c", kind);
                    ui::tip(kind == 'D' ? "gone since the restore point" : kindWord(kind));
                    gui::sameLine();
                    if (gui::selectable(f.c_str()) && kind != 'D') showHistory(f);
                    gui::popId();
                }
            };
            rows(d.changed, 'M');
            rows(d.added, 'A');
            rows(d.missing, 'D');
        }
        gui::separator();
        if (!r.gitThere) {
            ui::message(ui::Colour::Info, "To use Git (branches, commits, GitHub), install Git from git-scm.com and open the project again.");
        } else if (ui::button(tb::GitBranch, "Turn on Git", "Make this project a Git repository: a .git folder with a first commit of everything, and a "
                                                             ".gitignore that keeps the engine's folder out. The engine's own history stays as it is.")) {
            s.actionWhat = "Git is on: everything is in the first commit.";
            s.action = std::async(std::launch::async, [folder = s.folder] {
                std::string why;
                return git::init(folder, &why) ? std::string() : why;
            });
        }
    }
    gui::endDisabled();
    if (busy) gui::textDisabled("Working...");
    gui::end();
}

void EditorModule::sourceControlOnClose() {
    // Git off: one restore point of the project as the session left it, so the next session can show and undo it.
    const ScState& s = sc();
    if (s.folder.empty() || (s.haveLast && s.last.git.repo)) return;
    std::error_code ec;
    if (fs::exists(fs::path(s.folder) / ".git", ec)) return;
    // Nothing changed since the last restore point: no new one (the list stays short).
    if (const auto points = project::snapshots::points(s.folder); !points.empty()) {
        project::snapshots::PointDiff d;
        if (project::snapshots::diffPoint(s.folder, points.back().id, d) && d.changed.empty() && d.missing.empty() && d.added.empty()) return;
    }
    const std::string id = project::snapshots::takePoint(s.folder, "When the editor closed");
    log::get("Editor")->info("source control: restore point when the editor closed: {}", id.empty() ? "nothing to keep" : id);
}

} // namespace kke
