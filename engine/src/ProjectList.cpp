// Projects (ProjectList.h).
#include "ProjectList.h"

#include "kke/RuntimeFolder.h"

#include <SDL3/SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <system_error>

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
    // engine/include/kke too: a build folder has demos/, games/ and engine/ of its own (its object files).
    return fs::is_directory(d / "demos", ec) && fs::is_directory(d / "games", ec) && fs::is_directory(d / "engine" / "include" / "kke", ec);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

fs::path findRepo(const fs::path& from) {
    if (const char* r = std::getenv("KKE_REPO"); r && *r && isRepo(r)) return fs::path(r);
    std::error_code ec;
    for (fs::path d = fs::absolute(from, ec).lexically_normal(); !d.empty(); d = d.parent_path()) {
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


std::vector<Project> list(const fs::path& repo, const fs::path& programs) {
    std::vector<Project> out;
    for (const auto& [kind, folder] : { std::pair<const char*, const char*>{ "demo", "demos" }, { "game", "games" } }) {
        std::error_code ec;
        std::vector<fs::path> dirs;
        for (fs::directory_iterator it(repo / folder, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec)) dirs.push_back(it->path());
        std::sort(dirs.begin(), dirs.end());
        for (const fs::path& d : dirs) {
            const bool manifest = fs::exists(d / "game.json", ec);
            if (!manifest && !fs::exists(d / "CMakeLists.txt", ec)) continue;
            Project p;
            p.name = d.filename().string();
            p.kind = kind;
            p.title = p.name;
            p.dir = d;
            std::string host;
            if (manifest) {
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
            if (p.target.empty() && !host.empty()) {
                p.target = host;
                p.scripts = d / "scripts";
            }
            p.library = p.target.empty() && std::find(p.tags.begin(), p.tags.end(), "library") != p.tags.end();
            if (!p.target.empty()) {
#ifdef _WIN32
                const std::string file = p.target + ".exe";
#else
                const std::string file = p.target;
#endif
                for (const fs::path& candidate : { programs / folder, programs / "games", programs / "demos", programs })
                    if (fs::is_regular_file(candidate / file, ec)) {
                        p.program = candidate / file;
                        break;
                    }
            }
            out.push_back(std::move(p));
        }
    }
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
    SDL_Environment* env = SDL_CreateEnvironment(true);
    if (!env) {
        if (error) *error = SDL_GetError();
        return false;
    }
    SDL_SetEnvironmentVariable(env, "KKE_EDITOR", "1", true);
    SDL_SetEnvironmentVariable(env, "KKE_LIVE", "1", true);
    SDL_SetEnvironmentVariable(env, "KKE_PROJECT_DIR", project.dir.string().c_str(), true);
    if (!project.scripts.empty()) SDL_SetEnvironmentVariable(env, "KKE_SCRIPTS_DIR", project.scripts.string().c_str(), true);
    SDL_UnsetEnvironmentVariable(env, "KKE_EDITOR_PAGE"); // the project opens on its scene, not on this list
    const std::string program = project.program.string();
    const char* args[] = { program.c_str(), nullptr };
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(args));
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, project.program.parent_path().string().c_str());
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    if (!process) {
        if (error) *error = std::string("can't start ") + program + ": " + SDL_GetError();
        return false;
    }
    SDL_DestroyProcess(process); // it keeps running on its own (background)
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

bool make(const std::filesystem::path& repo, const std::string& name, std::string* error) {
    if (const std::string why = nameProblem(repo, name); !why.empty()) {
        if (error) *error = why;
        return false;
    }
    const std::string define = "-DNAME=" + name, script = (repo / "tools" / "new_game.cmake").string();
    const char* args[] = { "cmake", define.c_str(), "-P", script.c_str(), nullptr };
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(args));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, repo.string().c_str());
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) {
        if (error) *error = std::string("can't start cmake: ") + SDL_GetError();
        return false;
    }
    size_t size = 0;
    int code = -1;
    char* out = static_cast<char*>(SDL_ReadProcess(process, &size, &code)); // a copy of a small folder: under a second
    std::string text = out ? std::string(out, size) : std::string();
    SDL_free(out);
    SDL_DestroyProcess(process);
    if (code != 0) {
        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
        if (error) *error = text.substr(text.rfind('\n') == std::string::npos ? 0 : text.rfind('\n') + 1);
        return false;
    }
    return true;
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
