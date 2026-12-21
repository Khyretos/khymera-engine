// Export (task 66, docs/EDITOR.md "Export"): File > Export Game packs one project into a folder and an archive a player
// downloads and runs. The work is tools/packaging/export_game.py (the same for people, the editor and agents); this
// window picks the project, the version and where it goes, runs the script on its own and shows each line it prints.
#include "khy/AssetCatalog.h"
#include "khy/modules/EditorModule.h"
#include "khy/Platform.h"

#include "../ExportStatus.h"
#include "../ProjectList.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"

#include "khy/Gui.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

// One thing to export for: a row in "Build for". `arg` is export_game.py's platform name; "" marks a target that
// is not made yet, with the plain reason why in `why`.
struct Target {
    const char* name;
    const char* arg;   // export_game.py --platform word: host, linux, windows, android
    const char* what;  // one line under the name
    const char* why;   // not supported yet: the reason (arg is "")
    ui::Icon icon;
    bool checked = false;
    int state = 0;     // 0 waiting, 1 building, 2 done, 3 failed (while and after an export)
    std::string folder, archive, error;
    std::string unavailable; // why this copy of the engine can't make it ("" when it can)
    bool can() const { return *arg && unavailable.empty(); }
    Target(const char* n, const char* a, const char* w, const char* y, ui::Icon i, bool c = false) : name(n), arg(a), what(w), why(y), icon(i), checked(c) {}
};

// One file of the game's list (G122, export_game.py --list-assets): ticked ones go into the export.
struct ListedFile {
    std::string key;   // project:<path>, pack:<file>, sound:<event>: what --exclude-list names when unticked
    std::string name;  // shown: the path in the project or in the packs, or the sound event
    std::string where; // project, pack, animations, sound library
    uintmax_t bytes = 0;
    bool ticked = true;
};

// A kind of file in the list (Scripts, 3D models, Images...), with its files.
struct ListedGroup {
    std::string name;
    std::vector<ListedFile> files;
};

// The export window's state: the projects, the choices, the running script and what it printed.
struct ExportState {
    bool listed = false;
    fs::path repo, programs;
    std::vector<projects::Project> list; // every game and demo with a program; one not built yet is built by Export first
    int pick = -1;                    // the chosen project in `list`; -1: none yet (the window asks)
    bool wasOpen = false;             // the window was open last frame (opening it again looks at the open project anew)
    char version[32] = "v0.1";
    char out[512] = {};
    bool rebuild = true;
    bool canBuild = true;             // false: no build folder around the programs (a download, an install): they are packed as they came
    bool canCook = true;              // false: no art cooking tool here, so "Include assets" is greyed and off
    bool soundLibrary = false;        // this PC has the engine's sound library (assets/sounds, or KHY_SOUNDS_DIR)
    bool assets = true;               // on by default: every build ships with all its assets, as a normal release (Kees 2026-11-28); put the art and sounds this game opens inside the folder, cooked (--assets)
    bool console = false;             // Windows: the game opens a debug console with its log (--console); off: one window, log in logs/
    bool manual = false;              // the engine's manual (runtime/manual/) goes in too (--manual); off: a smaller download
    bool loose = false;               // "Allow loose, extractable assets" (--loose-assets); off: art and sounds are sealed in one file
    std::vector<Target> targets;
    std::unique_ptr<platform::Process> process;
    std::string pending;              // a line not yet ended
    std::string problem;              // why the last press of Export started nothing, or why it made nothing: shown under the button
    uint64_t startedMs = 0, saidMs = 0; // when it started, and when the tool last printed
    std::vector<std::string> lines;   // what it printed
    std::vector<std::string> warnings; // the tool's "!! " lines, once each (exportstatus::warning)
    int exitCode = -1;
    bool showResults = false;          // an export just ended: scroll to what came out
    int shotIn = -1;                  // KHY_EDITOR_EXPORT_SHOT: frames until the picture of the finished window
    // The Files list (G122, like Godot's export dialog): every file the chosen game exports, by kind, all ticked at first.
    // Learned from: https://docs.godotengine.org/en/stable/tutorials/export/exporting_projects.html (idea only).
    std::unique_ptr<platform::Process> lister; // export_game.py --list-assets while it runs
    std::string listOutput;           // what it printed
    std::string listedFor;            // the project folder the list is of ("" none yet): another pick lists again
    std::string listProblem;          // why there is no list
    std::vector<ListedGroup> groups;
};

// True when a program of this name is in a PATH folder (Emscripten's emcc for the web export).
bool onPath(const char* name) {
    const char* path = std::getenv("PATH");
    if (!path) return false;
#ifdef _WIN32
    const char sep = ';';
    const std::string exts[] = { ".bat", ".cmd", ".exe", "" };
#else
    const char sep = ':';
    const std::string exts[] = { "" };
#endif
    std::string all = path;
    for (size_t at = 0; at <= all.size();) {
        size_t end = all.find(sep, at);
        if (end == std::string::npos) end = all.size();
        const fs::path dir = all.substr(at, end - at);
        for (const std::string& ext : exts) {
            std::error_code ec;
            if (!dir.empty() && fs::is_regular_file(dir / (std::string(name) + ext), ec)) return true;
        }
        at = end + 1;
    }
    return false;
}

// What can be exported for. Each checked row is built into its own folder by one Export.
std::vector<Target> makeTargets() {
    const bool emscripten = onPath("emcc") && onPath("emcmake");
    return {
        { "This PC", "host", "The build this editor runs from: a folder with the program and its libraries, and an archive.", "", tb::DeviceDesktop, true },
        { "Linux binary", "linux", "Built in the Ubuntu container: runs on any Linux with a recent glibc (Ubuntu 24.04+, Debian 13+, Fedora 40+).", "",
          tb::Terminal },
        { "Linux AppImage", "appimage", "One file: mark it executable and double-click. Made from the Linux folder (Linux binary is made with it).", "",
          tb::Package },
        { "Windows .exe", "windows", "A folder with the .exe and every DLL beside it, and its .zip. One window, no console; the log goes to logs/.", "",
          tb::Browser },
        { "Windows installer (.msi)", "msi", "A setup file: installs for the person who runs it, with Start menu and desktop shortcuts, and uninstalls from Apps and features. "
                                              "Made from the Windows folder (Windows .exe is made with it).", "", tb::Package },
        { "Android APK", "android", "A phone app (arm64) of this one game, made in the Android container: install the .apk and it starts.", "",
          tb::DeviceMobile },
        { "Web (browser)", emscripten ? "web" : "", "A folder and a .zip that play in a browser (WebGL2): upload the zip to itch.io as an HTML game, or copy the folder to any web host. "
                                                   "On itch.io tick \"SharedArrayBuffer support\". Try it first with tools/packaging/web/serve.py. Built with Emscripten; the first build takes a while "
                                                   "(manual: Export a game to the web).",
          "Emscripten (emsdk) is not installed on this PC: install it once (manual: Export a game to the web, step 1), then this row works.", tb::Globe },
        { "macOS app", "", "A Mac application.", "Apple's licence only lets a Mac build for a Mac: not supported yet.", tb::DeviceDesktop },
        { "iOS app", "", "An iPhone or iPad app.", "Apple's licence only lets a Mac build for iOS: not supported yet.", tb::DeviceMobile },
        { "Nintendo Switch", "", "A Switch game.", "Needs Nintendo's SDK, which is under NDA: Nintendo gives it only to registered developers, so it cannot be shipped or tested here.",
          tb::DeviceGamepad },
        { "PlayStation", "", "A PlayStation game.", "Needs Sony's SDK, which is under NDA: Sony gives it only to registered developers, so it cannot be shipped or tested here.",
          tb::DeviceGamepad },
        { "Xbox", "", "An Xbox game.", "Needs Microsoft's Xbox SDK (ID@Xbox), which is under NDA: it cannot be shipped or tested here.", tb::DeviceGamepad },
    };
}

ExportState& exportState() {
    static ExportState s = [] {
        ExportState e;
        e.targets = makeTargets();
        return e;
    }();
    return s;
}

// A file size as people read it: 12 B, 3.4 kB, 56 MB.
std::string bytesText(uintmax_t bytes) {
    char buf[32];
    if (bytes < 1000) std::snprintf(buf, sizeof buf, "%ju B", bytes);
    else if (bytes < 1000ull * 1000) std::snprintf(buf, sizeof buf, "%.1f kB", double(bytes) / 1e3);
    else if (bytes < 1000ull * 1000 * 1000) std::snprintf(buf, sizeof buf, "%.1f MB", double(bytes) / 1e6);
    else std::snprintf(buf, sizeof buf, "%.2f GB", double(bytes) / 1e9);
    return buf;
}

// The icon of a kind of file in the Files list.
ui::Icon groupIcon(const std::string& group) {
    if (group == "Scenes and levels") return tb::Map;
    if (group == "Scripts") return tb::Code;
    if (group == "3D models") return tb::Cube;
    if (group == "Images") return tb::Photo;
    if (group == "Sounds and music") return tb::Music;
    if (group == "Videos") return tb::Movie;
    if (group == "Fonts") return tb::Typography;
    if (group == "Data and settings") return tb::Database;
    return tb::File;
}

// `text` cut in the middle with "..." until it is no wider than `width`: the start and the end of a path stay.
std::string elideMiddle(const std::string& text, float width) {
    if (gui::calcTextSize(text.c_str()).x <= width) return text;
    const std::string dots = "...";
    size_t keep = text.size(); // bytes kept, shared between the two ends (starts and ends on whole characters)
    auto make = [&](size_t n) {
        size_t head = (n + 1) / 2, tail = n / 2;
        while (head > 0 && head < text.size() && (static_cast<unsigned char>(text[head]) & 0xC0) == 0x80) --head;
        size_t from = text.size() - tail;
        while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) ++from;
        return text.substr(0, head) + dots + text.substr(from);
    };
    while (keep > 2 && gui::calcTextSize(make(keep).c_str()).x > width) keep -= std::max<size_t>(1, keep / 16);
    return make(keep);
}

// Where the folder of the project exported last is kept (next to the editor's preferences); "" without a settings folder.
fs::path lastExportFile() {
    const fs::path prefs = editor::prefsPath();
    return prefs.empty() ? fs::path() : prefs.parent_path() / "last-export.txt";
}

fs::path lastExported() {
    std::ifstream in(lastExportFile());
    std::string line;
    if (!in || !std::getline(in, line) || line.empty()) return {};
    return fs::path(std::u8string(line.begin(), line.end()));
}

void rememberExport(const fs::path& folder) {
    const fs::path file = lastExportFile();
    if (file.empty()) return;
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const std::u8string text = folder.u8string();
    std::ofstream(file, std::ios::trunc) << std::string(text.begin(), text.end()) << '\n';
}

void listProjects(ExportState& s) {
    s.listed = true;
    s.programs = programsRoot();
    s.repo = projects::findRepo(s.programs);
    s.list.clear();
    if (s.repo.empty()) return;
    // The games in the person's own project folders (the launcher's), then the engine's: every project with a program or a
    // host (a Lua-only one, a New project, is exported under its own name in its host; one not built yet is built first).
    const auto add = [&](projects::Project&& p) {
        std::error_code ec;
        if (p.library || p.target.empty()) return;
        for (const projects::Project& have : s.list)
            if (fs::equivalent(have.dir, p.dir, ec)) return;
        s.list.push_back(std::move(p));
    };
    if (const fs::path prefs = editor::prefsPath(); !prefs.empty())
        for (const fs::path& folder : projects::readLauncher(prefs.parent_path() / "launcher.json", s.repo).folders)
            for (projects::Project& p : projects::scan(folder, s.programs)) add(std::move(p));
    for (projects::Project& p : projects::list(s.repo, s.programs)) add(std::move(p));
    s.canBuild = !projects::buildFolder(s.programs).empty();
    if (!s.canBuild) s.rebuild = false;
    // A source checkout exports into its dist/; an install (its folder may be read-only, Program Files) beside the person's games.
    if (!s.out[0]) std::snprintf(s.out, sizeof s.out, "%s", (s.canBuild ? s.repo / "dist" / "export" : projects::myProjectsFolder() / "exports").string().c_str());
    s.canCook = exportstatus::canCookArt(s.canBuild, s.programs, s.repo);
    {
        const char* named = std::getenv("KHY_SOUNDS_DIR");
        const char* root = assetRootSetting();
        const fs::path sounds = named && *named ? fs::path(named) : (root && *root ? fs::path(root) : s.repo) / "assets" / "sounds";
        std::error_code ec;
        s.soundLibrary = fs::is_regular_file(sounds / "sound_events.yaml", ec);
    }
#ifdef _WIN32
    const char* thisPlatform = "windows";
#elif defined(__APPLE__)
    const char* thisPlatform = "macos";
#else
    const char* thisPlatform = "linux";
#endif
    for (Target& t : s.targets) {
        t.unavailable = exportstatus::unavailableHere(t.arg, s.canBuild, thisPlatform);
        if (!t.unavailable.empty()) t.checked = false;
    }
    // KHY_EDITOR_EXPORT_ASSETS=0 (tests, pictures, agents): the "Include assets" box unticked (it is ticked by default).
    if (const char* a = dev::env("KHY_EDITOR_EXPORT_ASSETS"); a && *a) s.assets = *a != '0';
    if (!s.canCook) s.assets = false; // what the switch shows is what happens
    if (const char* c = dev::env("KHY_EDITOR_EXPORT_CONSOLE"); c && *c && *c != '0') s.console = true; // the "Show debug console" box ticked
    // KHY_EDITOR_EXPORT_MANUAL=1 (tests, pictures, agents): the "Include engine manual" box ticked.
    if (const char* m = dev::env("KHY_EDITOR_EXPORT_MANUAL"); m && *m && *m != '0') s.manual = true;
    // KHY_EDITOR_EXPORT_LOOSE=1 (tests, pictures, agents): the "Allow loose, extractable assets" box ticked.
    if (const char* l = dev::env("KHY_EDITOR_EXPORT_LOOSE"); l && *l && *l != '0') s.loose = true;
    if (!s.canCook) s.loose = true; // no cooking tool: the files can only go in loose
    // KHY_EDITOR_EXPORT_FOR=host,windows,android (tests, pictures, agents): which "Build for" rows are ticked.
    if (const char* to = dev::env("KHY_EDITOR_EXPORT_FOR"); to && *to) {
        const std::string wanted = std::string(",") + to + ",";
        for (Target& t : s.targets) t.checked = t.can() && wanted.find(std::string(",") + t.arg + ",") != std::string::npos;
    }
    // The project this editor was opened on (currentProjectFolder: KHY_PROJECT_DIR, else the project whose program is
    // running), else the one exported last, wherever its folder is; else none: never another game in their place.
    const fs::path open = currentProjectFolder();
    s.pick = projects::exportChoice(s.list, open, lastExported(), s.programs);
    // The open project heads the list.
    if (std::error_code ec; s.pick > 0 && !open.empty() && fs::equivalent(s.list[size_t(s.pick)].dir, open, ec)) {
        std::rotate(s.list.begin(), s.list.begin() + s.pick, s.list.begin() + s.pick + 1);
        s.pick = 0;
    }
    // KHY_EDITOR_EXPORT_REBUILD=0 (tests, pictures, agents): "Build it first" unticked (a container build tree cannot be built from here).
    if (const char* r = dev::env("KHY_EDITOR_EXPORT_REBUILD"); r && std::string_view(r) == "0") s.rebuild = false;
    // KHY_EDITOR_EXPORT_GAME=my_game (tests, pictures, agents): the project the Game list starts on.
    if (const char* g = dev::env("KHY_EDITOR_EXPORT_GAME"); g && *g)
        for (size_t i = 0; i < s.list.size(); ++i)
            if (s.list[i].name == g) s.pick = int(i);
}

Target* targetByLabel(ExportState& s, const std::string& label) {
    // The folder names export_game.py gives: this-pc for the build the editor runs from, else the platform's name.
    const std::string arg = label == "this-pc" ? "host" : label;
    for (Target& t : s.targets)
        if (arg == t.arg) return &t;
    return nullptr;
}

// A line of what the script printed: "== <game> for <label>" starts a target, "export: ... for <label> failed" ends one badly.
void noteProgress(ExportState& s, const std::string& line) {
    if (const std::string w = exportstatus::warning(line); !w.empty()) { // every target of one game says the same: once
        if (std::find(s.warnings.begin(), s.warnings.end(), w) == s.warnings.end()) s.warnings.push_back(w);
    } else if (line.rfind("== ", 0) == 0) {
        const size_t at = line.rfind(" for ");
        if (at == std::string::npos) return;
        for (Target& t : s.targets)
            if (t.state == 1) t.state = 2; // the one before is through
        if (Target* t = targetByLabel(s, line.substr(at + 5))) t->state = 1;
    } else if (line.rfind("export: ", 0) == 0) {
        const size_t f = line.find(" failed: ");
        const size_t at = line.rfind(" for ", f);
        if (f == std::string::npos || at == std::string::npos) return;
        if (Target* t = targetByLabel(s, line.substr(at + 5, f - at - 5))) {
            t->state = 3;
            t->error = line.substr(f + 9);
        }
    }
}

void readOutput(ExportState& s) {
    if (!s.process) return;
    char buf[4096];
    for (size_t n; (n = s.process->readOutput(buf, sizeof buf)) > 0;) {
        s.pending.append(buf, n);
        for (size_t nl; (nl = s.pending.find('\n')) != std::string::npos;) {
            std::string line = s.pending.substr(0, nl);
            s.pending.erase(0, nl + 1);
            if (!line.empty() && line.front() == '{') { // the JSON line at the end: the result of every target
                const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
                if (j.is_object()) {
                    std::vector<nlohmann::json> results;
                    if (j.contains("results") && j["results"].is_array()) results.assign(j["results"].begin(), j["results"].end());
                    else results.push_back(j);
                    for (const nlohmann::json& r : results) {
                        Target* t = targetByLabel(s, r.value("label", std::string(s.targets.empty() ? "" : "this-pc")));
                        if (!t) continue;
                        t->state = r.value("ok", false) ? 2 : 3;
                        t->folder = r.value("folder", std::string());
                        t->archive = r.value("archive", std::string());
                        if (t->state == 3 && t->error.empty()) t->error = r.value("error", std::string());
                    }
                }
                continue;
            }
            noteProgress(s, line);
            s.lines.push_back(std::move(line));
            s.saidMs = platform::ticksMs();
        }
    }
    int code = 0;
    if (s.process->finished(&code)) {
        if (!s.pending.empty()) s.lines.push_back(s.pending);
        s.pending.clear();
        s.process.reset();
        s.exitCode = code;
        bool made = false;
        for (const Target& t : s.targets) made = made || t.state == 2 || (t.state == 1 && code == 0);
        if (!made) s.problem = exportstatus::failure(code, s.lines);
        log::get("Editor")->info("export: {}", made ? std::string("ready") : s.problem);
        for (Target& t : s.targets)
            if (t.state == 1) t.state = code == 0 ? 2 : 3; // never leave a row spinning
        s.showResults = true;
        s.shotIn = 10; // the "Ready" line drawn a few frames first
        log::get("Editor")->info("export finished ({})", code);
    }
}

// Asks export_game.py for the chosen game's files (--list-assets), in the background: the Files section fills when it answers.
void startListing(ExportState& s) {
    s.groups.clear();
    s.listOutput.clear();
    s.listProblem.clear();
    s.lister.reset();
    if (s.pick < 0 || s.pick >= int(s.list.size()) || s.repo.empty()) return;
    const projects::Project& p = s.list[size_t(s.pick)];
    s.listedFor = p.dir.string();
    const std::u8string folder = p.dir.u8string();
    platform::ProcessSpec spec;
    spec.args = { pythonProgram(s.programs.string()), "-X", "utf8", (s.repo / "tools" / "packaging" / "export_game.py").string(),
                  "--game", p.scripts.empty() ? p.target : p.name, "--project-folder", std::string(folder.begin(), folder.end()),
                  "--out", s.out, "--list-assets" };
    spec.workingFolder = s.repo.string();
    spec.captureOutput = true;
    std::string error;
    s.lister = platform::Process::start(spec, &error);
    if (!s.lister) s.listProblem = "The list needs Python 3, which could not be started: " + error;
}

void readListing(ExportState& s) {
    if (!s.lister) return;
    char buf[4096];
    for (size_t n; (n = s.lister->readOutput(buf, sizeof buf)) > 0;) s.listOutput.append(buf, n);
    int code = 0;
    if (!s.lister->finished(&code)) return;
    s.lister.reset();
    const size_t at = s.listOutput.rfind("\n{");
    const std::string line = s.listOutput.substr(at == std::string::npos ? 0 : at + 1);
    const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
    if (!j.is_object() || !j.value("ok", false) || !j.contains("groups")) {
        s.listProblem = "The list of files could not be read (export_game.py --list-assets ended with " + std::to_string(code) + ").";
        log::get("Editor")->warn("export list: {}", s.listOutput.substr(0, 400));
        return;
    }
    for (const nlohmann::json& g : j["groups"]) {
        ListedGroup group{ g.value("name", std::string("Other files")), {} };
        for (const nlohmann::json& i : g.value("items", nlohmann::json::array()))
            group.files.push_back({ i.value("key", std::string()), i.value("name", std::string()), i.value("where", std::string()), i.value("bytes", uintmax_t(0)), true });
        s.groups.push_back(std::move(group));
    }
}

// The unticked files, for --exclude-list: written next to the export ("" when every file is ticked or there is no list).
std::string writeUnticked(ExportState& s, const std::string& game) {
    std::string text;
    for (const ListedGroup& g : s.groups)
        for (const ListedFile& f : g.files)
            if (!f.ticked) text += f.key + "\n";
    if (s.groups.empty()) return {};
    std::error_code ec;
    const fs::path file = fs::path(s.out) / "_lists" / (game + ".unticked.txt");
    fs::create_directories(file.parent_path(), ec);
    std::ofstream(file, std::ios::trunc) << text;
    return file.string();
}

bool startExport(ExportState& s, std::string* why) {
    if (s.pick < 0 || s.pick >= int(s.list.size())) {
        if (why) *why = "Choose which game to export under Game.";
        return false;
    }
    const projects::Project& p = s.list[size_t(s.pick)];
    const std::string script = (s.repo / "tools" / "packaging" / "export_game.py").string();
    // The folder the programs are in (this editor's own): a build's bin/, or the play folder of a download or an install.
    const std::string build = s.programs.string();
    const std::string python = pythonProgram(s.programs.string()); // the download's own, else the PC's
    std::string platforms;
    bool windows = false;
    for (Target& t : s.targets) {
        t.state = 0;
        t.folder.clear();
        t.archive.clear();
        t.error.clear();
        if (!t.checked || !t.can()) continue;
        platforms += (platforms.empty() ? "" : ",") + std::string(t.arg);
        windows = windows || std::string_view(t.arg) == "windows";
    }
    if (platforms.empty()) {
        if (why) *why = "Tick at least one target under Build for.";
        return false;
    }
    // -X utf8: a project's name and files are UTF-8 whatever the PC's own text encoding is (Windows).
    std::vector<std::string> args = { python, "-X", "utf8", script, "--game", p.scripts.empty() ? p.target : p.name, "--platform", platforms, "--host-build", build, "--out", s.out, "--version", s.version, "--json" };
    // The folder itself: a project may live anywhere, not only in the engine's games/ and demos/.
    const std::u8string folder = p.dir.u8string();
    args.push_back("--project-folder");
    args.emplace_back(folder.begin(), folder.end());
    const bool notBuilt = p.program.empty(); // Export builds it first: no terminal, the log below shows the build
    const bool buildFirst = s.canBuild && (s.rebuild || notBuilt);
    if (buildFirst) args.push_back("--rebuild");
    if (s.console && windows) args.push_back("--console");
    if (s.manual) args.push_back("--manual");
    if (s.loose) args.push_back("--loose-assets");
    // The Files list: the export takes exactly the ticked files, with no recording run first.
    if (const std::string unticked = writeUnticked(s, p.scripts.empty() ? p.target : p.name); !unticked.empty()) {
        args.push_back("--exclude-list");
        args.push_back(unticked);
    }
    if (s.assets) { // the art this game opens is recorded in a run of this editor's own build, then cooked inside the folder
        args.push_back("--assets");
        args.push_back("--trace-build");
        args.push_back(build);
    }
    platform::ProcessSpec spec;
    spec.args = std::move(args);
    spec.workingFolder = s.repo.string();
    spec.captureOutput = true;
    std::string error;
    s.process = platform::Process::start(spec, &error);
    if (!s.process) {
        if (why) *why = std::string("Export needs Python 3, which could not be started (") + python + ": " + error + "). Install Python 3, then press Export again.";
        return false;
    }
    rememberExport(p.dir);
    s.lines.clear();
    s.warnings.clear();
    s.pending.clear();
    s.problem.clear();
    s.exitCode = -1;
    s.startedMs = s.saidMs = platform::ticksMs();
    s.lines.push_back("export " + p.name + " (" + p.target + ") for " + platforms + (buildFirst ? ", building first" : "") +
                      (s.assets ? ", with the art and sounds it uses" : ""));
    return true;
}

} // namespace

void EditorModule::exportWindow() {
    ExportState& s = exportState();
    readOutput(s); // a running export keeps going with the window closed
    // KHY_EDITOR_EXPORT_SHOT=file.png (pictures): once the export has finished, a picture of the window, then the game quits.
    // A frame number came too early on a fast PC (still packing at frame 900); the end of the export doesn't.
    if (s.shotIn > 0 && --s.shotIn == 0) {
        s.shotIn = -1;
        if (const char* shot = dev::env("KHY_EDITOR_EXPORT_SHOT"); shot && *shot && m_app) {
            Application* app = m_app;
            app->saveScreenshot(shot, [app, path = std::string(shot)](bool ok, const std::string& error) {
                if (ok) log::get("Editor")->info("KHY_EDITOR_EXPORT_SHOT: {}", path);
                else log::get("Editor")->error("KHY_EDITOR_EXPORT_SHOT: {}", error);
                app->window().requestClose();
            });
        }
    }
    if (!m_exportOpen) {
        s.wasOpen = false;
        return;
    }
    // Looked at anew each time the window opens: the open project may have changed since (not while one is exporting).
    if (!s.listed || (!s.wasOpen && !s.process)) listProjects(s), s.listedFor.clear();
    s.wasOpen = true;
    readListing(s);
    if (!s.process && !s.lister && s.pick >= 0 && s.pick < int(s.list.size()) && s.listedFor != s.list[size_t(s.pick)].dir.string()) startListing(s);
    if (m_exportGo) { // the export.go step (tests and pictures): Export, as if clicked
        m_exportGo = false;
        std::string why;
        if (!s.process) {
            if (s.list.empty()) s.problem = "No game was found to export.";
            else if (!startExport(s, &why)) { s.problem = why; s.lines = { why }; }
            if (!s.problem.empty()) log::get("Editor")->warn("export: {}", s.problem);
        }
    }
    const float fs = gui::fontSize();
    // Tall enough for every "Build for" row (Web and the greyed console rows too) without scrolling, but never taller than the screen;
    // a window the user resized keeps that size (Cond::Appearing only sets it when the window opens).
    const float wantedHeight = fs * 74.0f, screenHeight = gui::displaySize().y;
    gui::setNextWindowSize(glm::vec2(fs * 44.0f, screenHeight > fs * 20.0f ? std::min(wantedHeight, screenHeight - fs * 4.0f) : wantedHeight), gui::Cond::Appearing);
    gui::setNextWindowPos(gui::mainViewport()->center(), gui::Cond::Appearing, glm::vec2(0.5f, 0.5f));
    gui::setNextWindowBgAlpha(1.0f); // solid: the game (2D tiles, a busy scene) never shows through the choices
    static const std::string title = ui::title(tb::Package, "Export Game");
    if (!gui::begin(title.c_str(), &m_exportOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::end();
        return;
    }
    if (s.list.empty()) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled(s.repo.empty() ? "The engine's source folder was not found next to this program (KHY_REPO names it): export runs its "
                                             "tools/packaging/export_game.py."
                                           : "No game or demo was found next to this program.");
        gui::popTextWrapPos();
        gui::end();
        return;
    }
    const bool running = s.process != nullptr;
    int picked = 0;
    for (const Target& t : s.targets) picked += t.checked && t.can() ? 1 : 0;

    // The choices and what came out scroll; the Export button and its message stay at the bottom of the window, so a
    // 1920x1080 screen always shows them.
    gui::beginChild("exportBody", glm::vec2(0.0f, -gui::frameHeightWithSpacing() * 3.8f));

    // --- Game: which one, its version, where it goes ---------------------------------------------------------------
    gui::beginDisabled(running);
    const std::string chosen = s.pick >= 0 && s.pick < int(s.list.size()) ? s.list[size_t(s.pick)].title : std::string("Choose a game...");
    if (ui::Section game(tb::Package, "Game", true, "Which game or demo, its version and the folder the export goes into.", chosen.c_str()); game) {
        if (ui::beginProps("exportGame")) {
            ui::prop("Game", "Which project to export: every game and demo. One that is not built yet is built first, here, and you watch it below.");
            if (gui::beginCombo("##Game", chosen.c_str())) {
                for (size_t i = 0; i < s.list.size(); ++i)
                    if (gui::selectable((s.list[i].title + "  (" + s.list[i].kind + (s.list[i].program.empty() ? ", not built yet" : "") + ")").c_str(),
                                        int(i) == s.pick))
                        s.pick = int(i);
                gui::endCombo();
            }
            ui::prop("Version", "Put in the README and the archives' names (letters, digits, '.', '_', '-'): v0.1, 2026-11-22.");
            gui::inputText("##Version", s.version, sizeof s.version);
            ui::prop("Into", "Where the export goes: <Into>/<target>/<game>/ (zip that folder and send it) and its archive next to it.");
            {
                // The folder, cut in the middle with "..." when it does not fit (the start and the end stay), the whole path in the
                // tooltip; Browse picks another folder.
                const float browse = gui::calcTextSize("Browse...").x + fs * 2.4f;
                const float room = std::max(fs * 6.0f, gui::contentRegionAvail().x - browse - fs * 0.6f);
                const std::string shown = elideMiddle(s.out, room);
                gui::alignTextToFramePadding();
                gui::text("%s", shown.c_str());
                if (gui::isItemHovered()) gui::setTooltip("%s", s.out);
                gui::sameLine();
                if (ui::button(tb::FolderOpen, "Browse...", "Choose the folder the export goes into.") && m_app)
                    m_app->window().openFolderDialog(s.out, [](const std::string& folder) {
                        if (!folder.empty()) std::snprintf(exportState().out, sizeof exportState().out, "%s", folder.c_str());
                    });
            }
            ui::endProps();
        }
    }
    gui::endDisabled();

    // --- Build for: one row per target, ticked ones are all built by one Export ------------------------------------
    const std::string summary = std::to_string(picked) + (picked == 1 ? " target" : " targets");
    if (ui::Section targets(tb::DeviceDesktop, "Build for", true,
                            "Tick every kind of PC or phone the game should run on: one Export builds each of them into its own folder.", summary.c_str());
        targets) {
        // A compact list, two across, so the choices, the options and Export all fit a 1366x768 window; what each one makes
        // (or why it can't) is in its tooltip.
        gui::beginDisabled(running);
        bool windows = false;
        if (gui::beginTable("exportTargets", 2)) {
            for (size_t i = 0; i < s.targets.size(); ++i) {
                Target& t = s.targets[i];
                const bool made = t.can();
                std::string line = made ? t.what : *t.arg ? std::string("Not here: ") + t.unavailable : std::string("Not supported yet: ") + t.why;
                std::string label = t.name;
                if (!made) label += *t.arg ? "  (needs the source)" : "  (not yet)";
                if (made && t.state == 1) { label += "  (building...)"; line = "Building...  " + line; }
                if (made && t.state == 2) { label += "  (done)"; line = "Done.  " + line; }
                if (made && t.state == 3) { label += "  (failed)"; line = "Failed: " + t.error; }
                gui::tableNextColumn();
                gui::pushId(int(i));
                gui::beginDisabled(!made);
                bool ticked = made && t.checked;
                if (gui::checkbox(label.c_str(), &ticked) && made) t.checked = ticked;
                gui::endDisabled();
                if (gui::isItemHovered(gui::HoveredFlags::AllowWhenDisabled) && gui::beginTooltip()) {
                    gui::pushTextWrapPos(gui::fontSize() * 32.0f);
                    gui::textUnformatted(line.c_str());
                    gui::popTextWrapPos();
                    gui::endTooltip();
                }
                windows = windows || (made && t.checked && std::string_view(t.arg) == "windows");
                gui::popId();
            }
            gui::endTable();
        }
        if (windows) { // Windows' own option
            gui::checkbox("Show debug console (Windows)", &s.console);
            ui::explain("Show debug console", "Off (the default): the game opens one window and nothing else; what it does is written to the logs folder "
                                              "next to it. On: a black console window with the log opens next to the game every time it starts, "
                                              "for finding problems on a friend's PC.");
        }
        gui::endDisabled();
    }

    // --- Files: every file the game exports, by kind; the ticked ones go in (G122) -----------------------------------
    {
        size_t all = 0, ticked = 0;
        uintmax_t bytes = 0;
        for (const ListedGroup& g : s.groups)
            for (const ListedFile& f : g.files) {
                ++all;
                if (f.ticked) { ++ticked; bytes += f.bytes; }
            }
        const std::string filesSummary = s.lister ? std::string("listing...")
                                                  : std::to_string(ticked) + " of " + std::to_string(all) + " files, " + bytesText(bytes);
        gui::beginDisabled(running);
        if (ui::Section files(tb::Files, "Files", true,
                              "Every file of this game's folder that the export takes, by kind, the way other engines' export windows list them. All "
                              "are ticked: untick what should stay out. The export takes exactly the ticked files.",
                              filesSummary.c_str());
            files) {
            if (s.lister) ui::message(ui::Colour::Info, "Listing the game's files...");
            else if (!s.listProblem.empty()) ui::message(ui::Colour::Warn, s.listProblem.c_str());
            else if (s.groups.empty()) gui::textDisabled("This game has no files of its own to list.");
            else {
                if (ui::button(tb::Check, "Tick all", "Tick every file in the list.")) {
                    for (ListedGroup& g : s.groups)
                        for (ListedFile& f : g.files) f.ticked = true;
                }
                gui::sameLine();
                if (ui::button(tb::Refresh, "List again", "Read the game's files again (after adding or removing some).")) startListing(s);
                if (!s.assets)
                    ui::message(ui::Colour::Info, "Rows marked \"cooked\" (the project's assets/ pack folders) go in only with \"Include assets\" ticked under Options.");
                for (size_t gi = 0; gi < s.groups.size(); ++gi) {
                    ListedGroup& g = s.groups[gi];
                    size_t on = 0;
                    uintmax_t size = 0;
                    for (const ListedFile& f : g.files) { on += f.ticked ? 1 : 0; size += f.ticked ? f.bytes : 0; }
                    gui::pushId(int(gi) + 1000);
                    bool every = on == g.files.size();
                    // The kind's own box ticks or unticks all of its files; a part-ticked kind shows unticked with its count.
                    if (gui::checkbox("##all", &every))
                        for (ListedFile& f : g.files) f.ticked = every;
                    if (gui::isItemHovered()) gui::setTooltip("Tick or untick every file under %s.", g.name.c_str());
                    gui::sameLine();
                    ui::icon(groupIcon(g.name));
                    gui::sameLine();
                    const bool open = gui::treeNode("group", "%s  (%zu of %zu, %s)", g.name.c_str(), on, g.files.size(), bytesText(size).c_str()); // a section, not a tree list (a table of files)
                    if (open) {
                        if (gui::beginTable("files", 3, gui::TableFlags::RowBg | gui::TableFlags::SizingStretchProp)) {
                            gui::tableSetupColumn("File", 0, 6.0f);
                            gui::tableSetupColumn("From", 0, 1.6f);
                            gui::tableSetupColumn("Size", 0, 1.2f);
                            for (size_t fi = 0; fi < g.files.size(); ++fi) {
                                ListedFile& f = g.files[fi];
                                gui::tableNextColumn();
                                gui::pushId(int(fi));
                                gui::checkbox(f.name.c_str(), &f.ticked);
                                if (gui::isItemHovered()) gui::setTooltip("%s", f.key.c_str());
                                gui::popId();
                                gui::tableNextColumn();
                                gui::textDisabled("%s", f.where.c_str());
                                gui::tableNextColumn();
                                gui::textDisabled("%s", f.bytes ? bytesText(f.bytes).c_str() : "");
                            }
                            gui::endTable();
                        }
                        gui::treePop();
                    }
                    gui::popId();
                }
            }
        }
        gui::endDisabled();
    }

    // --- Options ---------------------------------------------------------------------------------------------------
    gui::beginDisabled(running);
    if (ui::Section options(tb::Settings, "Options", true, "What goes into the folders."); options) {
        gui::beginDisabled(!s.canBuild);
        ui::toggle(tb::Tool, "Build it first", &s.rebuild,
                   s.canBuild ? "Build the game's program before packing it, so the export has your last change."
                              : "This copy of the engine has no build folder (a download or an install): the programs are packed as they came. "
                                "Your scripts and files are always taken as they are now.");
        gui::endDisabled();
        if (!s.canBuild) ui::message(ui::Colour::Info, "Nothing to build here: this download or install packs the programs it came with.");
        gui::beginDisabled(!s.canCook);
        ui::toggle(tb::Photo, "Include assets", &s.assets,
                   s.canCook ? "Put the Synty art, animations and sounds this game really uses inside its folder, cooked so only this game reads them, and "
                               "nothing it does not use (a few hundred MB, not the whole packs). Pack art needs your packs (assets/synty, or KHY_ASSETS_DIR). Private: "
                               "send the folder to friends, never publish it."
                             : "Packing art needs the engine's cooking tool (tools/khy_cook), which a download or an install leaves out. Export from an "
                               "engine built from source to put pack art inside (docs/COOKED_ART.md).");
        gui::endDisabled();
        gui::sameLine();
        ui::toggle(tb::Book, "Include engine manual (+30 MB)", &s.manual,
                   "Adds the engine's manual to the folder as web pages your friend can open in a browser (runtime/manual/index.html). "
                   "The game never opens it itself. Off: a smaller download.");
        gui::beginDisabled(!s.canCook);
        ui::toggle(tb::LockOpen, "Allow loose, extractable assets", &s.loose, exportstatus::kLooseHelp);
        gui::endDisabled();
        if (!s.canCook) ui::message(ui::Colour::Info, exportstatus::kNoCooker);
        if (const std::string sound = exportstatus::soundNote(s.canCook, s.assets, s.soundLibrary); !sound.empty()) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("%s", sound.c_str());
            gui::popTextWrapPos();
        }
    }
    gui::endDisabled();

    // --- What came out ---------------------------------------------------------------------------------------------
    if (!running && s.exitCode >= 0) {
        if (s.showResults) gui::setScrollHereY(0.0f); // once, as it ends: the results are where the person looks next
        s.showResults = false;
        for (const std::string& w : s.warnings) ui::message(ui::Colour::Warn, w.c_str());
        for (size_t i = 0; i < s.targets.size(); ++i) {
            const Target& t = s.targets[i];
            if (t.state != 2 || t.archive.empty()) continue;
            gui::pushId(int(i) + 100);
            gui::alignTextToFramePadding();
            ui::icon(t.icon);
            gui::sameLine();
            gui::text("%s", t.name);
            gui::sameLine();
            const float room = std::max(fs * 6.0f, gui::contentRegionAvail().x - gui::calcTextSize("Show it").x - fs * 3.6f);
            gui::text("%s", elideMiddle(t.archive, room).c_str());
            if (gui::isItemHovered()) gui::setTooltip("%s", t.archive.c_str());
            gui::sameLine();
            if (ui::button(tb::FolderOpen, "Show it", "Open the folder this target went into.")) {
                const fs::path where = fs::path(t.folder.empty() ? t.archive : t.folder);
                platform::openUrl("file://" + (fs::is_directory(where) ? where : where.parent_path()).generic_string());
            }
            gui::popId();
        }
    }

    // --- Details: what the script printed ---------------------------------------------------------------------------
    // Closed unless something went wrong: the line under Export already says what is happening.
    if (ui::Section details(tb::Terminal, "Details", s.exitCode > 0 || !s.problem.empty(), "Every line the export printed.", running ? "running" : ""); details) {
        gui::beginChild("exportLog", glm::vec2(0, gui::fontSize() * 12.0f), gui::ChildFlags::Borders);
        for (const std::string& l : s.lines) gui::textWrapped("%s", l.c_str());
        // Follow the end while it runs, and once more when it ends (unless scrolled up to read).
        if (running || gui::scrollY() >= gui::scrollMaxY() - 3.0f * gui::textLineHeightWithSpacing()) gui::setScrollHereY(1.0f);
        gui::endChild();
    }
    gui::endChild();

    // --- Export: always on screen, under the part that scrolls --------------------------------------------------
    gui::separator();
    const bool noGame = s.pick < 0 || s.pick >= int(s.list.size());
    if (!running && noGame) ui::message(ui::Colour::Warn, "Choose which game to export under Game: no game is open here.");
    else if (!running && picked == 0) ui::message(ui::Colour::Warn, "Tick at least one target under Build for.");
    gui::beginDisabled((picked == 0 || noGame) && !running);
    if (!running && ui::button(tb::Package, "Export", "Build every ticked target, each into its own folder. Paid art never goes out: the art check refuses it.")) {
        std::string why;
        if (!startExport(s, &why)) {
            s.problem = why;
            s.lines = { why };
            log::get("Editor")->warn("export: {}", why);
        }
    }
    gui::endDisabled();
    // Never silence: what it is doing, that it is still working, or why it made nothing.
    if (s.process) {
        const uint64_t now = platform::ticksMs();
        const std::string step = s.lines.size() > 1 ? s.lines.back() : std::string();
        ui::message(ui::Colour::Info, exportstatus::running(step, double(now - s.startedMs) / 1000.0, double(now - s.saidMs) / 1000.0).c_str());
    } else if (!s.problem.empty() && s.exitCode < 0) {
        ui::message(ui::Colour::Bad, s.problem.c_str());
    } else if (s.exitCode >= 0) {
        int done = 0, failed = 0;
        for (const Target& t : s.targets) {
            done += t.state == 2 ? 1 : 0;
            failed += t.state == 3 ? 1 : 0;
        }
        const std::string ready = std::string("Ready: ") + std::to_string(done) + (done == 1 ? " target" : " targets") + " exported.";
        if (failed == 0 && s.exitCode == 0 && s.warnings.empty()) ui::message(ui::Colour::Good, ready.c_str());
        else if (failed == 0 && s.exitCode == 0) ui::message(ui::Colour::Warn, (ready + " Read the warning above before you send it.").c_str());
        else if (done == 0) ui::message(ui::Colour::Bad, s.problem.empty() ? "Nothing was exported: the Details above say why." : s.problem.c_str());
        else ui::message(ui::Colour::Bad, (std::to_string(failed) + (failed == 1 ? " target failed, " : " targets failed, ") + std::to_string(done) +
                                           " exported: the Details above say why.").c_str());
    }
    gui::end();
}

} // namespace khy
