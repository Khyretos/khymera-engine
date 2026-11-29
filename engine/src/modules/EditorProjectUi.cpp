// The Project Health and History panels (task 233, docs/PROJECT_REGISTRY.md).
//
// Project Health shows what the Project Analyzer found, in plain words, each finding a row that goes to the
// file on its line. History is time travel for one file: every version the editor kept when it saved
// ("before save"), with a button that puts the file back as it was. Restoring is one undo step (Edit > Undo
// puts the newer text back), and the panel says in plain words that git stays the real backup.
#include "khy/Isolation.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/EditorModule.h"

#include "EditorCode.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/AssetIds.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ProjectConvert.h"
#include "khy/ProjectHealth.h"
#include "khy/ProjectHistory.h"
#include "khy/ProjectRegistry.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

std::string folderOf(Application* app) {
    // The open project first (the editor may have no game scripts module of its own), else the running game's folder.
    if (const fs::path open = currentProjectFolder(); !open.empty()) return open.string();
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->projectFolder() : std::string();
}

bool readText(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool writeText(const fs::path& p, const std::string& text) {
    khy::isolation::ofstream out(p, std::ios::binary | std::ios::trunc);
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

// The id files Fix ids can touch: every .meta beside an asset and the small files of .khy (not its snapshots), by path and text.
using FileTexts = std::map<std::string, std::string>;

FileTexts idFilesOf(const fs::path& folder) {
    FileTexts out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec)) {
            if (name == "snapshots" || (name != ".khy" && assetids::skipFolder(name))) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = fs::relative(it->path(), folder, ec).generic_string();
        const bool meta = name.size() > 5 && name.compare(name.size() - 5, 5, ".meta") == 0;
        if (!meta && rel.rfind(".khy/", 0) != 0) continue;
        if (!it->is_regular_file(ec) || fs::file_size(it->path(), ec) > 256 * 1024) continue;
        std::string text;
        if (readText(it->path(), text)) out[rel] = text;
    }
    return out;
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
    std::vector<project::snapshots::LostPart> lost;       // things the picked JSON file had and has no more
    std::vector<project::snapshots::LostPart> changed;    // things it still has but a kept version had differently (moved)
    std::vector<project::snapshots::Point> points;        // restore points, newest first
    std::vector<nlohmann::json> events;
    char pointLabel[96] = {};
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

// The old-name offer (oldNamePopup): what the open project still says with kke, and the last conversion.
struct OldNameState {
    std::string folder;     // the folder last looked over ("" = not yet)
    project::OldNames found;
    bool done = false;      // the last Convert went through: the popup shows what changed
    std::string error;
    std::shared_ptr<project::ConvertResult> result;
};

OldNameState& oldNames() {
    static OldNameState s;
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
    if (ui::button(tb::Wand, "Fix ids", "Give every asset that has no id its id file (a .meta beside it) and the project its id. Nothing else changes. One Undo takes it all back."))
        fixProjectIds();
    gui::sameLine();
    if (ui::button(tb::FileText, "Open report", "Open the written report (.khy/health.md) in the Code tab.")) {
        const fs::path md = project::khyDir(folder) / "health.md";
        if (fs::exists(md)) openCode(md.string());
        else m_status = "No report yet: Check again writes it when the project has a .khy folder (Fix ids makes it).";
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
            // A picture, model or sound is not text: the Code tab cannot show it, so the row says where it is instead.
            std::string ext = fs::path(d.file).extension().string();
            for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
            static const char* const kText[] = { ".lua", ".json", ".yaml", ".yml", ".md", ".txt", ".rml", ".rcss", ".glsl", ".vert", ".frag", ".comp", ".cpp", ".h", ".hpp", ".cmake", ".csv", ".toml", ".xml", ".ini", ".cfg", ".tmx", ".tsx", ".khy", ".meta", "" };
            const bool isText = std::any_of(std::begin(kText), std::end(kText), [&](const char* t) { return ext == t; });
            const std::string tip = std::string(project::codeTip(d.code)) + (d.file.empty() ? "" : isText ? " Click to open the file on its line." : " It is not a text file, so click only says where it is in the status bar.");
            const bool go = ui::wrappedRow(d.message.c_str());
            ui::explain(d.code.c_str(), tip.c_str());
            gui::tableNextColumn();
            if (!d.file.empty()) {
                const std::string where = d.file + (d.range.line ? ":" + std::to_string(d.range.line) : std::string());
                gui::textUnformatted(where.c_str());
            }
            if (go && !d.file.empty() && !isText) {
                m_status = d.file + " is a picture, model or sound (not text), so the Code tab does not open it. It is in the project's assets.";
            } else if (go && !d.file.empty()) {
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

// ------------------------------------------------------------------------------- Convert to Khymera (khy)

// A project made before the engine was renamed calls kke.* and stops working: offer the conversion once when it
// opens (and from File > Convert to Khymera (khy)...). Nothing changes until Convert is pressed.
void EditorModule::oldNamePopup() {
    static const char* const kTitle = "Convert to Khymera (khy)###oldname";
    OldNameState& o = oldNames();
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return;
    bool open = false;
    if (o.folder != folder) {
        o = OldNameState();
        o.folder = folder;
        o.found = project::findOldEngineName(folder);
        if (o.found.any()) {
            open = true;
            log::get("Editor")->warn("{} still uses the engine's old name (kke) in {} place(s); File > Convert to Khymera (khy) offers to change it",
                                     folder, o.found.hits);
        }
    }
    if (m_oldNameAsked) {
        m_oldNameAsked = false;
        o.found = project::findOldEngineName(folder);
        o.done = false;
        o.error.clear();
        open = true;
    }
    if (open) gui::openPopup(kTitle); // by itself only once per project folder; the menu item shows it again

    const float fs = gui::fontSize();
    const gui::Viewport* vp = gui::mainViewport();
    gui::setNextWindowPos(vp->pos + vp->size * 0.5f, gui::Cond::Appearing, glm::vec2(0.5f));
    gui::setNextWindowSize(glm::vec2(std::min(fs * 34.0f, vp->size.x - 2.0f * fs), 0.0f), gui::Cond::Always);
    if (!gui::beginPopupModal(kTitle, nullptr, gui::WindowFlags::AlwaysAutoResize | gui::WindowFlags::NoSavedSettings)) return;

    const project::OldNames& shown = o.done && o.result ? o.result->changed : o.found;
    auto list = [&] {
        const float rows = float(shown.files.size() + shown.renames.size());
        gui::beginChild("##oldnamefiles", glm::vec2(0.0f, std::min(rows, 10.0f) * gui::frameHeightWithSpacing() + fs * 0.5f), gui::ChildFlags::Borders);
        for (const project::OldNameFile& f : shown.files) {
            gui::textUnformatted(f.file.c_str());
            gui::sameLine();
            gui::textDisabled("%d place%s", f.hits, f.hits == 1 ? "" : "s");
        }
        for (const auto& [from, to] : shown.renames) {
            gui::textUnformatted(from.c_str());
            gui::sameLine();
            gui::textDisabled("renamed to");
            gui::sameLine();
            gui::textUnformatted(fs::path(to).filename().string().c_str());
        }
        gui::endChild();
    };
    const std::string counts = std::to_string(shown.hits) + " place" + (shown.hits == 1 ? "" : "s") + " in " + std::to_string(shown.files.size()) + " file" +
                               (shown.files.size() == 1 ? "" : "s") +
                               (shown.renames.empty() ? std::string() : ", and " + std::to_string(shown.renames.size()) + " name" + (shown.renames.size() == 1 ? "" : "s"));
    if (o.done) {
        ui::message(ui::Colour::Good, ("Converted: " + counts + ". The scripts were loaded again.").c_str());
        list();
        gui::textWrapped("The files as they were are in %s. Edit > Undo puts them all back in one step.", o.result ? o.result->backup.string().c_str() : "");
        ui::gap();
        if (ui::button(tb::X, "Close", "Closes this window (Esc).") || gui::isKeyPressed(Key::Escape, false)) gui::closeCurrentPopup();
        gui::endPopup();
        return;
    }
    if (!shown.any()) {
        ui::message(ui::Colour::Good, "This project already uses the engine's new name (khy): there is nothing to convert.");
        ui::gap();
        if (ui::button(tb::X, "Close", "Closes this window (Esc).") || gui::isKeyPressed(Key::Escape, false)) gui::closeCurrentPopup();
        gui::endPopup();
        return;
    }
    ui::pushFont(ui::Font::Heading);
    gui::textUnformatted("This project uses the engine's old name");
    gui::popFont();
    gui::textWrapped("The engine is called Khymera now, and its Lua calls are khy.* (they were kke.*). This project still says kke in %s, "
                     "so those scripts stop with an error.",
                     counts.c_str());
    list();
    gui::textWrapped("Convert changes kke to khy (and KKE to KHY) the same way the engine's own files were changed; words that only contain "
                     "the letters, like Dutch words, stay. Each changed file is copied first, as it was, into the project's .khy/before-khy folder.");
    if (!o.error.empty()) ui::message(ui::Colour::Bad, o.error.c_str());
    ui::gap();
    ui::pushIconTint(ui::colour(ui::Colour::Orange));
    const bool convert = ui::button(tb::Wand, "Convert to Khymera (khy)", "Changes the files listed above, keeps their originals, and loads the scripts again. Edit > Undo puts them back.");
    ui::popIconTint();
    gui::sameLine();
    if (ui::button(tb::X, "Not now", "Changes nothing. File > Convert to Khymera (khy)... shows this again.") || gui::isKeyPressed(Key::Escape, false)) gui::closeCurrentPopup();
    if (convert) {
        auto result = std::make_shared<project::ConvertResult>(project::convertOldEngineName(folder));
        if (!result->ok) {
            o.error = "Not converted: " + result->error;
            log::get("Editor")->warn("{}", o.error);
        } else {
            o.done = true;
            o.result = result;
            o.found = project::OldNames();
            auto reload = [this] {
                if (auto* scripts = m_app->getModule<ScriptModule>()) {
                    scripts->syncDataFiles();
                    scripts->reloadAll();
                }
            };
            reload();
            log::get("Editor")->info("converted {} to khy: {} place(s) in {} file(s), {} renamed; originals in {}", folder, result->changed.hits,
                                     result->changed.files.size(), result->changed.renames.size(), result->backup.string());
            m_status = "Converted the project to khy (" + counts + "). Edit > Undo puts it back.";
            m_undo.push({ "Convert to Khymera (khy)",
                          [folder, result, reload, this] {
                              std::string why;
                              if (project::undoConvertOldEngineName(folder, *result, &why)) {
                                  m_status = "The project is back as it was before the conversion (kke).";
                              } else {
                                  m_status = "Couldn't undo the conversion: " + why + ". The originals are in " + result->backup.string();
                              }
                              reload();
                          },
                          [folder, result, reload, this] {
                              *result = project::convertOldEngineName(folder);
                              m_status = result->ok ? "Converted the project to khy again." : "Couldn't convert again: " + result->error;
                              reload();
                          } });
        }
    }
    gui::endPopup();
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
        s.lost = s.file.empty() ? std::vector<project::snapshots::LostPart>{} : project::snapshots::lostParts(folder, s.file);
        s.changed = s.file.empty() ? std::vector<project::snapshots::LostPart>{} : project::snapshots::changedParts(folder, s.file);
        s.points = project::snapshots::points(folder);
        std::reverse(s.points.begin(), s.points.end());
        s.events = project::readHistory(folder, 200);
        std::reverse(s.events.begin(), s.events.end());
        s.selected = -1;
        s.dirtyList = false;
    }

    ui::message(ui::Colour::Info, "Git stays your real backup. This list is a safety net: the versions the editor kept each time you saved a script, level or data file. "
                                  "Commit to git as usual; history here is not a replacement and is not copied by git (.khy/snapshots is ignored).");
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

    if (!s.lost.empty() && ui::section(tb::ArrowBackUp, "Things this file lost", true, "Things (a placed model, a light) the file had in a kept version and has no more. Bring back puts just that one thing back; the rest of the file stays.")) {
        for (size_t i = 0; i < s.lost.size(); ++i) {
            gui::pushId(int(i) + 5000);
            gui::textUnformatted(s.lost[i].pointer.c_str());
            gui::sameLine();
            gui::textDisabled("%s", ("last seen " + niceTime(s.lost[i].time)).c_str());
            gui::sameLine();
            if (ui::button(tb::ArrowBackUp, "Bring back", "Put this one thing back into the file. Edit > Undo takes it out again.")) {
                restoreThing(s.file, s.lost[i].pointer);
                s.dirtyList = true;
            }
            gui::popId();
        }
        ui::endSection();
    }
    ui::gap();
    if (ui::section(tb::Camera, "Restore points", true, "A restore point keeps every text file of the project as it is now. Putting the project back to one restores the files that changed or went missing; files made since stay.")) {
        ui::fillNext();
        gui::inputTextWithHint("##pointlabel", "name it, e.g. before the big change", s.pointLabel, sizeof s.pointLabel);
        ui::explain("Name", "What this restore point is for. Optional.");
        if (ui::button(tb::Camera, "Save a restore point", "Keep every text file of the project now, under this name.")) {
            const std::string id = project::snapshots::takePoint(folder, s.pointLabel);
            m_status = id.empty() ? "Could not keep a restore point (is the folder writable?)." : "Saved restore point " + id + ".";
            s.pointLabel[0] = 0;
            s.dirtyList = true;
        }
        if (s.points.empty()) ui::hint("No restore points yet.");
        for (size_t i = 0; i < s.points.size(); ++i) {
            const project::snapshots::Point& p = s.points[i];
            gui::pushId(int(i) + 9000);
            project::snapshots::PointDiff d;
            const bool ok = project::snapshots::diffPoint(folder, p.id, d);
            const std::string line = niceTime(p.time) + "  " + (p.label.empty() ? std::string("(no name)") : p.label) + "  -  " + std::to_string(p.files) + " files";
            gui::textUnformatted(line.c_str());
            gui::sameLine();
            gui::textDisabled("%s", ok ? (std::to_string(d.changed.size()) + " changed, " + std::to_string(d.missing.size()) + " missing since").c_str() : "cannot read");
            gui::sameLine();
            if (ui::button(tb::ArrowBackUp, "Put the project back", "Restore the files that changed or went missing since this point. Each file is kept first, and Edit > Undo puts them all back as they are now.")) {
                restoreProjectPoint(p.id);
                s.dirtyList = true;
            }
            gui::popId();
        }
        ui::endSection();
    }
    if (!s.changed.empty() && ui::section(tb::ArrowBackUp, "Things this file changed", true, "Things (a placed model, a light) the file still has but had differently in a kept version, for example a model that was moved. Put back as it was restores just that one thing; the rest of the file stays.")) {
        for (size_t i = 0; i < s.changed.size(); ++i) {
            gui::pushId(int(i) + 9000);
            gui::textUnformatted(s.changed[i].pointer.c_str());
            gui::sameLine();
            gui::textDisabled("%s", ("different since " + niceTime(s.changed[i].time)).c_str());
            gui::sameLine();
            if (ui::button(tb::ArrowBackUp, "Put back as it was", "Put this one thing back the way it was in that version (its place, its settings). The rest of the file stays. Edit > Undo changes it again.")) {
                restoreThing(s.file, s.changed[i].pointer, s.changed[i].time);
                s.dirtyList = true;
            }
            gui::popId();
        }
        ui::endSection();
    }
    ui::gap();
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
                if (gui::selectable(niceTime(v.time).c_str(), s.selected == int(i), gui::SelectableFlags::SpanAllColumns | gui::SelectableFlags::AllowOverlap)) s.selected = int(i);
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
    if (ui::section(tb::ListDetails, "Project events", false, "What the editor and the tools did to this project, newest first (.khy/history.jsonl).")) {
        for (const nlohmann::json& e : s.events) {
            const std::string line = niceTime(e.value("t", std::string())) + "  " + e.value("event", std::string());
            gui::textUnformatted(line.c_str());
        }
        if (s.events.empty()) ui::hint("Nothing logged yet.");
        ui::endSection();
    }
    gui::end();
}

// Fix ids: the ids written, as one undo step.
void EditorModule::fixProjectIds() {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return;
    HealthState& h = health();
    {
        const FileTexts before = idFilesOf(folder);
        project::HealthOptions options;
        options.fix = true;
        h.report = project::analyze(folder, options);
        std::stable_sort(h.report.findings.begin(), h.report.findings.end(), [](const Diagnostic& x, const Diagnostic& y) { return int(x.severity) < int(y.severity); });
        h.folder = folder;
        h.have = true;
        const FileTexts after = idFilesOf(folder);
        size_t changed = 0;
        for (const auto& [rel, text] : after) {
            const auto was = before.find(rel);
            if (was == before.end() || was->second != text) ++changed;
        }
        if (changed > 0) {
            // history.jsonl and the registry grow as a side effect; the undo restores the id files only
            auto put = [folder](const FileTexts& from, const FileTexts& other) {
                for (const auto& [rel, text] : from) writeText(fs::path(folder) / rel, text);
                for (const auto& [rel, text] : other) { // made by the fix: not in the state we go back to
                    if (from.count(rel)) continue;
                    std::error_code ec;
                    if (khy::isolation::checkWrite(fs::path(folder) / rel)) fs::remove(fs::path(folder) / rel, ec);
                }
                health().have = false; // the panel reads the folder again
            };
            m_undo.push({ "Fix ids", [put, before, after] { put(before, after); }, [put, before, after] { put(after, before); } });
            m_status = "Gave " + std::to_string(changed) + " file(s) their id. Edit > Undo takes them all back in one step.";
        }
    }
}

// Steps for KHY_EDITOR_RUN (pictures and tests): "health.open=H030" does what a click on the first finding with that code does;
// "history.file=scripts/main.lua" picks the file; "history.restore=1" restores its second newest kept version (0 = newest);
// "history.point=name" saves a restore point, "history.restorepoint=0" puts the project back to the newest one, "history.bringback=0" brings the
// first thing the picked file lost back.
bool EditorModule::projectStep(const std::string& id) {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return false;
    if (id == "health.fixids") {
        fixProjectIds();
        return true;
    }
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
    if (id.rfind("history.point=", 0) == 0) {
        const bool ok = !project::snapshots::takePoint(folder, id.substr(14)).empty();
        history().dirtyList = true;
        return ok;
    }
    if (id.rfind("history.restorepoint=", 0) == 0) { // 0 = the newest point
        std::vector<project::snapshots::Point> p = project::snapshots::points(folder);
        std::reverse(p.begin(), p.end());
        const size_t n = size_t(std::atoi(id.c_str() + 21));
        history().dirtyList = true;
        return n < p.size() && restoreProjectPoint(p[n].id);
    }
    if (id.rfind("history.bringback=", 0) == 0) { // 0 = the first thing the picked file lost
        const std::vector<project::snapshots::LostPart> l = project::snapshots::lostParts(folder, history().file);
        const size_t n = size_t(std::atoi(id.c_str() + 18));
        history().dirtyList = true;
        return n < l.size() && restoreThing(history().file, l[n].pointer);
    }
    if (id.rfind("history.putback=", 0) == 0) { // 0 = the first thing the picked file changed
        const std::vector<project::snapshots::LostPart> c = project::snapshots::changedParts(folder, history().file);
        const size_t n = size_t(std::atoi(id.c_str() + 16));
        history().dirtyList = true;
        return n < c.size() && restoreThing(history().file, c[n].pointer, c[n].time);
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
        m_status = "That version's text is gone from .khy/snapshots, so it cannot be restored.";
        return false;
    }
    readText(file, before);
    if (!project::snapshots::restore(folder, v, &why)) {
        m_status = "Not restored: " + why;
        return false;
    }
    const std::string rel = v.path;
    syncSceneFiles();
    auto put = [this, folder, rel](const std::string& text, const char* why2) {
        const fs::path f = fs::path(folder) / rel;
        project::snapshots::keep(folder, rel, why2);
        writeText(f, text);
        syncSceneFiles();
    };
    m_undo.push({ "Restore " + rel, [put, before] { put(before, "before undo restore"); }, [put, after] { put(after, "before redo restore"); } });
    m_status = "Restored " + rel + " to the version of " + niceTime(v.time) + ". Edit > Undo puts the newer text back.";
    return true;
}


// The scene file was written by History: the scene shows it now (a paused game does not poll the disk by itself).
void EditorModule::syncSceneFiles() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    log::get("Editor")->info("History wrote a scene file: {}", scripts ? "the scene reads it now" : "this project has no scripts module");
    if (scripts) scripts->syncDataFiles();
}

// One thing back into a JSON file = one undo step.
bool EditorModule::restoreThing(const std::string& relative, const std::string& pointer, const std::string& fromTime) {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return false;
    const fs::path file = fs::path(folder) / relative;
    std::string before, after, why;
    readText(file, before);
    if (!project::snapshots::restorePart(folder, relative, pointer, &why, fromTime)) {
        m_status = "Not brought back: " + why;
        return false;
    }
    readText(file, after);
    syncSceneFiles();
    auto put = [this, folder, relative](const std::string& text, const char* why2) {
        project::snapshots::keep(folder, relative, why2);
        writeText(fs::path(folder) / relative, text);
        syncSceneFiles();
    };
    m_undo.push({ "Bring back " + pointer, [put, before] { put(before, "before undo bring back"); }, [put, after] { put(after, "before redo bring back"); } });
    m_status = fromTime.empty() ? "Brought " + pointer + " back into " + relative + ". Edit > Undo takes it out again."
                                : "Put " + pointer + " back as it was in " + relative + ". Edit > Undo changes it again.";
    return true;
}

// The project's text files back to a point = one undo step for all of them.
bool EditorModule::restoreProjectPoint(const std::string& pointId) {
    const std::string folder = folderOf(m_app);
    if (folder.empty()) return false;
    project::snapshots::PointDiff d;
    std::string why;
    if (!project::snapshots::diffPoint(folder, pointId, d, &why)) {
        m_status = "Not restored: " + why;
        return false;
    }
    std::vector<std::string> files = d.changed;
    files.insert(files.end(), d.missing.begin(), d.missing.end());
    std::map<std::string, std::string> before; // "" and absent: the file did not exist
    for (const std::string& f : files) {
        std::string text;
        if (readText(fs::path(folder) / f, text)) before[f] = text;
    }
    const int n = project::snapshots::restorePoint(folder, pointId, &why);
    if (n < 0) {
        m_status = "Not restored: " + why;
        return false;
    }
    std::map<std::string, std::string> after;
    for (const std::string& f : files) {
        std::string text;
        if (readText(fs::path(folder) / f, text)) after[f] = text;
    }
    syncSceneFiles();
    auto apply = [this, folder, files](const std::map<std::string, std::string>& state) {
        for (const std::string& f : files) {
            const fs::path p = fs::path(folder) / f;
            const auto it = state.find(f);
            if (it == state.end()) {
                std::error_code ec;
                if (khy::isolation::checkWrite(p)) fs::remove(p, ec);
            } else {
                project::snapshots::keep(folder, f, "before undo or redo of a restore point");
                writeText(p, it->second);
            }
        }
        syncSceneFiles();
    };
    m_undo.push({ "Restore point", [apply, before] { apply(before); }, [apply, after] { apply(after); } });
    m_status = "Put " + std::to_string(n) + " file(s) back to the restore point. Edit > Undo puts them back as they were.";
    return true;
}

} // namespace khy
