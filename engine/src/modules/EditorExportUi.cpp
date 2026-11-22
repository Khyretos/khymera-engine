// Export (task 66, docs/EDITOR.md "Export"): File > Export Game packs one project into a folder and an archive a player
// downloads and runs. The work is tools/packaging/export_game.py (the same for people, the editor and agents); this
// window picks the project, the version and where it goes, runs the script on its own and shows each line it prints.
#include "kke/modules/EditorModule.h"

#include "../ProjectList.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_process.h>
#include <imgui.h>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

namespace {

// The export window's state: the projects, the choices, the running script and what it printed.
struct ExportState {
    bool listed = false;
    fs::path repo, programs;
    std::vector<projects::Project> list; // the built ones
    int pick = 0;
    char version[32] = "v0.1";
    char out[512] = {};
    bool rebuild = true;
    SDL_Process* process = nullptr;
    std::string pending;              // a line not yet ended
    std::vector<std::string> lines;   // what it printed
    std::string archive, folder;      // the result, once done
    int exitCode = -1;
    int shotIn = -1;                  // KKE_EDITOR_EXPORT_SHOT: frames until the picture of the finished window
};

ExportState& exportState() {
    static ExportState s;
    return s;
}

void listProjects(ExportState& s) {
    s.listed = true;
    s.programs = programsRoot();
    s.repo = projects::findRepo(s.programs);
    s.list.clear();
    if (s.repo.empty()) return;
    for (projects::Project& p : projects::list(s.repo, s.programs))
        if (!p.library && !p.program.empty() && p.scripts.empty()) s.list.push_back(std::move(p)); // a Lua-only project ships in its host
    std::snprintf(s.out, sizeof s.out, "%s", (s.repo / "dist").string().c_str());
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
    SDL_IOStream* io = SDL_GetProcessOutput(s.process);
    char buf[4096];
    for (size_t n; io && (n = SDL_ReadIO(io, buf, sizeof buf)) > 0;) {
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
    if (SDL_WaitProcess(s.process, false, &code)) {
        if (!s.pending.empty()) s.lines.push_back(s.pending);
        s.pending.clear();
        SDL_DestroyProcess(s.process);
        s.process = nullptr;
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
    std::vector<std::string> args = { python, script, "--build", build, "--game", p.target, "--out", s.out, "--version", s.version, "--json" };
    if (s.rebuild) args.push_back("--rebuild");
    std::vector<const char*> argv;
    argv.reserve(args.size());
    for (const std::string& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, s.repo.string().c_str());
    s.process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!s.process) {
        if (why) *why = std::string("can't start ") + python + ": " + SDL_GetError();
        return false;
    }
    s.lines.clear();
    s.pending.clear();
    s.archive.clear();
    s.folder.clear();
    s.exitCode = -1;
    s.lines.push_back("export " + p.name + " (" + p.target + ")" + (s.rebuild ? ", building it first" : ""));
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
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(fs * 38.0f, fs * 26.0f), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    static const std::string title = ui::title(nf::CodPackage, "Export Game");
    if (!ImGui::Begin(title.c_str(), &m_exportOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    if (s.list.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled(s.repo.empty() ? "The engine's source folder was not found next to this program (KKE_REPO names it): export runs its "
                                             "tools/packaging/export_game.py."
                                           : "No project is built yet: build one (./kke build <name>), then export it.");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    const bool running = s.process != nullptr;
    ImGui::BeginDisabled(running);
    ImGui::SetNextItemWidth(fs * 16.0f);
    if (ImGui::BeginCombo("Game", s.list[size_t(s.pick)].title.c_str())) {
        for (size_t i = 0; i < s.list.size(); ++i)
            if (ImGui::Selectable((s.list[i].title + "  (" + s.list[i].kind + ")").c_str(), int(i) == s.pick)) s.pick = int(i);
        ImGui::EndCombo();
    }
    ui::explain("Game", "Which project to export: every game and demo that is built. Its program, its files and the libraries go in.");
    ImGui::SetNextItemWidth(fs * 8.0f);
    ImGui::InputText("Version", s.version, sizeof s.version);
    ui::explain("Version", "Put in the folder's and the archive's names (letters, digits, '.', '_', '-'): v0.1, 2026-11-22.");
    ImGui::SetNextItemWidth(-fs * 4.0f);
    ImGui::InputText("Into", s.out, sizeof s.out);
    ui::explain("Into", "The folder the export goes in: <game>-<version>-<platform>/ and its .tar.gz (.zip on Windows).");
    ImGui::Checkbox("Build it first", &s.rebuild);
    ui::explain("Build it first", "Build the game's program before packing it (cmake --build), so the export has your last change.");
    ImGui::TextDisabled("For %s: the platform this build is for (a Windows export comes from a Windows build).",
#ifdef _WIN32
                        "Windows"
#elif defined(__APPLE__)
                        "macOS"
#else
                        "Linux"
#endif
    );
    ImGui::EndDisabled();
    if (running) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Info)), "Exporting...");
    } else if (ui::button(nf::CodPackage, "Export", "Run tools/packaging/export_game.py with these choices. Paid art never goes out: the art check refuses it.")) {
        std::string why;
        if (!startExport(s, &why)) s.lines = { why };
    }
    if (!running && !s.archive.empty()) {
        ImGui::SameLine();
        if (ui::button(nf::CodFolderOpened, "Show it", "Open the folder the export is in.")) {
            const std::string url = "file://" + fs::path(s.archive).parent_path().generic_string();
            SDL_OpenURL(url.c_str());
        }
    }
    ImGui::Separator();
    ImGui::BeginChild("exportLog", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (const std::string& l : s.lines) ImGui::TextWrapped("%s", l.c_str());
    if (!running && s.exitCode >= 0) {
        if (s.exitCode == 0 && !s.archive.empty())
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Good)), "Ready: %s", s.archive.c_str());
        else
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "The export stopped (exit %d): the lines above say why.", s.exitCode);
    }
    // Follow the end while it runs, and once more when it ends so the Ready line shows (unless scrolled up to read).
    if (running || ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 3.0f * ImGui::GetTextLineHeightWithSpacing()) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

} // namespace kke
