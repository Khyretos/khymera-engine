// The Project Health and History panels (task 233, docs/PROJECT_REGISTRY.md).
//
// Project Health shows what the Project Analyzer found, in plain words, each finding a row that goes to the
// file on its line. History is time travel for one file: every version the editor kept when it saved
// ("before save"), with a button that puts the file back as it was. Restoring is one undo step (Edit > Undo
// puts the newer text back), and the panel says in plain words that git stays the real backup.
#include "kke/RuntimeFolder.h"
#include "kke/modules/EditorModule.h"

#include "EditorCode.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/ProjectHealth.h"
#include "kke/ProjectHistory.h"
#include "kke/ProjectRegistry.h"
#include "kke/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace kke {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

std::string folderOf(Application* app) {
    // The open project first (the editor may have no game scripts module of its own), else the running game's folder.
    if (const fs::path open = currentProjectFolder(); !open.empty()) return open.string();
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->gameFolder() : std::string();
}

bool readText(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool writeText(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    return bool(out);
}

// "2026-11-25T00:12:03Z" -> "2026-11-25 00:12:03"
std::string niceTime(std::string t) {
    for (char& c : t)
        if (c == 'T') c = ' ';
    if (!t.empty() && t.back() == 'Z') t.pop_back();
    return t;
}

struct HealthState {
    project::HealthReport report;
    std::string folder;
    bool have = false;
    bool fixIds = true;
    char filter[96] = {};
};

struct HistoryState {
    std::string folder;
    std::string file;                       // the file whose versions show ("" = the project's event list)
    std::vector<project::snapshots::Version> versions;
    std::vector<nlohmann::json> events;
    std::string note;
    int shownFor = -1;
    bool dirtyList = true;
    char filter[96] = {};
    int selected = -1;
};

HealthState& health() {
    static HealthState s;
    return s;
}
HistoryState& history() {
    static HistoryState s;
    return s;
}

ui::Colour severityColour(Severity s) {
    return s == Severity::Error ? ui::Colour::Bad : s == Severity::Warning ? ui::Colour::Warn : ui::Colour::Info;
}

} // namespace

// ---------------------------------------------------------------------------------------------- Project Health

void EditorModule::showHealth() {
    openView(Workspace::Scene);
    m_showHealth = true;
    focusWindow(editor_windows::kHealth);
    health().have = false; // read again when it opens
}

void EditorModule::healthPanel() {
    if (!m_showHealth) return;
    const std::string title = std::string(ui::utf8(tb::HeartRateMonitor).s) + "  Project Health" + editor_windows::kHealth;
    if (!gui::begin(title.c_str(), &m_showHealth)) {
        gui::end();
        return;
    }
    HealthState& h = health();
    const std::string folder = folderOf(m_app);
    if (folder.empty()) {
        ui::emptyState(tb::FolderOff, "No project folder", "This game has no scripts module, so there is no project folder to check.");
        gui::end();
        return;
    }
    auto run = [&](bool fix) {
        project::HealthOptions options;
        options.fix = fix;
        h.report = project::analyze(folder, options);
        std::stable_sort(h.report.findings.begin(), h.report.findings.end(), [](const Diagnostic& a, const Diagnostic& b) {
            return int(a.severity) < int(b.severity); // errors first, then warnings, then notes
        });
        h.folder = folder;
        h.have = true;
    };
    if (!h.have || h.folder != folder) run(false); // looking never changes the folder

    if (ui::button(tb::Refresh, "Check again", "Look over the project folder again (reads only, changes nothing).")) run(false);
    gui::sameLine();
    if (ui::button(tb::Wand, "Fix ids", "Give every asset that has no id its id file (a .meta beside it) and the project its id. Nothing else changes."))
        run(true);
    gui::sameLine();
    if (ui::button(tb::FileText, "Open report", "Open the written report (.kke/health.md) in the Code tab.")) {
        const fs::path md = project::kkeDir(folder) / "health.md";
        if (fs::exists(md)) openCode(md.string());
        else m_status = "No report yet: Check again writes it when the project has a .kke folder (Fix ids makes it).";
    }
    gui::sameLine();
    ui::icon(tb::Filter, ui::colour(ui::Colour::Muted));
    gui::sameLine();
    ui::fillNext();
    gui::inputTextWithHint("##healthfilter", "Filter (code, text, file)", h.filter, sizeof h.filter);
    ui::explain("Filter", "Show only the findings whose code, message or file has this text in it (any case).");

    const project::HealthReport& r = h.report;
    ui::message(r.healthy() ? ui::Colour::Good : r.errors() ? ui::Colour::Bad : ui::Colour::Warn,
                r.healthy() ? "No errors and no warnings."
                            : (std::to_string(r.errors()) + " error(s) and " + std::to_string(r.warnings()) + " warning(s). Click a row to open the file.").c_str());
    ui::hintf("%s: %d assets (%.1f MB).%s", r.project.c_str(), r.assets, double(r.assetBytes) / 1048576.0,
             r.projectId.empty() ? " This project has no id yet (Fix ids)." : " It has an id, so its history and ids stay with it.");

    std::string want;
    for (const char* c = h.filter; *c; ++c) want += char(std::tolower(static_cast<unsigned char>(*c)));

    const int flags = gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::Resizable | gui::TableFlags::SizingStretchProp | gui::TableFlags::BordersInnerV;
    if (gui::beginTable("health", 4, flags)) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("##sev", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 1.4f);
        gui::tableSetupColumn("Code", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 3.5f);
        gui::tableSetupColumn("What was found", gui::TableColumnFlags::WidthStretch, 6.0f);
        gui::tableSetupColumn("Where", gui::TableColumnFlags::WidthStretch, 2.0f);
        gui::tableHeadersRow();
        int shown = 0;
        for (size_t i = 0; i < r.findings.size(); ++i) {
            const Diagnostic& d = r.findings[i];
            if (!want.empty()) {
                std::string hay = d.code + " " + d.message + " " + d.file;
                for (char& c : hay) c = char(std::tolower(static_cast<unsigned char>(c)));
                if (hay.find(want) == std::string::npos) continue;
            }
            ++shown;
            gui::tableNextRow();
            gui::pushId(int(i));
            gui::tableNextColumn();
            ui::icon(d.severity == Severity::Error ? tb::CircleX : d.severity == Severity::Warning ? tb::AlertTriangle : tb::InfoCircle,
                     ui::colour(severityColour(d.severity)));
            gui::tableNextColumn();
            gui::textUnformatted(d.code.c_str());
            gui::tableNextColumn();
            const std::string tip = std::string(project::codeTip(d.code)) + (d.file.empty() ? "" : " Click to open the file on its line.");
            const bool go = ui::wrappedRow(d.message.c_str());
            ui::explain(d.code.c_str(), tip.c_str());
            gui::tableNextColumn();
            if (!d.file.empty()) {
                const std::string where = d.file + (d.range.line ? ":" + std::to_string(d.range.line) : std::string());
                gui::textUnformatted(where.c_str());
            }
            if (go && !d.file.empty()) {
                const std::string abs = (fs::path(folder) / d.file).string();
                if (openCode(abs)) codeGoTo(code(), abs, d.range.line, d.range.col);
            }
            gui::popId();
        }
        if (shown == 0) {
            gui::tableNextRow();
            gui::tableNextColumn();
            gui::tableNextColumn();
            gui::tableNextColumn();
            gui::textUnformatted(r.findings.empty() ? "Nothing to list." : "Nothing matches the filter.");
        }
        gui::endTable();
    }
    gui::end();
}

// -------------------------------------------------------------------------------------------------- History

void EditorModule::showHistory(const std::string& relative) {
    openView(Workspace::Scene);
    m_showHistory = true;
    focusWindow(editor_windows::kHistory);
    HistoryState& s = history();
    s.file = relative;
    s.dirtyList = true;
}

void EditorModule::historyPanel() {
    if (!m_showHistory) return;
    const std::string title = std::string(ui::utf8(tb::History).s) + "  History" + editor_windows::kHistory;
    if (!gui::begin(title.c_str(), &m_showHistory)) {
        gui::end();
        return;
    }
    HistoryState& s = history();
    const std::string folder = folderOf(m_app);
    if (folder.empty()) {
        ui::emptyState(tb::FolderOff, "No project folder", "This game has no scripts module, so there is no project folder with a history.");
        gui::end();
        return;
    }
    if (s.folder != folder) {
        s.folder = folder;
        s.dirtyList = true;
        s.file.clear();
    }
    // The file shown follows the Code tab's current file unless one was picked.
    if (s.file.empty()) {
        if (const std::string cur = currentCodeFile(); !cur.empty()) {
            std::error_code ec;
            const std::string rel = fs::relative(cur, folder, ec).generic_string();
            if (!ec && !rel.empty() && rel.rfind("..", 0) != 0) {
                s.file = rel;
                s.dirtyList = true;
            }
        }
    }
    if (s.dirtyList) {
        s.versions = s.file.empty() ? std::vector<project::snapshots::Version>{} : project::snapshots::versions(folder, s.file);
        std::reverse(s.versions.begin(), s.versions.end()); // newest first
        s.events = project::readHistory(folder, 200);
        std::reverse(s.events.begin(), s.events.end());
        s.selected = -1;
        s.dirtyList = false;
    }

    ui::message(ui::Colour::Info, "Git stays your real backup. This list is a safety net: the versions the editor kept each time you saved a script, level or data file. "
                                  "Commit to git as usual; history here is not a replacement and is not copied by git (.kke/snapshots is ignored).");
    if (ui::button(tb::Refresh, "Refresh", "Read the list again.")) s.dirtyList = true;
    gui::sameLine();
    if (ui::button(tb::Camera, "Keep a version now", "Keep the picked file as it is now, so it can be restored later. Saving keeps one automatically.")) {
        if (s.file.empty()) m_status = "Pick a file first (open it in the Code tab).";
        else if (project::snapshots::keep(folder, s.file, "kept by hand")) m_status = "Kept a version of " + s.file + ".";
        else m_status = "Nothing new to keep: " + s.file + " is the same as its last kept version (or is not a text file).";
        s.dirtyList = true;
    }
    gui::sameLine();
    gui::textDisabled("File:");
    gui::sameLine();
    ui::fillNext();
    char buf[260];
    std::snprintf(buf, sizeof buf, "%s", s.file.c_str());
    if (gui::inputTextWithHint("##historyfile", "assets-relative path, e.g. scripts/main.lua", buf, sizeof buf)) {
        s.file = buf;
        s.dirtyList = true;
    }
    ui::explain("File", "The file whose kept versions are listed: its path inside the project. It follows the file open in the Code tab.");

    if (s.file.empty()) {
        ui::emptyState(tb::History, "No file picked", "Open a script in the Code tab, or type its path above, to see the versions kept of it.");
    } else if (s.versions.empty()) {
        ui::emptyState(tb::History, "No kept versions yet", "A version is kept each time you save this file from the editor. Save it once, or press Keep a version now.");
    } else {
        const int flags = gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp | gui::TableFlags::BordersInnerV;
        const float h = std::max(gui::fontSize() * 8.0f, gui::contentRegionAvail().y * 0.55f);
        if (gui::beginTable("versions", 4, flags, glm::vec2(0.0f, h))) {
            gui::tableSetupScrollFreeze(0, 1);
            gui::tableSetupColumn("When", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 12.0f);
            gui::tableSetupColumn("Why kept", gui::TableColumnFlags::WidthStretch, 2.0f);
            gui::tableSetupColumn("Size", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 5.0f);
            gui::tableSetupColumn("##restore", gui::TableColumnFlags::WidthFixed, gui::fontSize() * 9.0f);
            gui::tableHeadersRow();
            for (size_t i = 0; i < s.versions.size(); ++i) {
                const project::snapshots::Version& v = s.versions[i];
                gui::tableNextRow();
                gui::pushId(int(i));
                gui::tableNextColumn();
                if (gui::selectable(niceTime(v.time).c_str(), s.selected == int(i), gui::SelectableFlags::SpanAllColumns)) s.selected = int(i);
                ui::explain("Version", "Click to pick it; Restore puts the file back as it was then.");
                gui::tableNextColumn();
                gui::textUnformatted(v.why.c_str());
                gui::tableNextColumn();
                char sz[32];
                std::snprintf(sz, sizeof sz, "%.1f kB", double(v.size) / 1024.0);
                gui::textUnformatted(sz);
                gui::tableNextColumn();
                if (ui::button(tb::ArrowBackUp, "Restore", "Put this file back as it was in this version. The text it has now is kept first, and Edit > Undo brings it back.")) {
                    restoreVersion(v);
                    s.dirtyList = true;
                }
                gui::popId();
            }
            gui::endTable();
        }
    }
    ui::gap();
    if (ui::section(tb::ListDetails, "Project events", false, "What the editor and the tools did to this project, newest first (.kke/history.jsonl).")) {
        for (const nlohmann::json& e : s.events) {
            const std::string line = niceTime(e.value("t", std::string())) + "  " + e.value("event", std::string());
            gui::textUnformatted(line.c_str());
        }
        if (s.events.empty()) ui::hint("Nothing logged yet.");
        ui::endSection();
    }
    gui::end();
}

// Steps for KKE_EDITOR_RUN (pictures and tests): "health.open=H030" does what a click on the first finding with that code does;
// "history.file=scripts/main.lua" picks the file; "history.restore=1" restores its second newest kept version (0 = newest).
bool EditorModule::projectStep(const std::string& id) {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return false;
    if (id.rfind("health.open=", 0) == 0) {
        HealthState& h = health();
        if (!h.have || h.folder != folder) {
            h.report = project::analyze(folder, {});
            h.folder = folder;
            h.have = true;
        }
        for (const Diagnostic& d : h.report.findings) {
            if (d.code != id.substr(12) || d.file.empty()) continue;
            const std::string abs = (fs::path(folder) / d.file).string();
            if (!openCode(abs)) return false;
            codeGoTo(code(), abs, d.range.line, d.range.col);
            return true;
        }
        return false;
    }
    if (id.rfind("history.file=", 0) == 0) {
        showHistory(id.substr(13));
        return true;
    }
    if (id.rfind("history.restore=", 0) == 0) {
        std::vector<project::snapshots::Version> v = project::snapshots::versions(folder, history().file);
        std::reverse(v.begin(), v.end());
        const size_t n = size_t(std::atoi(id.c_str() + 16));
        if (n >= v.size()) return false;
        history().dirtyList = true;
        return restoreVersion(v[n]);
    }
    return false;
}

// One restore = one undo step: undo writes the text the file had, redo writes the restored text.
bool EditorModule::restoreVersion(const project::snapshots::Version& v) {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return false;
    const fs::path file = fs::path(folder) / v.path;
    std::string before, after, why;
    if (!project::snapshots::contentOf(folder, v, after)) {
        m_status = "That version's text is gone from .kke/snapshots, so it cannot be restored.";
        return false;
    }
    readText(file, before);
    if (!project::snapshots::restore(folder, v, &why)) {
        m_status = "Not restored: " + why;
        return false;
    }
    const std::string rel = v.path;
    auto put = [folder, rel](const std::string& text, const char* why2) {
        const fs::path f = fs::path(folder) / rel;
        project::snapshots::keep(folder, rel, why2);
        writeText(f, text);
    };
    m_undo.push({ "Restore " + rel, [put, before] { put(before, "before undo restore"); }, [put, after] { put(after, "before redo restore"); } });
    m_status = "Restored " + rel + " to the version of " + niceTime(v.time) + ". Edit > Undo puts the newer text back.";
    return true;
}

} // namespace kke
