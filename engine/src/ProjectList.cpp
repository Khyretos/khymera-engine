// Projects (ProjectList.h).
#include "ProjectList.h"
#include "khy/Parse.h"
#include "khy/AssetCatalog.h"
#include "khy/JsonRead.h"
#include "khy/Platform.h"
#include "khy/AssetIds.h"
#include "khy/UserData.h"
#include "khy/ProjectRegistry.h"
#include "khy/ProjectHealth.h"
#include "khy/Process.h"

#include "khy/RuntimeFolder.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <nlohmann/json.hpp>

#include <utility>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <system_error>
#include <thread>

namespace khy::projects {

namespace {
// What one run of a program was told for itself (pictures, recorded input, a frame to quit at, editor commands to run): a
// program it starts (a project from the launcher, the launcher from File > Open Another Project) starts without them.
constexpr const char* kRunOnlyEnvironment[] = { "KHY_SHOTS", "KHY_INPUT_PLAYBACK", "KHY_INPUT_RECORD", "KHY_QUIT_AT_FRAME", "KHY_EDITOR_RUN" };
} // namespace

namespace fs = std::filesystem;

namespace {
// <dir>/logs/editor-run.log for the editor about to start, the last run's kept beside it as editor-run-previous.log
// (G927: a restart replaced the log of the run whose panels had vanished, so nothing of it was left). "" when the
// folder can't be made.
std::string nextRunLog(const fs::path& dir) {
    const fs::path logs = dir / "logs";
    std::error_code ec;
    fs::create_directories(logs, ec); // R7 allowed: the logs folder of the project being opened
    if (ec) return {};
    const fs::path log = logs / "editor-run.log";
    if (fs::exists(log, ec)) fs::rename(log, logs / "editor-run-previous.log", ec); // R7 allowed: same folder; replaces the one before
    return log.string();
}
} // namespace

namespace {

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

bool isRepo(const fs::path& d) {
    std::error_code ec;
    // The engine's source folder: engine/include/khy too, as a build folder has demos/, games/ and engine/ of its own
    // (its object files). An installed Kreative Kompas (docs/INSTALL.md) has no engine/: its games/ and its install mark.
    if (!fs::is_directory(d / "games", ec)) return false;
    return (fs::is_directory(d / "demos", ec) && fs::is_directory(d / "engine" / "include" / "khy", ec)) || fs::exists(d / ".khy-install", ec);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

fs::path findRepo(const fs::path& from) {
    if (const char* r = std::getenv("KHY_REPO"); r && *r && isRepo(r)) return fs::path(r);
    std::error_code ec;
    // As given, then with links resolved: a build folder that is a link (build -> /elsewhere/kk-build) is found
    // through its real place too.
    const fs::path given = fs::absolute(from, ec).lexically_normal();
    for (const fs::path& start : { given, fs::weakly_canonical(given, ec) })
        for (fs::path d = start; !d.empty(); d = d.parent_path()) {
            if (isRepo(d)) return d;
            if (d == d.root_path()) break;
        }
    // A build folder somewhere else (build-release next to the source, or on another disk): its CMake cache names the
    // source folder it was made from (CMAKE_HOME_DIRECTORY), so a double-click on the program still finds the games.
    for (const fs::path& start : { given, fs::weakly_canonical(given, ec) })
        for (fs::path d = start; !d.empty(); d = d.parent_path()) {
            if (fs::exists(d / "CMakeCache.txt", ec)) {
                std::istringstream cache(readText(d / "CMakeCache.txt"));
                for (std::string line; std::getline(cache, line);)
                    if (line.rfind("CMAKE_HOME_DIRECTORY:", 0) == 0) {
                        const fs::path source = line.substr(line.find('=') + 1);
                        if (isRepo(source)) return source;
                    }
                break;
            }
            if (d == d.root_path()) break;
        }
    // A package (a download's folder, no source and no KHY_REPO): its games, demos and kits are the installer's payload in
    // install/ next to the programs (tools/packaging/install_layout.py --payload), or, laid out by install_layout.py, the
    // folder above bin/. Both have AGENT-RULES.md beside games/. Without this a packaged editor listed "0 games".
    auto bundle = [&](const fs::path& d) { return fs::is_directory(d / "games", ec) && fs::exists(d / "AGENT-RULES.md", ec); };
    for (const fs::path& start : { given, fs::weakly_canonical(given, ec) })
        for (fs::path d = start; !d.empty(); d = d.parent_path()) {
            if (bundle(d / "install")) return d / "install";
            if (bundle(d)) return d;
            if (d == d.root_path()) break;
        }
    return {};
}

fs::path findAgentTools(const fs::path& programs, const fs::path& project, std::vector<fs::path>* looked) {
    std::error_code ec;
    const auto has = [&](const fs::path& d) {
        if (d.empty()) return false;
        if (looked) looked->push_back(d);
        return fs::is_regular_file(d / "tools" / "agent" / "khy_assistant.py", ec);
    };
    if (const char* r = std::getenv("KHY_REPO"); r && *r && has(fs::path(r))) return fs::path(r);
    if (const fs::path repo = findRepo(programs); has(repo)) return repo;
    for (const fs::path& from : { programs, project }) {
        if (from.empty()) continue;
        const fs::path given = fs::absolute(from, ec).lexically_normal();
        for (const fs::path& start : { given, fs::weakly_canonical(given, ec) })
            for (fs::path d = start; !d.empty(); d = d.parent_path()) {
                if (has(d)) return d;
                if (has(d / "install")) return d / "install";
                if (d == d.root_path()) break;
            }
    }
    return {};
}

std::string targetOf(const std::string& text) {
    static const std::regex add(R"(^\s*khy_add_game\(\s*([A-Za-z0-9_]+|\$\{GAME_NAME\}))", std::regex::multiline);
    static const std::regex name(R"(set\(\s*GAME_NAME\s+([A-Za-z0-9_]+)\s*\))");
    std::smatch m;
    if (!std::regex_search(text, m, add)) return {};
    if (m[1] != "${GAME_NAME}") return m[1];
    return std::regex_search(text, m, name) ? std::string(m[1]) : std::string();
}


namespace {

// One project folder as a Project: its game.json, its program (built into `programs`), or the program it runs in.
// `starterHost`: a folder with no program of its own and no host (a folder someone made by hand) runs in the
// starter game, as an install's Lua-only games do.
Project readProject(const fs::path& d, const std::string& kind, const fs::path& programs, bool starterHost) {
    std::error_code ec;
    Project p;
    p.name = d.filename().string();
    p.kind = kind;
    p.title = p.name;
    p.dir = d;
    std::string host;
    if (fs::exists(d / "game.json", ec)) {
        const nlohmann::json j = nlohmann::json::parse(readText(d / "game.json"), nullptr, false);
        if (j.is_object()) {
            if (j.contains("title") && j["title"].is_string()) p.title = j["title"].get<std::string>();
            if (j.contains("description") && j["description"].is_string()) p.description = j["description"].get<std::string>();
            if (j.contains("tags") && j["tags"].is_array())
                for (const auto& t : j["tags"])
                    if (t.is_string()) p.tags.push_back(t.get<std::string>());
            if (j.contains("host") && j["host"].is_string()) host = j["host"].get<std::string>();
            if (j.contains("icon") && j["icon"].is_string() && !j["icon"].get<std::string>().empty()) {
                const fs::path icon = d / j["icon"].get<std::string>();
                if (fs::is_regular_file(icon, ec)) p.icon = icon;
            }
        }
    }
    p.target = targetOf(readText(d / "CMakeLists.txt"));
    p.library = p.target.empty() && host.empty() && std::find(p.tags.begin(), p.tags.end(), "library") != p.tags.end();
    if (p.target.empty() && host.empty() && starterHost && !p.library) host = "starter_game";
    const auto programOf = [&](const std::string& target) {
#ifdef _WIN32
        const std::string file = target + ".exe";
#else
        const std::string& file = target;
#endif
        for (const fs::path& candidate : { programs / (kind == "demo" ? "demos" : "games"), programs / "games", programs / "demos", programs })
            if (fs::is_regular_file(candidate / file, ec)) return candidate / file;
        return fs::path();
    };
    readProcess(p);
    if (!p.target.empty()) p.program = programOf(p.target);
    // A game whose own program is not built (an install has no compiler) but that names a host runs there.
    if (p.program.empty() && !host.empty()) {
        p.target = host;
        p.scripts = d / "scripts";
        p.program = programOf(host);
    }
    return p;
}

} // namespace

void readProcess(Project& p) {
    std::error_code ec;
    const fs::path file = p.dir / "process.gpmn.json";
    if (!fs::is_regular_file(file, ec)) return;
    p.process = file;
    p.processOk = false;
    const nlohmann::json j = nlohmann::json::parse(readText(file), nullptr, false);
    Process diagram;
    std::string error;
    if (j.is_discarded()) {
        p.processProblem = "process.gpmn.json is not JSON";
        return;
    }
    if (!Process::fromJson(j, diagram, &error)) {
        p.processProblem = error;
        return;
    }
    for (const ProcessProblem& problem : diagram.validate())
        if (problem.severity == ProcessSeverity::Error) {
            p.processProblem = problem.message;
            return;
        }
    p.processOk = true;
}

std::vector<Project> processGames(const std::vector<Project>& all) {
    std::vector<Project> out;
    for (const Project& p : all)
        if (!p.process.empty()) out.push_back(p);
    std::stable_sort(out.begin(), out.end(), [](const Project& a, const Project& b) {
        if (a.processOk != b.processOk) return a.processOk;
        return a.title < b.title;
    });
    return out;
}

std::vector<Project> list(const fs::path& repo, const fs::path& programs) {
    std::vector<Project> out;
    for (const auto& [kind, folder] : { std::pair<const char*, const char*>{ "demo", "demos" }, { "game", "games" } }) {
        std::error_code ec;
        std::vector<fs::path> dirs;
        for (fs::directory_iterator it(repo / folder, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec)) dirs.push_back(it->path());
        std::sort(dirs.begin(), dirs.end());
        for (const fs::path& d : dirs)
            if (fs::exists(d / "game.json", ec) || fs::exists(d / "CMakeLists.txt", ec)) out.push_back(readProject(d, kind, programs, false));
    }
    return out;
}

std::optional<Project> projectAt(const fs::path& folder, const fs::path& programs, std::string* why) {
    std::error_code ec;
    fs::path d = fs::weakly_canonical(fs::absolute(folder, ec), ec);
    // A file in a project (its game.json, a script) opens the project it is in.
    for (fs::path up = d; !up.empty(); up = up.parent_path()) {
        if (fs::exists(up / "game.json", ec)) {
            d = std::move(up);
            break;
        }
        if (up == up.root_path()) break;
    }
    if (!fs::is_directory(d, ec)) {
        if (why) *why = folder.string() + " is not a folder";
        return std::nullopt;
    }
    if (!fs::exists(d / "game.json", ec) && !fs::exists(d / "CMakeLists.txt", ec)) {
        if (why) *why = d.string() + " is not a game: a game's folder has a game.json (make one with New game)";
        return std::nullopt;
    }
    const std::string kind = d.parent_path().filename() == "demos" ? "demo" : "game";
    return readProject(d, kind, programs, true);
}

int exportChoice(std::vector<Project>& list, const fs::path& open, const fs::path& last, const fs::path& programs) {
    for (const fs::path& wanted : { open, last }) {
        if (wanted.empty()) continue;
        std::error_code ec;
        if (!fs::is_directory(wanted, ec)) continue;
        const std::optional<Project> p = projectAt(wanted, programs); // also a folder or file inside a project
        if (!p || p->library || p->target.empty()) continue;           // not a game that can be exported
        const Project& project = *p;
        for (size_t i = 0; i < list.size(); ++i)
            if (fs::equivalent(list[i].dir, project.dir, ec)) return int(i);
        list.insert(list.begin(), project);
        return 0;
    }
    return -1;
}

std::string folderArgument() {
    std::string arg;
#ifdef _WIN32
    // The command line as Windows keeps it: the program (quoted or not), then the rest; "%1" in the right-click entry
    // arrives quoted.
    const wchar_t* line = GetCommandLineW();
    if (!line) return {};
    std::wstring w = line;
    size_t at = 0;
    if (!w.empty() && w[0] == L'"') {
        at = w.find(L'"', 1);
        at = at == std::wstring::npos ? w.size() : at + 1;
    } else {
        at = w.find(L' ');
        if (at == std::wstring::npos) at = w.size();
    }
    std::wstring rest = w.substr(at);
    while (!rest.empty() && rest.front() == L' ') rest.erase(rest.begin());
    while (!rest.empty() && rest.back() == L' ') rest.pop_back();
    if (rest.size() >= 2 && rest.front() == L'"' && rest.back() == L'"') rest = rest.substr(1, rest.size() - 2);
    if (rest.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, rest.c_str(), int(rest.size()), nullptr, 0, nullptr, nullptr);
    arg.resize(size_t(n > 0 ? n : 0));
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, rest.c_str(), int(rest.size()), arg.data(), n, nullptr, nullptr);
#elif defined(__linux__)
    const std::string all = readText("/proc/self/cmdline"); // the arguments, each ended by a zero
    const size_t first = all.find('\0');
    if (first == std::string::npos || first + 1 >= all.size()) return {};
    arg = all.substr(first + 1, all.find('\0', first + 1) - first - 1);
#endif
    std::error_code ec;
    return !arg.empty() && fs::is_directory(arg, ec) ? arg : std::string();
}

bool startedAsEditor() {
    std::string self;
#ifdef _WIN32
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    self = fs::path(std::wstring(path, n)).stem().string();
#elif defined(__linux__)
    const std::string all = readText("/proc/self/cmdline"); // argv[0] as started: the link's name, khy_editor
    self = fs::path(all.substr(0, all.find('\0'))).stem().string();
#endif
    return self.rfind("khy_editor", 0) == 0;
}

std::vector<Opened> readOpened(const fs::path& file) {
    std::vector<Opened> out;
    const nlohmann::json j = nlohmann::json::parse(readText(file), nullptr, false);
    std::error_code ec;
    if (!j.is_array()) return out;
    for (const auto& f : j) {
        Opened o;
        if (f.is_string()) o.folder = f.get<std::string>(); // written before times were kept
        else if (f.is_object() && f.contains("folder") && f["folder"].is_string()) {
            o.folder = f["folder"].get<std::string>();
            if (f.contains("opened") && f["opened"].is_number_integer()) o.when = f["opened"].get<long long>();
        } else continue;
        if (fs::is_directory(o.folder, ec)) out.push_back(o);
    }
    return out;
}

std::vector<fs::path> readRecent(const fs::path& file) {
    std::vector<fs::path> out;
    for (const Opened& o : readOpened(file)) out.push_back(o.folder);
    return out;
}

namespace {
long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
void writeOpened(const fs::path& file, const std::vector<Opened>& list) {
    nlohmann::json j = nlohmann::json::array();
    for (const Opened& o : list) j.push_back({ { "folder", o.folder.string() }, { "opened", o.when } });
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream(file) << j.dump(1) << "\n";
}
} // namespace

void addRecent(const fs::path& file, const fs::path& folder) {
    std::error_code ec;
    const fs::path mine = fs::weakly_canonical(fs::absolute(folder, ec), ec);
    std::vector<Opened> list{ { mine, nowSeconds() } };
    for (const Opened& o : readOpened(file))
        if (o.folder != mine && list.size() < 12) list.push_back(o);
    writeOpened(file, list);
}

void removeRecent(const fs::path& file, const fs::path& folder) {
    std::error_code ec;
    const fs::path mine = fs::weakly_canonical(fs::absolute(folder, ec), ec);
    std::vector<Opened> list;
    for (const Opened& o : readOpened(file))
        if (o.folder != mine) list.push_back(o);
    writeOpened(file, list);
}

std::string ago(long long when, long long now) {
    if (when <= 0) return {};
    const long long d = std::max(0LL, now - when);
    auto n = [](long long v, const char* one) { return std::to_string(v) + " " + one + (v == 1 ? "" : "s") + " ago"; };
    if (d < 60) return "just now";
    if (d < 3600) return n(d / 60, "minute");
    if (d < 86400) return n(d / 3600, "hour");
    if (d < 2 * 86400) return "yesterday";
    if (d < 30 * 86400) return n(d / 86400, "day");
    const std::time_t t = static_cast<std::time_t>(when);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    return std::to_string(tm.tm_mday) + " " + months[tm.tm_mon % 12] + " " + std::to_string(tm.tm_year + 1900);
}

fs::path myProjectsFolder() {
#ifdef _WIN32
    const char* home = std::getenv("USERPROFILE");
    const fs::path base = home && *home ? fs::path(home) / "Documents" : fs::current_path();
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    const fs::path base = home && *home ? fs::path(home) / "Documents" : fs::current_path();
#else
    const char* home = std::getenv("HOME");
    const fs::path base = home && *home ? fs::path(home) : fs::current_path();
#endif
    return base / "Kreative Kompas Projects";
}

LauncherPrefs readLauncher(const fs::path& file, const fs::path& repo) {
    LauncherPrefs out;
    const nlohmann::json j = nlohmann::json::parse(readText(file), nullptr, false);
    auto paths = [&](const char* key, std::vector<fs::path>& into) {
        if (j.is_object() && j.contains(key) && j[key].is_array())
            for (const auto& f : j[key])
                if (f.is_string() && !f.get<std::string>().empty()) into.emplace_back(f.get<std::string>());
    };
    if (j.is_object() && j.contains("folders")) {
        paths("folders", out.folders);
        paths("hidden", out.hidden);
        return out;
    }
    out.folders.push_back(myProjectsFolder());
    if (!repo.empty()) {
        out.folders.push_back(repo / "games");
        out.folders.push_back(repo / "demos");
    }
    return out;
}

void writeLauncher(const fs::path& file, const LauncherPrefs& prefs) {
    nlohmann::json j = { { "folders", nlohmann::json::array() }, { "hidden", nlohmann::json::array() } };
    for (const fs::path& f : prefs.folders) j["folders"].push_back(f.string());
    for (const fs::path& f : prefs.hidden) j["hidden"].push_back(f.string());
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream(file) << j.dump(1) << "\n";
}

std::vector<Project> scan(const fs::path& folder, const fs::path& programs) {
    std::vector<Project> out;
    std::error_code ec;
    const std::string kind = folder.filename() == "demos" ? "demo" : "game";
    if (fs::exists(folder / "game.json", ec)) {
        out.push_back(readProject(folder, kind, programs, true));
        return out;
    }
    // The engine's own games/ and demos/ hold C++ games with a CMakeLists.txt and no game.json too.
    const bool engines = fs::is_directory(folder.parent_path() / "engine" / "include" / "khy", ec);
    const bool installed = fs::exists(folder.parent_path() / ".khy-install", ec); // an install's games/ (docs/INSTALL.md)
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const fs::path d = it->path();
        if (d.filename() == "template" && (engines || installed)) continue; // what New game copies, not a game to open
        if (fs::exists(d / "game.json", ec) || (engines && fs::exists(d / "CMakeLists.txt", ec)))
            out.push_back(readProject(d, kind, programs, !engines));
    }
    std::sort(out.begin(), out.end(), [](const Project& a, const Project& b) { return lower(a.title) < lower(b.title); });
    return out;
}

std::string kindOf(const fs::path& file) {
    static const std::map<std::string, std::string> byExt = {
        { ".lua", "scripts" },    { ".cpp", "code" },      { ".h", "code" },        { ".hpp", "code" },      { ".c", "code" },
        { ".cmake", "build" },    { ".json", "data" },     { ".yaml", "data" },     { ".yml", "data" },      { ".toml", "data" },
        { ".csv", "data" },       { ".tape", "data" },     { ".rml", "ui" },        { ".rcss", "ui" },       { ".md", "docs" },
        { ".txt", "docs" },       { ".glb", "models" },    { ".gltf", "models" },   { ".fbx", "models" },    { ".obj", "models" },
        { ".vox", "models" },     { ".kkm", "models" },    { ".anim", "animations" }, { ".kka", "animations" }, { ".bvh", "animations" },
        { ".png", "textures" },   { ".jpg", "textures" },  { ".jpeg", "textures" }, { ".ktx2", "textures" }, { ".dds", "textures" },
        { ".tga", "textures" },   { ".hdr", "textures" },  { ".exr", "textures" },  { ".webp", "textures" }, { ".wav", "sounds" },
        { ".ogg", "sounds" },     { ".mp3", "sounds" },    { ".flac", "sounds" },   { ".opus", "sounds" },   { ".vert", "shaders" },
        { ".frag", "shaders" },   { ".comp", "shaders" },  { ".glsl", "shaders" },  { ".ttf", "fonts" },     { ".otf", "fonts" },
        { ".webm", "videos" },    { ".mp4", "videos" },    { ".mkv", "videos" },    { ".mov", "videos" },    { ".avi", "videos" },
        { ".ogv", "videos" },     { ".m4v", "videos" },
    };
    if (file.filename() == "CMakeLists.txt") return "build";
    const std::string ext = lower(file.extension().string());
    const auto it = byExt.find(ext);
    if (it == byExt.end()) return "other";
    if (it->second == "models")
        for (const fs::path& part : file.parent_path()) {
            const std::string p = lower(part.string());
            if (p == "animations" || p == "anims" || p == "clips" || p == "mixamo") return "animations";
        }
    return it->second;
}

std::vector<std::pair<std::string, int>> countFiles(const fs::path& dir) {
    std::map<std::string, int> counts;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().filename().string().rfind('.', 0) == 0) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(ec)) ++counts[kindOf(it->path().lexically_relative(dir))];
    }
    std::vector<std::pair<std::string, int>> out(counts.begin(), counts.end());
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return out;
}

fs::path scriptsToRun(const Project& project) {
    if (!project.scripts.empty()) return project.scripts;
    std::error_code ec;
    if (fs::is_directory(project.dir / "scripts", ec)) return project.dir / "scripts";
    return {};
}

bool open(const Project& project, std::string* error) {
    if (project.library) {
        if (error) *error = project.name + " is a library that other projects build in: open one of them";
        return false;
    }
    if (project.program.empty()) {
        if (error) *error = project.name + " is not built yet: ./khy build " + (project.target.empty() ? project.name : project.target);
        return false;
    }
    platform::ProcessSpec spec;
    spec.args = { project.program.string() };
    spec.workingFolder = project.program.parent_path().string();
    spec.detached = true; // it keeps running on its own
    // The live link: the port this program was asked for (KHY_LIVE=<port>, a test or ./khy live driving the launcher) is
    // handed on, so the project answers on it once the launcher has closed (LiveLinkModule waits for the port); else any.
    std::string live = "1";
    if (const char* asked = std::getenv("KHY_LIVE"); asked && khy::toInt(asked) > 1) live = asked;
    spec.setEnvironment = { { "KHY_EDITOR", "1" }, { "KHY_LIVE", live }, { "KHY_PROJECT_DIR", project.dir.string() } };
    if (const fs::path scripts = scriptsToRun(project); !scripts.empty()) spec.setEnvironment.emplace_back("KHY_SCRIPTS_DIR", scripts.string());
    // What the project prints (the log library, a crash at the end) goes to <project>/logs/editor-run.log, the run before kept as
    // editor-run-previous.log (G927): the launcher used to throw it away, so an error at shutdown was never seen.
    if (std::string log = nextRunLog(project.dir); !log.empty()) spec.outputFile = std::move(log);
    // The project opens on its scene, not on the start screen; a picture run's or a test's settings stay with the launcher
    // (else the game would take the launcher's pictures, replay its recorded input or quit at its frame).
    spec.unsetEnvironment = { "KHY_EDITOR_PAGE", "KHY_OPEN" };
    spec.unsetEnvironment.insert(spec.unsetEnvironment.end(), std::begin(kRunOnlyEnvironment), std::end(kRunOnlyEnvironment));
    std::string why;
    if (!platform::Process::start(spec, &why)) {
        if (error) *error = "can't start " + spec.args[0] + ": " + why;
        return false;
    }
    return true;
}

namespace {
// This program's own file ("" when it can't be found). One replaced while it runs (a rebuild) is the new file.
std::filesystem::path selfProgram() {
    std::filesystem::path self;
#ifdef _WIN32
    wchar_t buf[4096];
    const unsigned long n = GetModuleFileNameW(nullptr, buf, 4096);
    if (n > 0 && n < 4096) self = std::filesystem::path(std::wstring(buf, n));
#else
    std::error_code ec;
    std::string path = std::filesystem::read_symlink("/proc/self/exe", ec).string();
    if (constexpr std::string_view gone = " (deleted)"; path.ends_with(gone)) path.erase(path.size() - gone.size());
    self = path;
#endif
    return self;
}
} // namespace

bool reopen(const std::filesystem::path& projectDir, uint16_t livePort, std::string* error) {
    const std::filesystem::path self = selfProgram();
    std::error_code ec;
    if (self.empty() || !std::filesystem::is_regular_file(self, ec)) {
        if (error) *error = "this program's file was not found";
        return false;
    }
    platform::ProcessSpec spec;
    spec.args = { self.string() };
    spec.workingFolder = self.parent_path().string();
    spec.detached = true;
    spec.setEnvironment = { { "KHY_EDITOR", "1" } };
    if (livePort) spec.setEnvironment.emplace_back("KHY_LIVE", std::to_string(livePort));
    if (!projectDir.empty()) {
        spec.setEnvironment.emplace_back("KHY_PROJECT_DIR", projectDir.string());
        if (std::string log = nextRunLog(projectDir); !log.empty()) spec.outputFile = std::move(log); // the last run's kept
    }
    spec.unsetEnvironment = { "KHY_EDITOR_PAGE", "KHY_OPEN" };
    spec.unsetEnvironment.insert(spec.unsetEnvironment.end(), std::begin(kRunOnlyEnvironment), std::end(kRunOnlyEnvironment));
    std::string why;
    if (!platform::Process::start(spec, &why)) {
        if (error) *error = "can't start " + spec.args[0] + ": " + why;
        return false;
    }
    return true;
}

bool openLauncher(std::string* error) {
    std::filesystem::path self = selfProgram();
    std::error_code ec;
    if (self.empty()) {
        if (error) *error = "this program's file was not found";
        return false;
    }
    // The editor's own program when it is there (bin/editor/khy_editor next to bin/games/): the launcher at its compact size,
    // with no game behind it. Else this program again, on its launcher page.
    {
        std::filesystem::path editor = self.parent_path().parent_path() / "editor" / "khy_editor";
        editor.replace_extension(self.extension()); // ".exe" on Windows
        if (std::filesystem::is_regular_file(editor, ec)) self = std::move(editor);
    }
    platform::ProcessSpec spec;
    spec.args = { self.string() };
    spec.workingFolder = self.parent_path().string();
    spec.detached = true;
    spec.setEnvironment = { { "KHY_EDITOR", "1" }, { "KHY_EDITOR_PAGE", "projects" } };
    spec.unsetEnvironment = { "KHY_PROJECT_DIR", "KHY_OPEN", "KHY_SCRIPTS_DIR" };
    spec.unsetEnvironment.insert(spec.unsetEnvironment.end(), std::begin(kRunOnlyEnvironment), std::end(kRunOnlyEnvironment));
    std::string why;
    if (!platform::Process::start(spec, &why)) {
        if (error) *error = "can't start " + spec.args[0] + ": " + why;
        return false;
    }
    return true;
}

std::string nameProblem(const std::filesystem::path& repo, const std::string& name) {
    if (name.empty()) return "give it a name, e.g. my_game";
    if (name.front() < 'a' || name.front() > 'z') return "start with a lower-case letter";
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return "use lower-case letters, digits and _ only";
    std::error_code ec;
    if (std::filesystem::exists(repo / "games" / name, ec) || std::filesystem::exists(repo / "demos" / name, ec))
        return "a project named " + name + " is already there";
    return {};
}

// "my_game" -> "My Game".
std::string titleOf(const std::string& name) {
    std::string out;
    bool up = true;
    for (const char c : name) {
        if (c == '_') {
            out += ' ';
            up = true;
        } else {
            out += up ? char(std::toupper(static_cast<unsigned char>(c))) : c;
            up = false;
        }
    }
    return out;
}

namespace {
// A Lua game from the template: its Lua, art, animations and docs, run by the starter game's program (game.json
// "host"), like two_d_demo (docs/INSTALL.md). No compiler needed: what an installed editor makes, and what New project
// makes outside the engine's games/.
bool copyTemplate(const std::filesystem::path& repo, const std::filesystem::path& to, const std::string& name, const std::string& title,
                  std::string* error) {
    namespace fs = std::filesystem;
    const fs::path from = repo / "games" / "template";
    std::error_code ec;
    if (!fs::exists(from / "game.json", ec)) {
        if (error) *error = "the starter template (games/template) was not found next to this program";
        return false;
    }
    fs::create_directories(to, ec);
    for (fs::directory_iterator d(from, ec), end; !ec && d != end; d.increment(ec)) {
        const std::string leaf = d->path().filename().string();
        if (leaf == "src" || leaf == "CMakeLists.txt") continue; // the C++ half needs a compiler
        fs::copy(d->path(), to / leaf, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) break;
    }
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(readText(to / "game.json"), nullptr, false);
    if (ec || !j.is_object()) {
        if (error) *error = "couldn't copy games/template" + (ec ? ": " + ec.message() : std::string());
        return false;
    }
    j["id"] = "local." + name;
    j["title"] = title;
    j["description"] = "A new game made from the starter template.";
    j["tags"] = nlohmann::ordered_json::array();
    j["host"] = "starter_game";
    std::ofstream(to / "game.json") << j.dump(2) << "\n";
    std::ofstream(to / "README.md") << "# " << title << "\n\nMade with Khymera Engine from the starter template. Its level, rules and controls are the\n"
                                       "Lua files in scripts/; they reload while the game runs.\n";
    return true;
}

bool makeLuaOnly(const std::filesystem::path& repo, const std::string& name, std::string* error) {
    return copyTemplate(repo, repo / "games" / name, name, titleOf(name), error);
}
} // namespace

std::string folderNameOf(const std::string& title) {
    // Letters with accents become their plain letter (Ü -> u, é -> e, ß -> ss, æ -> ae), so "Ünicode kit" keeps its
    // first letter (b58 sweep: "nicode_kit"). U+00C0..U+00FF, as UTF-8; other non-ASCII letters part words.
    static constexpr const char* kLatin1[64] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",  // C0..CF
        "d", "n", "o", "o", "o", "o", "o", "",  "o", "u", "u", "u", "u", "y", "th", "ss", // D0..DF (D7 is x, a sign)
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",  // E0..EF
        "d", "n", "o", "o", "o", "o", "o", "",  "o", "u", "u", "u", "u", "y", "th", "y",  // F0..FF (F7 is a sign)
    };
    std::string out;
    auto gap = [&] {
        if (!out.empty() && out.back() != '_') out += '_';
    };
    for (size_t i = 0; i < title.size(); ++i) {
        const unsigned char u = static_cast<unsigned char>(title[i]);
        if (u < 128) {
            if (std::isalnum(u)) out += char(std::tolower(u));
            else gap();
            continue;
        }
        // A two-byte UTF-8 letter of Latin-1 (C3 80..C3 BF): its plain letter.
        if (u == 0xC3 && i + 1 < title.size()) {
            const unsigned char v = static_cast<unsigned char>(title[i + 1]);
            if (v >= 0x80 && v <= 0xBF) {
                ++i;
                if (const char* plain = kLatin1[v - 0x80]; *plain) out += plain;
                else gap();
                continue;
            }
        }
        // Any other character: skip its continuation bytes, and it parts words.
        while (i + 1 < title.size() && (static_cast<unsigned char>(title[i + 1]) & 0xC0) == 0x80) ++i;
        gap();
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    // Digits may lead ("3d base" -> 3d_base, b58 sweep: it became d_base, so an engine kit's name was not seen).
    while (!out.empty() && out.front() == '_') out.erase(out.begin());
    return out;
}

std::string nameProblemIn(const std::filesystem::path& folder, const std::string& name) {
    if (name.empty()) return "give it a name with at least one letter, e.g. My Game";
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return "use letters, digits and spaces";
    std::error_code ec;
    if (std::filesystem::exists(folder / name, ec)) return "there is already a folder named " + name + " in " + folder.string();
    return {};
}

std::filesystem::path ownKitsFolder() {
    if (const char* own = std::getenv("KHY_USER_KITS"); own && *own) return own;
    const std::string data = userDataFolder("kits");
    return data.empty() ? std::filesystem::path() : std::filesystem::path(data);
}

std::vector<Kit> kits(const std::filesystem::path& repo) {
    namespace fs = std::filesystem;
    std::vector<Kit> out;
    auto scanKits = [&](const fs::path& folder, bool own) {
        std::vector<Kit> found;
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const nlohmann::json j = nlohmann::json::parse(readText(it->path() / "kit.json"), nullptr, false);
            if (!j.is_object()) continue;
            Kit k;
            k.name = it->path().filename().string();
            if (own && std::any_of(out.begin(), out.end(), [&](const Kit& e) { return e.name == k.name; })) continue;
            k.dir = it->path();
            k.title = jsonread::text(j, "title", k.name);
            k.description = jsonread::text(j, "description");
            if (const auto order = j.find("order"); order != j.end() && order->is_number()) k.order = order->get<int>();
            else k.order = 100;
            k.own = own;
            found.push_back(k);
        }
        std::sort(found.begin(), found.end(), [](const Kit& a, const Kit& b) { return a.order != b.order ? a.order < b.order : a.name < b.name; });
        out.insert(out.end(), found.begin(), found.end());
    };
    if (!repo.empty()) scanKits(repo / "kits", false);
    if (const fs::path own = ownKitsFolder(); !own.empty()) scanKits(own, true);
    return out;
}

bool exportKit(const std::filesystem::path& repo, const std::filesystem::path& project, const std::filesystem::path& intoFolder,
               const std::string& title, const std::string& description, std::filesystem::path* made, std::string* error) {
    namespace fs = std::filesystem;
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const std::string name = folderNameOf(title);
    if (name.empty()) return fail("Give the kit a name first.");
    if (intoFolder.empty()) return fail("There is no folder for your own kits on this computer.");
    std::error_code ec;
    if (!repo.empty() && fs::exists(repo / "kits" / name / "kit.json", ec))
        return fail("\"" + title + "\" is the name of a kit that comes with the engine. Pick another name.");
    // Its title too ("3D base"): New project would list two kits by one name.
    for (const Kit& k : kits(repo))
        if (!k.own && folderNameOf(k.title) == name)
            return fail("\"" + title + "\" is the name of a kit that comes with the engine. Pick another name.");
    if (!fs::is_regular_file(project / "game.json", ec)) return fail("No project is open (it has no game.json).");
    // The files: everything a person made, in the order a folder listing shows them.
    std::vector<std::string> files;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string leaf = it->path().filename().string();
        if (it->is_directory(ec)) {
            if (assetids::skipFolder(leaf) || (it.depth() == 0 && (leaf == "dist" || leaf == "exports"))) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel == "game.json" || rel == "README.md") continue; // a new project has its own
        files.push_back(rel);
    }
    if (ec) return fail("couldn't read " + project.string() + ": " + ec.message());
    std::sort(files.begin(), files.end());
    if (files.empty()) return fail("The project has no files to put in a kit yet (only its game.json).");
    // Into a fresh folder: an earlier kit of this name is replaced, so the kit is always the project as it is now.
    const fs::path dir = intoFolder / name;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    if (ec) return fail("couldn't make " + dir.string() + ": " + ec.message());
    for (const std::string& rel : files) {
        fs::create_directories((dir / rel).parent_path(), ec);
        fs::copy_file(project / rel, dir / rel, fs::copy_options::overwrite_existing, ec);
        if (ec) return fail("couldn't copy " + rel + ": " + ec.message());
    }
    nlohmann::ordered_json about = nlohmann::ordered_json::object();
    about["title"] = title;
    about["description"] = description.empty() ? "Made from " + project.filename().string() + "." : description;
    about["order"] = 200;
    about["include"] = files;
    std::ofstream(dir / "kit.json") << about.dump(2) << "\n";
    const nlohmann::ordered_json game = nlohmann::ordered_json::parse(readText(project / "game.json"), nullptr, false);
    nlohmann::ordered_json lists = nlohmann::ordered_json::object();
    if (game.is_object())
        for (const char* key : { "modules", "packs", "tags", "mood" })
            if (game.contains(key)) lists[key] = game[key];
    std::ofstream(dir / "game.json") << lists.dump(2) << "\n";
    if (made) *made = dir;
    return true;
}

bool applyKit(const std::filesystem::path& repo, const std::string& kitName, const std::filesystem::path& project, std::string* error) {
    namespace fs = std::filesystem;
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code found;
    const fs::path kit = fs::exists(repo / "kits" / kitName / "kit.json", found) || ownKitsFolder().empty() ? repo / "kits" / kitName
                                                                                                            : ownKitsFolder() / kitName;
    const nlohmann::json about = nlohmann::json::parse(readText(kit / "kit.json"), nullptr, false);
    if (!about.is_object()) return fail("no starter kit named " + kitName + " (kits/" + kitName + "/kit.json)");
    // A 3D kit into a 2D game: a 2D game runs no 3D (R9), so the kit's scripts would call a world that is not there
    // ("attempt to call a nil value (field 'box')", U3 sweep b54), also after the game opens again. Refused before a
    // file is copied, with what to do instead.
    {
        const nlohmann::json mine = nlohmann::json::parse(readText(project / "game.json"), nullptr, false);
        const nlohmann::json theirs = nlohmann::json::parse(readText(kit / "game.json"), nullptr, false);
        auto has = [](const nlohmann::json& j, const char* list, const char* what) {
            if (!j.is_object() || !j.contains(list) || !j[list].is_array()) return false;
            for (const auto& v : j[list])
                if (v.is_string() && v.get<std::string>() == what) return true;
            return false;
        };
        const bool needs3d = has(theirs, "modules", "Player") || has(theirs, "modules", "RigidBodies") || has(theirs, "modules", "Models");
        if (has(mine, "tags", "2d") && !has(theirs, "tags", "2d") && needs3d) {
            const std::string title = about.value("title", kitName);
            return fail("The " + title + " kit is for 3D games, and this game is 2D (a 2D game runs no 3D, so its scripts could not "
                        "work here). Nothing was changed. For a 3D game, make a new project with the " + title + " kit (New project).");
        }
    }
    std::error_code ec;
    auto copyOne = [&](const fs::path& from, const fs::path& rel) {
        const fs::path to = project / rel;
        if (fs::exists(to, ec)) return true; // the project's own file stays
        fs::create_directories(to.parent_path(), ec);
        fs::copy(from, to, fs::copy_options::recursive, ec);
        return !ec;
    };
    // Its own files, and files from elsewhere in the engine (the 3D base is the starter template's scripts).
    if (about.contains("include") && about["include"].is_array())
        for (const auto& f : about["include"])
            if (f.is_string() && !copyOne(kit / f.get<std::string>(), f.get<std::string>()))
                return fail("couldn't copy " + f.get<std::string>() + ": " + ec.message());
    if (about.contains("from") && about["from"].is_string() && about.contains("files") && about["files"].is_array())
        for (const auto& f : about["files"])
            if (f.is_string() && !copyOne(repo / about["from"].get<std::string>() / f.get<std::string>(), f.get<std::string>()))
                return fail("couldn't copy " + f.get<std::string>() + ": " + ec.message());
    // "copy": files of the engine's own asset folders, each into the project at the same place (the 3D base's character
    // and animations: assets/animations/UAL1_Standard.fbx). The project then owns them (docs/ISOLATION.md). A file this
    // machine doesn't have is skipped: the game says so on start (PlayerBody), the kit does not fail.
    // The file is looked for in the repository, then in the folder KHY_ASSET_ROOT names, then in the program's own
    // runtime folder (a packaged editor: play/runtime/assets/... holds it even when the repository it was pointed at
    // does not, mouse test 2026-11-25: a new 3D base had no model).
    if (about.contains("copy") && about["copy"].is_array())
        for (const auto& f : about["copy"]) {
            if (!f.is_string()) continue;
            const std::string rel = f.get<std::string>();
            std::vector<fs::path> where = { repo / rel };
            if (const char* root = assetRootSetting()) where.push_back(fs::path(root) / rel);
            if (const char* runtime = runtimeBasePath()) where.push_back(fs::path(runtime) / rel);
            for (const fs::path& from : where) {
                if (!fs::is_regular_file(from, ec)) continue;
                if (!copyOne(from, rel)) return fail("couldn't copy " + rel + ": " + ec.message());
                break;
            }
        }
    if (!about.contains("include") && !about.contains("files") && fs::is_directory(kit / "scripts", ec)) // a kit that is its scripts/ folder
        for (fs::directory_iterator it(kit / "scripts", ec), end; !ec && it != end; it.increment(ec))
            copyOne(it->path(), fs::path("scripts") / it->path().filename());
    // game.json: the kit's lists joined into the project's.
    nlohmann::ordered_json game = nlohmann::ordered_json::parse(readText(project / "game.json"), nullptr, false);
    if (!game.is_object()) game = nlohmann::ordered_json::object();
    const nlohmann::ordered_json add = nlohmann::ordered_json::parse(readText(kit / "game.json"), nullptr, false);
    auto join = [&](const char* key) {
        if (!add.is_object() || !add.contains(key) || !add[key].is_array()) return;
        if (!game.contains(key) || !game[key].is_array()) game[key] = nlohmann::ordered_json::array();
        for (const auto& v : add[key])
            if (std::find(game[key].begin(), game[key].end(), v) == game[key].end()) game[key].push_back(v);
    };
    join("modules");
    join("packs");
    join("tags");
    if (add.is_object() && add.contains("mood") && add["mood"].is_string() && !game.contains("mood")) game["mood"] = add["mood"];
    if (!game.contains("kits") || !game["kits"].is_array()) game["kits"] = nlohmann::ordered_json::array();
    if (std::find(game["kits"].begin(), game["kits"].end(), kitName) == game["kits"].end()) game["kits"].push_back(kitName);
    if (!game.contains("host") && !fs::exists(project / "CMakeLists.txt", ec)) game["host"] = "starter_game";
    std::ofstream(project / "game.json") << game.dump(2) << "\n";
    return true;
}

bool makeIn(const std::filesystem::path& repo, const std::filesystem::path& folder, const std::string& name, const std::string& title,
            const std::string& kit, std::string* error) {
    namespace fs = std::filesystem;
    if (const std::string why = nameProblemIn(folder, name); !why.empty()) {
        if (error) *error = why;
        return false;
    }
    const fs::path dir = folder / name;
    std::error_code ec;
    fs::create_directories(dir / "scripts", ec);
    fs::create_directories(dir / "assets", ec);
    if (ec) {
        if (error) *error = "couldn't make " + dir.string() + ": " + ec.message();
        return false;
    }
    const std::string shown = title.empty() ? titleOf(name) : title;
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    j["id"] = "local." + name;
    j["title"] = shown;
    j["description"] = "A new game.";
    j["version"] = "0.1.0";
    j["host"] = "starter_game";
    std::ofstream(dir / "game.json") << j.dump(2) << "\n";
    std::ofstream(dir / "README.md") << "# " << shown << "\n\nMade with Khymera Engine. Its level, rules and controls are the Lua files in\n"
                                        "scripts/; they reload while the game runs. Its pictures, models and sounds go in assets/.\n";
    if (!applyKit(repo, kit.empty() ? "blank" : kit, dir, error)) return false;
    // Its .khy/ registry from the start (the project's id, khy/ProjectRegistry.h), not only from its first save: tools and
    // the analyzer find a new project as they find any other (mouse test 2026-11-25).
    std::string why;
    if (!project::ensureInfo(dir, &why)) {
        if (error) *error = "couldn't make " + (dir / ".khy").string() + ": " + why;
        return false;
    }
    // .khy/ (the project's id, and an id for each of its files) exists from the first moment, not on first use.
    project::HealthOptions ids;
    ids.fix = true;
    project::analyze(dir, ids);
    return true;
}

bool shippedProject(const fs::path& folder, const fs::path& programs) {
    std::error_code ec;
    if (folder.empty()) return false;
    const fs::path f = fs::weakly_canonical(folder, ec);
    auto inside = [&](const fs::path& root) {
        if (root.empty()) return false;
        std::error_code e;
        const fs::path rel = f.lexically_relative(fs::weakly_canonical(root, e));
        return !rel.empty() && *rel.begin() != ".." && rel != ".";
    };
    const fs::path repo = findRepo(programs);
    return inside(programs) || (!repo.empty() && (inside(repo / "games") || inside(repo / "demos")));
}

std::optional<fs::path> makeOwnCopy(const Project& from, const fs::path& scriptsNow, const fs::path& intoFolder, std::string* error) {
    std::error_code ec;
    const fs::path src = from.dir;
    if (!fs::is_directory(src, ec)) {
        if (error) *error = src.string() + " is not a folder";
        return std::nullopt;
    }
    fs::create_directories(intoFolder, ec);
    const std::string base = (from.name.empty() ? src.filename().string() : from.name) + "_copy";
    fs::path dest = intoFolder / base;
    for (int n = 2; fs::exists(dest, ec); ++n) dest = intoFolder / (base + "_" + std::to_string(n));
    fs::create_directories(dest, ec);
    if (ec) {
        if (error) *error = "couldn't make " + dest.string() + ": " + ec.message();
        return std::nullopt;
    }
    const bool ownScripts = !scriptsNow.empty() && fs::is_directory(scriptsNow, ec);
    for (const fs::directory_entry& e : fs::directory_iterator(src, fs::directory_options::skip_permission_denied, ec)) {
        const std::string n = e.path().filename().string();
        // The engine's side of the game stays behind: its C++, its build, its notes about the original.
        if (n == "src" || n == "CMakeLists.txt" || n == ".khy" || n == ".git" || n.rfind("build", 0) == 0) continue;
        if (n == "scripts" && ownScripts) continue;
        std::error_code e2;
        fs::copy(e.path(), dest / n, fs::copy_options::recursive | fs::copy_options::skip_existing, e2);
        if (e2) {
            if (error) *error = "couldn't copy " + e.path().string() + ": " + e2.message();
            return std::nullopt;
        }
    }
    if (ownScripts) {
        fs::copy(scriptsNow, dest / "scripts", fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) {
            if (error) *error = "couldn't copy the scripts from " + scriptsNow.string() + ": " + ec.message();
            return std::nullopt;
        }
    }
    // A compiled game's copy runs in the game's own program, with the copy's scripts (KHY_SCRIPTS_DIR).
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(readText(dest / "game.json"), nullptr, false);
    if (!j.is_object()) j = nlohmann::ordered_json::object();
    if (!j.contains("host") && !from.target.empty()) j["host"] = from.target;
    const std::string title = j.contains("title") && j["title"].is_string() ? j["title"].get<std::string>() : (from.title.empty() ? from.name : from.title);
    j["title"] = title + " (my copy)";
    // Its own id, so its saves and settings never mix with the original's.
    if (j.contains("id") && j["id"].is_string()) j["id"] = j["id"].get<std::string>() + "." + dest.filename().string();
    std::ofstream out(dest / "game.json");
    out << j.dump(2) << "\n";
    if (!out) {
        if (error) *error = "couldn't write " + (dest / "game.json").string();
        return std::nullopt;
    }
    return dest;
}

std::optional<fs::path> userCopyToOpen(const Project& p, const fs::path& programs, const fs::path& intoFolder, bool* made, std::string* error) {
    if (made) *made = false;
    std::error_code ec;
    const fs::path repo = findRepo(programs);
    if (!shippedProject(p.dir, programs) || (!repo.empty() && fs::is_directory(repo / "engine" / "include" / "khy", ec))) return std::nullopt;
    const std::string original = fs::weakly_canonical(p.dir, ec).generic_string();
    // The copy made before: its game.json says where it came from.
    for (fs::directory_iterator it(intoFolder, ec), end; !ec && it != end; it.increment(ec)) {
        const nlohmann::json j = nlohmann::json::parse(readText(it->path() / "game.json"), nullptr, false);
        if (j.is_object() && j.value("copiedFrom", std::string()) == original) return it->path();
    }
    std::optional<fs::path> copy = makeOwnCopy(p, {}, intoFolder, error);
    if (!copy) return fs::path();
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(readText(*copy / "game.json"), nullptr, false);
    if (j.is_object()) {
        j["copiedFrom"] = original;
        std::ofstream(*copy / "game.json") << j.dump(2) << "\n";
    }
    if (made) *made = true;
    return copy;
}

bool setManifestText(const std::filesystem::path& dir, const std::string& key, const std::string& value, std::string* error) {
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(readText(dir / "game.json"), nullptr, false);
    if (!j.is_object()) j = nlohmann::ordered_json::object(); // a folder with only a CMakeLists.txt gets one
    j[key] = value;
    std::ofstream out(dir / "game.json");
    out << j.dump(2) << "\n";
    if (!out) {
        if (error) *error = "couldn't write " + (dir / "game.json").string();
        return false;
    }
    return true;
}

bool setIcon(const std::filesystem::path& dir, const std::filesystem::path& picture, std::string* error) {
    namespace fs = std::filesystem;
    const std::string ext = lower(picture.extension().string());
    if (ext != ".png" && ext != ".jpg" && ext != ".jpeg") {
        if (error) *error = "an icon is a .png or .jpg picture (square, 256 x 256 looks best)";
        return false;
    }
    const std::string leaf = "icon" + ext;
    std::error_code ec;
    if (!fs::equivalent(picture, dir / leaf, ec)) fs::copy_file(picture, dir / leaf, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        if (error) *error = "couldn't copy the picture: " + ec.message();
        return false;
    }
    return setManifestText(dir, "icon", leaf, error);
}

bool make(const std::filesystem::path& repo, const std::string& name, std::string* error) {
    if (const std::string why = nameProblem(repo, name); !why.empty()) {
        if (error) *error = why;
        return false;
    }
    std::error_code exists;
    if (!std::filesystem::exists(repo / "engine" / "CMakeLists.txt", exists)) return makeLuaOnly(repo, name, error);
    const std::string define = "-DNAME=" + name, script = (repo / "tools" / "new_game.cmake").string();
    platform::ProcessSpec spec;
    spec.args = { "cmake", define, "-P", script };
    spec.workingFolder = repo.string();
    spec.captureOutput = true;
    std::string why;
    std::unique_ptr<platform::Process> process = platform::Process::start(spec, &why);
    if (!process) {
        if (error) *error = "can't start cmake: " + why;
        return false;
    }
    // A copy of a small folder: under a second.
    std::string text;
    int code = -1;
    char buf[4096];
    for (;;) {
        const size_t got = process->readOutput(buf, sizeof buf);
        if (got > 0) {
            text.append(buf, got);
            continue;
        }
        if (process->finished(&code)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (code != 0) {
        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
        if (error) *error = text.substr(text.rfind('\n') == std::string::npos ? 0 : text.rfind('\n') + 1);
        return false;
    }
    return true;
}

std::filesystem::path buildFolder(const std::filesystem::path& programs) {
    std::error_code ec;
    if (const char* b = std::getenv("KHY_BUILD"); b && *b && std::filesystem::exists(std::filesystem::path(b) / "CMakeCache.txt", ec)) return b;
    // programs is <build>/bin (or a folder under it): walk up to the folder with the CMake cache.
    for (std::filesystem::path at = std::filesystem::weakly_canonical(programs, ec); !at.empty(); at = at.parent_path()) {
        if (std::filesystem::exists(at / "CMakeCache.txt", ec)) return at;
        if (at == at.parent_path()) break;
    }
    return {};
}

std::unique_ptr<BuildJob> BuildJob::start(const Project& project, const std::filesystem::path& programs, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return std::unique_ptr<BuildJob>();
    };
    if (project.target.empty()) return fail(project.name + " has no program to build (a library, or a Lua game that runs in another).");
    const std::filesystem::path build = buildFolder(programs);
    if (build.empty())
        return fail("This engine has no build folder (an install): it can't compile C++ games. Lua games run without building; for " +
                    project.name + " get the engine's source (docs/BUILDING.md).");
    platform::ProcessSpec spec;
    spec.args = { "cmake", "--build", build.string(), "--target", project.target };
    spec.captureOutput = true;
    std::string why;
    std::unique_ptr<BuildJob> job(new BuildJob());
    job->m_process = platform::Process::start(spec, &why);
    if (!job->m_process) return fail("can't start cmake (is it installed?): " + why);
    job->m_target = project.target;
    return job;
}

BuildJob::~BuildJob() = default;

bool BuildJob::poll() {
    if (m_done || !m_process) return true;
    char buf[8192];
    for (size_t got; (got = m_process->readOutput(buf, sizeof buf)) > 0;) m_output.append(buf, got);
    // The last whole line, and ninja's [done/all] in it.
    if (const size_t end = m_output.find_last_of('\n'); end != std::string::npos && end > 0) {
        const size_t before = m_output.find_last_of('\n', end - 1);
        const size_t from = before == std::string::npos ? 0 : before + 1;
        m_line = m_output.substr(from, end - from);
        const size_t slash = m_line.find('/'), close = m_line.find(']');
        if (!m_line.empty() && m_line[0] == '[' && slash != std::string::npos && close != std::string::npos && slash < close) {
            const float doneSteps = std::strtof(m_line.c_str() + 1, nullptr), all = std::strtof(m_line.c_str() + slash + 1, nullptr);
            if (all > 0.0f) m_progress = std::clamp(doneSteps / all, 0.0f, 1.0f);
        }
    }
    if (m_process->finished(&m_code)) {
        for (size_t got; (got = m_process->readOutput(buf, sizeof buf)) > 0;) m_output.append(buf, got);
        m_done = true;
        if (m_code == 0) m_progress = 1.0f;
    }
    return m_done;
}

std::string BuildJob::status() const {
    if (m_done && m_code != 0) {
        if (const size_t e = m_output.find(": error:"); e != std::string::npos) {
            const size_t before = m_output.rfind('\n', e);
            const size_t from = before == std::string::npos ? 0 : before + 1;
            const size_t to = m_output.find('\n', e);
            return m_output.substr(from, (to == std::string::npos ? m_output.size() : to) - from);
        }
        return "the build failed (exit code " + std::to_string(m_code) + "): " + m_line;
    }
    return m_line;
}

} // namespace khy::projects

namespace khy {

namespace {
// The running program's file name without a folder ("cloth_demo"), "" when the system won't say.
std::string ownProgramName() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[4096];
    const unsigned long n = GetModuleFileNameW(nullptr, buf, 4096);
    return n == 0 || n >= 4096 ? std::string() : std::filesystem::path(std::wstring(buf, n)).stem().string();
#else
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : self.filename().string();
#endif
}
} // namespace

std::filesystem::path currentProjectFolder() {
    namespace projects = khy::projects;
    if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project) return std::filesystem::path(project);
    // Without KHY_PROJECT_DIR the answer means reading every project's project.json, and the editor asks many times a
    // frame (source control, the title, saves): most of its 7651 allocations a frame on the PC (pf6d). The program and its
    // games folder don't change while it runs, so the answer is kept, made again only when KHY_REPO or the
    // programs folder changes.
    const char* repoEnv = std::getenv("KHY_REPO");
    const std::filesystem::path programs = programsRoot();
    static std::mutex mutex;
    static bool known = false;
    static std::string knownRepoEnv;
    static std::filesystem::path knownPrograms, knownProject;
    std::lock_guard lock(mutex);
    if (known && knownRepoEnv == (repoEnv ? repoEnv : "") && knownPrograms == programs) return knownProject;
    std::filesystem::path found;
    const std::string self = ownProgramName();
    const std::filesystem::path repo = projects::findRepo(programs);
    if (!self.empty() && !repo.empty())
        for (const projects::Project& p : projects::list(repo, programs))
            if (p.target == self && p.scripts.empty()) {
                found = p.dir;
                break;
            }
    known = true;
    knownRepoEnv = repoEnv ? repoEnv : "";
    knownPrograms = programs;
    knownProject = found;
    return found;
}

} // namespace khy
