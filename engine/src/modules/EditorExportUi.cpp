// Export (task 66, docs/EDITOR.md "Export"): File > Export Game packs one project into a folder and an archive a player
// downloads and runs. The work is tools/packaging/export_game.py (the same for people, the editor and agents); this
// window picks the project, the version and where it goes, runs the script on its own and shows each line it prints.
#include "kke/modules/EditorModule.h"
#include "kke/Platform.h"

#include "../ProjectList.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"

#include "kke/Gui.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

namespace {

// The export window's state: the projects, the choices, the running script and what it printed.
struct ExportState {
    bool listed = false;
    fs::path repo, programs;
    std::vector<projects::Project> list; // every game and demo with a program; one not built yet is built by Export first
    int pick = 0;
    char version[32] = "v0.1";
    char out[512] = {};
    bool rebuild = true;
    bool assets = false;              // put the art and sounds this game opens inside the folder, cooked (--assets)
    bool console = false;             // Windows: the game opens a debug console with its log (--console); off: one window, log in logs/
    int platform = 0;                 // 0 this PC, 1 Windows, 2 Android (kPlatforms)
    std::unique_ptr<platform::Process> process;
    std::string pending;              // a line not yet ended
    std::vector<std::string> lines;   // what it printed
    std::string archive, folder;      // the result, once done
    int exitCode = -1;
    int shotIn = -1;                  // KKE_EDITOR_EXPORT_SHOT: frames until the picture of the finished window
};

// What the export is for: this PC's own build, or a Windows or Android build made in its container (Docker).
struct PlatformChoice {
    const char* name;
    const char* arg; // export_game.py --platform
    const char* what;
};
constexpr PlatformChoice kPlatforms[] = {
    { "This PC", "host", "The build this editor runs from: a folder with the program and its libraries, and an archive, for this kind of PC." },
    { "Windows (.exe)", "windows", "A Windows 10/11 build made on this PC in the Windows build container (Docker, MinGW-w64): a folder with "
                                   "the .exe and every DLL beside it, and its .zip. One window, no console; the log goes to logs/." },
    { "Android (.apk)", "android", "An Android phone app (arm64) of this one game, made in the Android build container (Docker, NDK): "
                                   "install the .apk and it starts the game." },
};

ExportState& exportState() {
    static ExportState s;
    return s;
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

void listProjects(ExportState& s) {
    s.listed = true;
    s.programs = programsRoot();
    s.repo = projects::findRepo(s.programs);
    s.list.clear();
    if (s.repo.empty()) return;
    for (projects::Project& p : projects::list(s.repo, s.programs))
        if (!p.library && !p.target.empty() && p.scripts.empty()) s.list.push_back(std::move(p)); // a Lua-only project ships in its host; one not built yet is built first
    std::snprintf(s.out, sizeof s.out, "%s", (s.repo / "dist" / "export").string().c_str());
    // KKE_EDITOR_EXPORT_ASSETS=1 (tests, pictures, agents): the "Include assets" box ticked.
    if (const char* a = dev::env("KKE_EDITOR_EXPORT_ASSETS"); a && *a && *a != '0') s.assets = true;
    if (const char* c = dev::env("KKE_EDITOR_EXPORT_CONSOLE"); c && *c && *c != '0') s.console = true; // the "Show debug console" box ticked
    // KKE_EDITOR_EXPORT_FOR=windows|android (tests, pictures, agents): the For choice preset.
    if (const char* to = dev::env("KKE_EDITOR_EXPORT_FOR"); to && *to)
        for (int i = 0; i < int(std::size(kPlatforms)); ++i)
            if (std::string_view(kPlatforms[i].arg) == to) s.platform = i;
    // The project this editor was opened on, else the one whose program is running (by its name: every game's program
    // sits in the same bin/games folder, so the folder alone picked the last of them, Tennis, on the PC).
    const std::filesystem::path own = currentProjectFolder();
    for (size_t i = 0; i < s.list.size() && !own.empty(); ++i) {
        std::error_code ec;
        if (fs::equivalent(s.list[i].dir, own, ec)) s.pick = int(i);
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
            if (!line.empty() && line.front() == '{') { // the JSON line at the end: the result
                const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
                if (j.is_object() && j.value("ok", false)) {
                    s.archive = j.value("archive", std::string());
                    s.folder = j.value("folder", std::string());
                }
                continue;
            }
            s.lines.push_back(std::move(line));
        }
    }
    int code = 0;
    if (s.process->finished(&code)) {
        if (!s.pending.empty()) s.lines.push_back(s.pending);
        s.pending.clear();
        s.process.reset();
        s.exitCode = code;
        s.shotIn = 10; // the "Ready" line drawn a few frames first
        log::get("Editor")->info("export finished ({}): {}", code, s.archive.empty() ? std::string("no archive") : s.archive);
    }
}

bool startExport(ExportState& s, std::string* why) {
    const projects::Project& p = s.list[size_t(s.pick)];
    const std::string script = (s.repo / "tools" / "packaging" / "export_game.py").string();
    const std::string build = s.programs.parent_path().string();
#ifdef _WIN32
    const char* python = "python";
#else
    const char* python = "python3";
#endif
    const PlatformChoice& to = kPlatforms[s.platform];
    std::vector<std::string> args = { python, script, "--game", p.target, "--platform", to.arg, "--out", s.out, "--version", s.version, "--json" };
    if (s.platform == 0) args.insert(args.begin() + 2, { "--build", build }); // the others build in build-docker/<platform>/
    const bool notBuilt = p.program.empty(); // Export builds it first: no terminal, the log below shows the build
    if (s.rebuild || notBuilt) args.push_back("--rebuild");
    if (s.console && s.platform == 1) args.push_back("--console");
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
        if (why) *why = std::string("can't start ") + python + ": " + error;
        return false;
    }
    s.lines.clear();
    s.pending.clear();
    s.archive.clear();
    s.folder.clear();
    s.exitCode = -1;
    s.lines.push_back("export " + p.name + " (" + p.target + ") for " + to.name + (s.rebuild || notBuilt ? ", building it first" : "") +
                      (s.assets ? ", with the art and sounds it uses" : ""));
    return true;
}

} // namespace

void EditorModule::exportWindow() {
    ExportState& s = exportState();
    readOutput(s); // a running export keeps going with the window closed
    // KKE_EDITOR_EXPORT_SHOT=file.png (pictures): once the export has finished, a picture of the window, then the game quits.
    // A frame number came too early on a fast PC (still packing at frame 900); the end of the export doesn't.
    if (s.shotIn > 0 && --s.shotIn == 0) {
        s.shotIn = -1;
        if (const char* shot = dev::env("KKE_EDITOR_EXPORT_SHOT"); shot && *shot && m_app) {
            Application* app = m_app;
            app->saveScreenshot(shot, [app, path = std::string(shot)](bool ok, const std::string& error) {
                if (ok) log::get("Editor")->info("KKE_EDITOR_EXPORT_SHOT: {}", path);
                else log::get("Editor")->error("KKE_EDITOR_EXPORT_SHOT: {}", error);
                app->window().requestClose();
            });
        }
    }
    if (!m_exportOpen) return;
    if (!s.listed) listProjects(s);
    if (m_exportGo) { // the export.go step (tests and pictures): Export, as if clicked
        m_exportGo = false;
        std::string why;
        if (!s.list.empty() && !s.process && !startExport(s, &why)) s.lines = { why };
    }
    const float fs = gui::fontSize();
    gui::setNextWindowSize(glm::vec2(fs * 38.0f, fs * 26.0f), gui::Cond::Appearing);
    gui::setNextWindowPos(gui::mainViewport()->center(), gui::Cond::Appearing, glm::vec2(0.5f, 0.5f));
    static const std::string title = ui::title(nf::CodPackage, "Export Game");
    if (!gui::begin(title.c_str(), &m_exportOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::end();
        return;
    }
    if (s.list.empty()) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled(s.repo.empty() ? "The engine's source folder was not found next to this program (KKE_REPO names it): export runs its "
                                             "tools/packaging/export_game.py."
                                           : "No game or demo was found next to this program.");
        gui::popTextWrapPos();
        gui::end();
        return;
    }
    const bool running = s.process != nullptr;
    gui::beginDisabled(running);
    ui::fieldLabel("Game");
    gui::setNextItemWidth(fs * 16.0f);
    if (gui::beginCombo("##Game", s.list[size_t(s.pick)].title.c_str())) {
        for (size_t i = 0; i < s.list.size(); ++i)
            if (gui::selectable((s.list[i].title + "  (" + s.list[i].kind + (s.list[i].program.empty() ? ", not built yet" : "") + ")").c_str(), int(i) == s.pick))
                s.pick = int(i);
        gui::endCombo();
    }
    ui::explain("Game", "Which project to export: every game and demo. One that is not built yet is built first, here, and you watch it below. "
                        "Its program, its files and the libraries go in.");
    ui::fieldLabel("Version");
    gui::setNextItemWidth(fs * 8.0f);
    gui::inputText("##Version", s.version, sizeof s.version);
    ui::explain("Version", "Put in the folder's and the archive's names (letters, digits, '.', '_', '-'): v0.1, 2026-11-22.");
    ui::fieldLabel("Into");
    {
        // The folder, cut in the middle with "..." when it does not fit (the start and the end stay), the whole path in the
        // tooltip; Browse picks another folder.
        const float browse = gui::calcTextSize("Browse...").x + fs * 2.0f;
        const float room = std::max(fs * 6.0f, gui::contentRegionAvail().x - browse - fs * 0.6f);
        const std::string shown = elideMiddle(s.out, room);
        gui::alignTextToFramePadding();
        gui::text("%s", shown.c_str());
        if (gui::isItemHovered()) gui::setTooltip("%s", s.out);
        gui::sameLine();
        if (ui::button(nf::CodFolderOpened, "Browse...", "Choose the folder the export goes into.") && m_app)
            m_app->window().openFolderDialog([](const std::string& folder) {
                if (!folder.empty()) std::snprintf(exportState().out, sizeof exportState().out, "%s", folder.c_str());
            });
    }
    ui::explain("Into", "Where the export goes: <Into>/<platform>/<game>/ (zip that folder and send it) and its archive next to it.");
    ui::fieldLabel("For");
    gui::setNextItemWidth(fs * 12.0f);
    if (gui::beginCombo("##For", kPlatforms[s.platform].name)) {
        for (int i = 0; i < int(std::size(kPlatforms)); ++i) {
            if (gui::selectable(kPlatforms[i].name, i == s.platform)) {
                s.platform = i;
                if (i != 0) s.rebuild = true; // a container build is only there once it is made
            }
            ui::itemTip("%s", kPlatforms[i].what);
        }
        gui::endCombo();
    }
    ui::explain("For", "Where the game will run. Windows and Android are built here in Docker, the same containers tools/bake uses "
                       "(docs/BAKING.md): the first time makes the container (10-30 minutes), later exports only build this game.");
    gui::checkbox("Build it first", &s.rebuild);
    ui::explain("Build it first", "Build the game's program before packing it, so the export has your last change.");
    gui::checkbox("Include assets", &s.assets);
    ui::explain("Include assets", "Put the Synty art, animations and sounds this game really uses inside its folder, cooked so only this "
                                                "game reads them, and nothing it does not use (a few hundred MB, not the whole packs). Needs your packs "
                                                "(assets/synty, or KKE_ASSETS_DIR). Private: send the folder to friends, never publish it.");
    if (s.platform == 1) { // Windows
        gui::checkbox("Show debug console", &s.console);
        ui::explain("Show debug console", "Off (the default): the game opens one window and nothing else; what it does is written to the logs folder "
                                          "next to it. On: a black console window with the log opens next to the game every time it starts, "
                                          "for finding problems on a friend's PC.");
    }
    ui::hintf("%s", kPlatforms[s.platform].what);
    gui::endDisabled();
    if (running) {
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Info)), "Exporting...");
    } else if (ui::button(nf::CodPackage, "Export", "Run tools/packaging/export_game.py with these choices. Paid art never goes out: the art check refuses it.")) {
        std::string why;
        if (!startExport(s, &why)) s.lines = { why };
    }
    if (!running && !s.archive.empty()) {
        gui::sameLine();
        if (ui::button(nf::CodFolderOpened, "Show it", "Open the folder the export is in.")) {
            const std::string url = "file://" + fs::path(s.archive).parent_path().generic_string();
            platform::openUrl(url);
        }
    }
    gui::separator();
    gui::beginChild("exportLog", glm::vec2(0, 0), gui::ChildFlags::Borders);
    for (const std::string& l : s.lines) gui::textWrapped("%s", l.c_str());
    if (!running && s.exitCode >= 0) {
        if (s.exitCode == 0 && !s.archive.empty())
            gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "Ready: %s", s.archive.c_str());
        else
            ui::message(ui::Colour::Bad, ("The export stopped (exit " + std::to_string(s.exitCode) + "): the lines above say why.").c_str());
    }
    // Follow the end while it runs, and once more when it ends so the Ready line shows (unless scrolled up to read).
    if (running || gui::scrollY() >= gui::scrollMaxY() - 3.0f * gui::textLineHeightWithSpacing()) gui::setScrollHereY(1.0f);
    gui::endChild();
    gui::end();
}

} // namespace kke
