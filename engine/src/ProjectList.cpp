// Projects (ProjectList.h).
#include "ProjectList.h"
#include "kke/Platform.h"

#include "kke/RuntimeFolder.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <memory>
#include <regex>
#include <sstream>
#include <system_error>
#include <thread>

namespace kke::projects {

namespace fs = std::filesystem;

namespace {

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

bool isRepo(const fs::path& d) {
    std::error_code ec;
    // The engine's source folder: engine/include/kke too, as a build folder has demos/, games/ and engine/ of its own
    // (its object files). An installed Kreative Kompas (docs/INSTALL.md) has no engine/: its games/ and its install mark.
    if (!fs::is_directory(d / "games", ec)) return false;
    return (fs::is_directory(d / "demos", ec) && fs::is_directory(d / "engine" / "include" / "kke", ec)) || fs::exists(d / ".kke-install", ec);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

fs::path findRepo(const fs::path& from) {
    if (const char* r = std::getenv("KKE_REPO"); r && *r && isRepo(r)) return fs::path(r);
    std::error_code ec;
    // As given, then with links resolved: a build folder that is a link (build -> /elsewhere/kk-build) is found
    // through its real place too.
    const fs::path given = fs::absolute(from, ec).lexically_normal();
    for (const fs::path& start : { given, fs::weakly_canonical(given, ec) })
        for (fs::path d = start; !d.empty(); d = d.parent_path()) {
            if (isRepo(d)) return d;
            if (d == d.root_path()) break;
        }
    return {};
}

std::string targetOf(const std::string& text) {
    static const std::regex add(R"(^\s*kke_add_game\(\s*([A-Za-z0-9_]+|\$\{GAME_NAME\}))", std::regex::multiline);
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
        }
    }
    p.target = targetOf(readText(d / "CMakeLists.txt"));
    p.library = p.target.empty() && host.empty() && std::find(p.tags.begin(), p.tags.end(), "library") != p.tags.end();
    if (p.target.empty() && host.empty() && starterHost && !p.library) host = "starter_game";
    const auto programOf = [&](const std::string& target) {
#ifdef _WIN32
        const std::string file = target + ".exe";
#else
        const std::string file = target;
#endif
        for (const fs::path& candidate : { programs / (kind == "demo" ? "demos" : "games"), programs / "games", programs / "demos", programs })
            if (fs::is_regular_file(candidate / file, ec)) return candidate / file;
        return fs::path();
    };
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
            d = up;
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
    const std::string all = readText("/proc/self/cmdline"); // argv[0] as started: the link's name, kke_editor
    self = fs::path(all.substr(0, all.find('\0'))).stem().string();
#endif
    return self.rfind("kke_editor", 0) == 0;
}

std::vector<fs::path> readRecent(const fs::path& file) {
    std::vector<fs::path> out;
    const nlohmann::json j = nlohmann::json::parse(readText(file), nullptr, false);
    std::error_code ec;
    if (j.is_array())
        for (const auto& f : j)
            if (f.is_string() && fs::is_directory(f.get<std::string>(), ec)) out.emplace_back(f.get<std::string>());
    return out;
}

void addRecent(const fs::path& file, const fs::path& folder) {
    std::error_code ec;
    const fs::path mine = fs::weakly_canonical(fs::absolute(folder, ec), ec);
    nlohmann::json j = nlohmann::json::array({ mine.string() });
    for (const fs::path& f : readRecent(file))
        if (f != mine && j.size() < 12) j.push_back(f.string());
    fs::create_directories(file.parent_path(), ec);
    std::ofstream(file) << j.dump(1) << "\n";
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

bool open(const Project& project, std::string* error) {
    if (project.library) {
        if (error) *error = project.name + " is a library that other projects build in: open one of them";
        return false;
    }
    if (project.program.empty()) {
        if (error) *error = project.name + " is not built yet: ./kke build " + (project.target.empty() ? project.name : project.target);
        return false;
    }
    platform::ProcessSpec spec;
    spec.args = { project.program.string() };
    spec.workingFolder = project.program.parent_path().string();
    spec.detached = true; // it keeps running on its own
    spec.setEnvironment = { { "KKE_EDITOR", "1" }, { "KKE_LIVE", "1" }, { "KKE_PROJECT_DIR", project.dir.string() } };
    if (!project.scripts.empty()) spec.setEnvironment.emplace_back("KKE_SCRIPTS_DIR", project.scripts.string());
    spec.unsetEnvironment = { "KKE_EDITOR_PAGE", "KKE_OPEN" }; // the project opens on its scene, not on the start screen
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

namespace {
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

// An installed editor has no compiler: a new game is the template's Lua, art and docs, run by the starter game's
// program (game.json "host"), like two_d_demo (docs/INSTALL.md).
bool makeLuaOnly(const std::filesystem::path& repo, const std::string& name, std::string* error) {
    namespace fs = std::filesystem;
    const fs::path from = repo / "games" / "template", to = repo / "games" / name;
    std::error_code ec;
    fs::create_directories(to, ec);
    for (fs::directory_iterator d(from, ec), end; !ec && d != end; d.increment(ec)) {
        const std::string leaf = d->path().filename().string();
        if (leaf == "src" || leaf == "CMakeLists.txt") continue; // the C++ half needs a compiler
        fs::copy(d->path(), to / leaf, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) break;
    }
    nlohmann::json j = nlohmann::json::parse(readText(to / "game.json"), nullptr, false);
    if (ec || !j.is_object()) {
        if (error) *error = "couldn't copy games/template" + (ec ? ": " + ec.message() : std::string());
        return false;
    }
    j["id"] = "local." + name;
    j["title"] = titleOf(name);
    j["host"] = "starter_game";
    std::ofstream(to / "game.json") << j.dump(2) << "\n";
    return true;
}
} // namespace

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
    if (const char* b = std::getenv("KKE_BUILD"); b && *b && std::filesystem::exists(std::filesystem::path(b) / "CMakeCache.txt", ec)) return b;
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

} // namespace kke::projects

namespace kke {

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
    namespace projects = kke::projects;
    if (const char* project = std::getenv("KKE_PROJECT_DIR"); project && *project) return std::filesystem::path(project);
    const std::string self = ownProgramName();
    const std::filesystem::path repo = projects::findRepo(programsRoot());
    if (self.empty() || repo.empty()) return {};
    for (const projects::Project& p : projects::list(repo, programsRoot()))
        if (p.target == self && p.scripts.empty()) return p.dir;
    return {};
}

} // namespace kke
