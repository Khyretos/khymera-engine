// Source Control (G151, docs/EDITOR.md "Source Control"): the project's history for everyone, as VS Code's Source Control
// panel and status bar show it, kept as simple as GitHub Desktop. Ideas (not code) also from Theo's T3 Code: the
// changes count on the Git icon, "file +12 -3" rows that open the file, a refresh every 15 seconds and after each action.
//
//  - Git on (the project has a .git): its changes with their line counts, Commit all with a message, the history, and
//    the branches (switch, new). The status bar shows the branch and +added / -removed lines.
//  - Git off: the engine's own history (task 233, khy/ProjectHistory.h): every save keeps the file's version, and a
//    restore point is a snapshot of the whole project. The panel shows what changed since the last restore point, saves
//    a new one, opens the History panel, and turns Git on with one button (the engine's history stays as it is).
//    When the editor closes it keeps a restore point of the project as it is ("When the editor closed"), so nothing of
//    a session is lost; the next session shows what changed since.

#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/GitRepo.h"
#include "khy/Isolation.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ProjectHistory.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/ScriptModule.h"

#include "EditorCode.h"

#include "EditorCode.h"
#include "EditorWindows.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>
#include <future>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

// What the panel shows, read off the UI thread.
// A code file whose unsaved edits the editor kept when it closed (G151): the text is in .khy/unsaved/<file>.
struct KeptFile {
    std::string path;   // the file it belongs to
    std::string file;   // the kept copy's name in .khy/unsaved
    std::string when;   // "2026-11-28 15:40"
};

struct ScRead {
    std::string folder;
    std::vector<KeptFile> kept;
    git::State git;                          // repo: Git is on
    bool gitThere = false;                   // the git program is installed
    bool gitWaits = false;                   // there is a .git, not looked at: Source Control was not opened on this project yet
    std::string point, pointTime;            // Git off: the newest restore point (its label and time)
    project::snapshots::PointDiff sincePoint; // Git off: what changed since it
    bool hasPoint = false;
};

struct ScState {
    std::string folder;
    std::future<ScRead> reading;
    ScRead last;
    bool haveLast = false;
    bool mayAskGit = false;                  // the person opened Source Control on this project (its .git can start programs)
    double nextRead = 0.0;
    std::string message;                     // the commit message, or the restore point's name
    std::string branchName;                  // New branch
    std::string mergeFrom;                   // the branch Merge takes in
    std::string diffPath;                    // the change whose diff shows under its row ("" = none)
    std::future<std::string> diffReading;
    std::string diffText;
    std::future<std::string> action;         // a commit, branch switch or Git turned on: "" or what went wrong
    std::string actionWhat;
    bool actionChangesFiles = false;         // a branch switch or a merge: the editor reads the game again after it (R54)
    bool ask = false;                        // the "unsaved changes" question before one of those is to open
    std::string askLabel, askWhy;            // "Switch to main", and why saving failed
    std::function<void()> askGo;             // starts it
    std::set<std::string> opened;            // kept code put back in the Code view and not saved yet: its copy stays till then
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

fs::path keptFolder(const std::string& project) { return fs::path(project) / ".khy" / "unsaved"; }

std::vector<KeptFile> readKept(const std::string& project) {
    std::vector<KeptFile> out;
    std::ifstream in(keptFolder(project) / "unsaved.json");
    if (!in) return out;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_array()) return out;
    for (const auto& e : j)
        if (e.is_object() && e.value("path", "") != "" && e.value("file", "") != "") out.push_back({ e.value("path", ""), e.value("file", ""), e.value("when", "") });
    return out;
}

bool writeKept(const std::string& project, const std::vector<KeptFile>& kept) {
    std::error_code ec;
    const fs::path folder = keptFolder(project);
    if (kept.empty()) {
        fs::remove(folder / "unsaved.json", ec);
        return true;
    }
    if (!isolation::makeFolders(folder, ec)) return false;
    nlohmann::json j = nlohmann::json::array();
    for (const KeptFile& k : kept) j.push_back({ { "path", k.path }, { "file", k.file }, { "when", k.when } });
    isolation::ofstream out(folder / "unsaved.json", std::ios::binary);
    out << j.dump(2) << "\n";
    return bool(out);
}

ScRead readNow(const std::string& folder, bool mayAskGit) {
    ScRead r;
    r.folder = folder;
    r.kept = readKept(folder);
    // Code review 22 Dec 2026, R22: a project's .git/config can name programs that git starts, so opening a project never runs git.
    if (!mayAskGit && git::hasRepo(folder)) {
        r.gitWaits = true;
        return r;
    }
    r.gitThere = git::available();
    std::error_code ec;
    // Its own .git, or a repository around it: a game or demo inside the engine's repository has full Git too, on its
    // own folder (git::read keeps to it). Turning Git on inside a repository would nest one in it, so that is not offered.
    if (r.gitThere && (fs::exists(fs::path(folder) / ".git", ec) || git::isRepo(folder))) r.git = git::read(folder, 50);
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
        m_showSourceControl = false; // another project: its Git waits until you open the panel again
        s.folder = folder;
        s.haveLast = false;
        s.mayAskGit = false;
        s.nextRead = 0.0;
    }
    if (s.folder.empty()) return;
    using namespace std::chrono_literals;
    if (s.reading.valid() && s.reading.wait_for(0s) == std::future_status::ready) {
        s.last = s.reading.get();
        s.haveLast = s.last.folder == s.folder;
    }
    if (s.diffReading.valid() && s.diffReading.wait_for(0s) == std::future_status::ready) s.diffText = s.diffReading.get();
    if (s.action.valid() && s.action.wait_for(0s) == std::future_status::ready) {
        const std::string why = s.action.get();
        s.note = why.empty() ? s.actionWhat : why;
        s.noteBad = !why.empty();
        s.nextRead = 0.0; // show what it did at once
        log::get("Editor")->info("source control: {}", s.note);
        // The open scene, the zones, the tabs: all of it is the other branch's now, or a Save would write this one's over it.
        if (std::exchange(s.actionChangesFiles, false) && (why.empty() || git::merging(s.folder))) {
            std::string fail;
            if (!reopenEditor(s.folder, &fail)) {
                s.note += " Close the editor and open the game again before you save anything: it still shows the files from before (" + fail + ").";
                s.noteBad = true;
            }
        }
    }
    // Kept code that was opened again: its copy goes once the tab is saved, not before, so a crash in between loses nothing.
    if (s.haveLast && !s.opened.empty() && m_code) {
        const auto unsaved = codeUnsaved(*m_code);
        std::vector<KeptFile> rest = s.last.kept;
        for (auto it = s.opened.begin(); it != s.opened.end();) {
            std::string text;
            const std::string path = *it;
            if (!codeFileText(*m_code, path, &text)) { // closed without saving: it is on the list again
                it = s.opened.erase(it);
                continue;
            }
            if (std::any_of(unsaved.begin(), unsaved.end(), [&](const auto& u) { return u.first == path; })) {
                ++it;
                continue;
            }
            std::error_code ec;
            for (const KeptFile& k : rest)
                if (k.path == path) fs::remove(keptFolder(s.folder) / k.file, ec);
            std::erase_if(rest, [&](const KeptFile& k) { return k.path == path; });
            it = s.opened.erase(it);
        }
        if (rest.size() != s.last.kept.size()) {
            writeKept(s.folder, rest);
            s.last.kept = std::move(rest);
        }
    }
    // Every 15 seconds while the editor is open (T3 Code's pace), at once after an action or a save.
    const double now = gui::time();
    if (!s.reading.valid() && now >= s.nextRead) {
        s.nextRead = now + 15.0;
        s.reading = std::async(std::launch::async, [folderHere = s.folder, ask = s.mayAskGit] { return readNow(folderHere, ask); });
    }
}

void EditorModule::sourceControlRefresh() { sc().nextRead = 0.0; }

EditorModule::SourceSummary EditorModule::sourceControlSummary() const {
    const ScState& s = sc();
    SourceSummary out;
    if (!s.haveLast) return out;
    out.kept = int(s.last.kept.size());
    if (s.last.gitWaits) return out; // not known until Source Control was opened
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

// R54: a switch went ahead at once, and the next Save wrote the old branch's scene over the new one's.
void EditorModule::sourceControlSwitch() {
    ScState& s = sc();
    static constexpr const char* kAsk = "Unsaved changes##branch";
    if (std::exchange(s.ask, false)) {
        s.askWhy.clear();
        if (!m_undo.dirty() && !codeDirty() && unsavedWork().empty()) {
            if (s.askGo) std::exchange(s.askGo, nullptr)();
            return;
        }
        gui::openPopup(kAsk);
    }
    const float unit = gui::fontSize();
    gui::setNextWindowSize(glm::vec2(unit * 34.0f, 0.0f));
    if (!gui::beginPopupModal(kAsk, nullptr, gui::WindowFlags::AlwaysAutoResize)) return;
    std::string what = m_undo.dirty() ? "scene" : "";
    if (codeDirty()) what += what.empty() ? "code" : ", code";
    if (const std::string more = unsavedWork(); !more.empty()) what += (what.empty() ? "" : ", ") + more;
    gui::pushTextWrapPos(unit * 33.0f);
    gui::textWrapped("%s: the editor opens the game again after it. You have unsaved changes (%s).", s.askLabel.c_str(), what.empty() ? "none left" : what.c_str());
    if (!s.askWhy.empty()) gui::textWrapped("Not saved: %s", s.askWhy.c_str());
    gui::popTextWrapPos();
    gui::separator();
    bool go = false;
    if (ui::button(tb::DeviceFloppy, "Save first", "Saves every change on this branch, then goes on. Git still refuses when a saved file differs on the other "
                                                   "branch: commit it then.")) {
        std::string why;
        const bool saved = ((!m_undo.dirty() && unsavedWork().empty()) || save(&why)) && saveAllCode(&why);
        const std::string left = unsavedWork();
        go = saved && left.empty();
        if (!go) s.askWhy = !saved ? why : "save your " + left + " in its own panel first.";
    }
    gui::sameLine();
    if (ui::button(tb::X, "Go on without saving", "The changes since the last save are lost.")) go = true;
    gui::sameLine();
    if (ui::button(tb::ArrowBack, "Cancel", "Stays on this branch.") || gui::isKeyPressed(khy::Key::Escape, false)) {
        s.askGo = nullptr;
        gui::closeCurrentPopup();
    }
    if (go) {
        gui::closeCurrentPopup();
        if (s.askGo) std::exchange(s.askGo, nullptr)();
    }
    gui::endPopup();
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
    if (!s.mayAskGit) {
        s.mayAskGit = true;
        s.nextRead = 0.0;
    }
    if (!s.haveLast || s.last.gitWaits) {
        gui::textDisabled("Reading the project's history...");
        gui::end();
        return;
    }
    const ScRead& r = s.last;
    const bool busy = s.action.valid();
    if (!s.note.empty()) ui::message(s.noteBad ? ui::Colour::Bad : ui::Colour::Good, s.note.c_str());
    // Code that was not saved when the editor closed: open it again as unsaved edits, or let it go. The file itself
    // was never changed.
    if (!r.kept.empty() && ui::section(tb::AlertTriangle, "Not saved when the editor closed", true,
                                       "Edits in the Code view that were not saved when the editor closed. The files themselves are as you last "
                                       "saved them; Open puts the edits back in the Code view, unsaved, so you can look and Save or close.")) {
        int handled = -1;
        bool discard = false;
        for (size_t i = 0; i < r.kept.size(); ++i) {
            const KeptFile& k = r.kept[i];
            gui::pushId(int(i));
            std::error_code ec;
            const std::string shown = fs::relative(k.path, s.folder, ec).generic_string();
            gui::text("%s", (ec || shown.empty() ? k.path : shown).c_str());
            if (!k.when.empty()) {
                gui::sameLine();
                gui::textDisabled("%s", k.when.c_str());
            }
            if (s.opened.count(k.path)) {
                ui::hint("Open in the Code view, not saved yet. This copy goes once you save it.");
                gui::popId();
                continue;
            }
            if (ui::button(tb::Code, "Open", "Open the file in the Code view with the kept edits in it, not yet saved.")) handled = int(i);
            gui::sameLine();
            if (ui::button(tb::Trash, "Discard", "Let these edits go: the file stays as you last saved it.")) { handled = int(i); discard = true; }
            gui::popId();
        }
        if (handled >= 0) {
            const KeptFile k = r.kept[size_t(handled)];
            std::error_code ec;
            const fs::path copy = keptFolder(s.folder) / k.file;
            bool ok = true;
            if (!discard) {
                std::ifstream in(copy, std::ios::binary);
                const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                std::string why;
                ok = in.good() || in.eof();
                ok = ok && openCode(k.path, &why) && m_code && codeSetFileText(*m_code, k.path, text);
                s.note = ok ? "Opened " + fs::path(k.path).filename().string() + " with the kept edits: Save to keep them."
                            : "Could not open " + k.path + (why.empty() ? std::string() : ": " + why);
                s.noteBad = !ok;
                if (ok) s.opened.insert(k.path); // the copy stays until the tab is saved (sourceControlTick)
            }
            if (ok && discard) {
                std::vector<KeptFile> rest = r.kept;
                rest.erase(rest.begin() + handled);
                writeKept(s.folder, rest);
                fs::remove(copy, ec);
                s.last.kept = rest;
            }
        }
        ui::endSection();
    }
    sourceControlSwitch();
    gui::beginDisabled(busy);
    if (r.git.repo && !r.git.prefix.empty()) {
        // A game or demo inside a bigger repository (the engine's): everything below is this folder's part of it.
        const std::string repoName = fs::path(r.git.root).filename().string();
        gui::pushTextWrapPos(0.0f);
        ui::icon(tb::GitMerge, ui::colour(ui::Colour::Info));
        gui::sameLine();
        gui::textWrapped("Part of the %s repository, in %s. Changes, diffs, history and commits here are this folder's only; "
                         "branches and merges are the whole repository's.",
                         repoName.c_str(), r.git.prefix.c_str());
        gui::popTextWrapPos();
    }
    if (r.git.repo && r.git.merging) {
        ui::message(ui::Colour::Warn, "A merge stopped on a conflict: fix the files marked U (both sides changed them), then Commit all finishes it.");
        if (ui::button(tb::ArrowBackUp, "Stop the merge", "Go back to how everything was before the merge started (git merge --abort).")) {
            s.actionWhat = "Stopped the merge: everything is as it was before it.";
            s.actionChangesFiles = true;
            s.action = std::async(std::launch::async, [folder = s.folder] {
                std::string why;
                return git::abortMerge(folder, &why) ? std::string() : why;
            });
        }
    }
    if (r.git.repo) {
        // The branch: switch, or make a new one from here.
        ui::fieldLabel("Branch");
        gui::setNextItemWidth(-1.0f);
        if (gui::beginCombo("##branch", r.git.branch.empty() ? "(no branch)" : r.git.branch.c_str())) {
            for (const std::string& b : r.git.branches)
                if (gui::selectable(b.c_str(), b == r.git.branch) && b != r.git.branch) {
                    s.ask = true;
                    s.askLabel = "Switch to " + b;
                    s.askGo = [&s, b] {
                        s.actionWhat = "Now on " + b + ".";
                        s.actionChangesFiles = true;
                        s.action = std::async(std::launch::async, [folder = s.folder, b] {
                            std::string why;
                            return git::switchBranch(folder, b, &why) ? std::string() : why;
                        });
                    };
                }
            gui::endCombo();
        }
        ui::explain("Branch", "Your line of work. Switching shows the project as that branch has it: the editor asks about unsaved changes first and then opens the game again (Git refuses while changes would be lost: commit first).");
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
        // Merge: take another branch's work into this one (GitHub Desktop's "Merge into current branch").
        if (r.git.branches.size() > 1) {
            if (s.mergeFrom == r.git.branch || std::find(r.git.branches.begin(), r.git.branches.end(), s.mergeFrom) == r.git.branches.end()) s.mergeFrom.clear();
            gui::setNextItemWidth(-(gui::calcTextSize("Merge in").x + fs * 3.2f));
            if (gui::beginCombo("##mergefrom", s.mergeFrom.empty() ? "branch to merge in" : s.mergeFrom.c_str())) {
                for (const std::string& b : r.git.branches)
                    if (b != r.git.branch && gui::selectable(b.c_str(), b == s.mergeFrom)) s.mergeFrom = b;
                gui::endCombo();
            }
            ui::explain("Merge", "Pick a branch whose work should come into the one you are on.");
            gui::sameLine();
            gui::beginDisabled(s.mergeFrom.empty() || r.git.merging);
            if (ui::button(tb::GitMerge, "Merge in", "Take the picked branch's commits into this branch. When both changed the same lines, the files "
                                                      "are marked U: fix them and Commit all, or Stop the merge.")) {
                s.ask = true;
                s.askLabel = "Merge in " + s.mergeFrom;
                s.askGo = [&s, from = s.mergeFrom, into = r.git.branch] {
                    s.actionWhat = "Merged " + from + " into " + into + ".";
                    s.actionChangesFiles = true;
                    s.action = std::async(std::launch::async, [folder = s.folder, from] {
                        std::string why;
                        return git::merge(folder, from, &why) ? std::string() : why;
                    });
                };
            }
            gui::endDisabled();
        }
        gui::separator();
        // Commit: everything, with a message (as GitHub Desktop's one box).
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##message", "What did you change? (the commit message)", s.message);
        const std::string commitLabel = r.git.merging ? std::string("Commit all (finish the merge)") : "Commit all (" + std::to_string(r.git.changes.size()) + ")";
        gui::beginDisabled(r.git.changes.empty() && !r.git.merging);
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
                if (gui::selectable(c.path.c_str(), false, 0, glm::vec2(gui::contentRegionAvail().x - fs * 7.6f, 0.0f)) && c.kind != 'D')
                    openByKind((fs::path(s.folder) / c.path).string()); // a model in Assets, a script in Code (Kees 2026-12-06: an .obj opened as text)
                gui::sameLine();
                const bool open = s.diffPath == c.path;
                if (ui::iconButton(open ? tb::ChevronUp : tb::FileDiff, "diff", open ? "Hide the diff." : "Show what changed in this file (its diff): lines added in green, removed in red.")) {
                    if (open) s.diffPath.clear();
                    else {
                        s.diffPath = c.path;
                        s.diffText = "Reading the diff...";
                        s.diffReading = std::async(std::launch::async, [folder = s.folder, path = c.path] { return git::diff(folder, path); });
                    }
                }
                gui::sameLine();
                if (c.added < 0) gui::textDisabled("binary");
                else {
                    gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "+%d", c.added);
                    gui::sameLine();
                    gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "-%d", c.removed);
                }
                if (s.diffPath == c.path) {
                    const long n = std::count(s.diffText.begin(), s.diffText.end(), '\n');
                    codeBadge(c.path);
                    gui::pushStyleColor(gui::StyleColor::ChildBg, codeBackground());
                    gui::beginChild("##diff", glm::vec2(0.0f, std::clamp(float(n), 3.0f, 18.0f) * gui::textLineHeightWithSpacing() + fs * 0.6f), gui::ChildFlags::Borders,
                                    gui::WindowFlags::HorizontalScrollbar);
                    std::vector<std::string> lines;
                    size_t at = 0;
                    while (at < s.diffText.size()) {
                        size_t end = s.diffText.find('\n', at);
                        if (end == std::string::npos) end = s.diffText.size();
                        std::string line = s.diffText.substr(at, end - at);
                        at = end + 1;
                        // The header lines of git's diff say what the file is; the panel already does.
                        if (line.rfind("diff --git", 0) == 0 || line.rfind("index ", 0) == 0 || line.rfind("--- ", 0) == 0 || line.rfind("+++ ", 0) == 0) continue;
                        lines.push_back(std::move(line));
                    }
                    // The changed lines in the Code view's colours, the + and - in green and red (Kees 2026-12-06).
                    ui::pushFont(ui::font(ui::Font::Code));
                    codeLines(c.path, lines, true);
                    gui::popFont();
                    gui::endChild();
                    gui::popStyleColor();
                }
                gui::popId();
            }
            ui::endSection();
        }
        if (ui::section(tb::History, "History", false, r.git.prefix.empty() ? "The commits on this branch, newest first." : "The commits on this branch that changed this folder, newest first.")) {
            for (const git::Commit& c : r.git.log) {
                gui::textUnformatted(c.message.c_str());
                gui::textDisabled("%s  %s  %.8s", c.when.c_str(), c.author.c_str(), c.id.c_str());
            }
            ui::endSection();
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
            ui::endSection();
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
    const ScState& s = sc();
    if (s.folder.empty()) return;
    // Code edits not saved: kept beside the project (never written into the files), shown on the next open.
    if (m_code) {
        const auto unsaved = codeUnsaved(*m_code);
        std::vector<KeptFile> kept = readKept(s.folder);
        std::error_code ec;
        const fs::path folder = keptFolder(s.folder);
        char when[32] = {};
        const std::time_t t = std::time(nullptr); // determinism: ok (the date shown with a kept file)
        if (const std::tm* tm = std::localtime(&t)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", tm);
        int n = 0;
        for (const auto& [path, text] : unsaved) {
            if (fs::relative(path, s.folder, ec).generic_string().rfind("..", 0) == 0 || ec) continue; // outside the project
            if (!isolation::makeFolders(folder, ec)) break;
            kept.erase(std::remove_if(kept.begin(), kept.end(), [&](const KeptFile& k) { return k.path == path; }), kept.end());
            const std::string file = std::to_string(std::time(nullptr)) + "-" + std::to_string(n++) + "-" + fs::path(path).filename().string(); // determinism: ok (a kept file's name)
            isolation::ofstream out(folder / file, std::ios::binary);
            out << text;
            if (out) kept.push_back({ path, file, when });
        }
        if (!unsaved.empty()) {
            writeKept(s.folder, kept);
            log::get("Editor")->info("source control: kept unsaved edits of {} file(s) for the next open", unsaved.size());
        }
    }
    // Git off: one restore point of the project as the session left it, so the next session can show and undo it.
    if (s.haveLast && (s.last.git.repo || s.last.gitWaits)) return;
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

} // namespace khy
