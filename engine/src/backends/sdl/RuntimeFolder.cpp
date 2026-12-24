// The shared-files folder (khy/RuntimeFolder.h).
#include "khy/RuntimeFolder.h"

#include "khy/DevTools.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <fstream>
#include <functional>
#include <cstdlib>
#include <exception>
#include <string_view>
#include <system_error>
#include <vector>

namespace khy {

namespace fs = std::filesystem;

namespace {

fs::path fromUtf8(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }

std::string toUtf8(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

std::string withSeparator(std::string s) {
    if (!s.empty() && s.back() != '/' && s.back() != '\\') s += static_cast<char>(fs::path::preferred_separator);
    return s;
}

} // namespace

// "Compiled" counts, not the folder: the repository has an engine/shaders/
// folder too, with the GLSL sources and no .spv, and treating it as the
// runtime folder disabled the Models, UI and Scripts modules (BUG-093).
bool hasCompiledShaders(const fs::path& dir) {
    std::error_code ec;
    for (fs::directory_iterator it(dir / "shaders", ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".spv") return true;
    return false;
}

std::string runtimeFolderFor(const std::string& programFolder) {
    if (programFolder.empty()) return programFolder;
    const fs::path dir = fromUtf8(programFolder);
    if (hasCompiledShaders(dir)) return withSeparator(programFolder);
    for (const fs::path& candidate : {dir / ".." / "runtime", dir / "runtime", dir / ".."}) {
        const fs::path c = candidate.lexically_normal();
        if (hasCompiledShaders(c)) return withSeparator(toUtf8(c));
    }
    return withSeparator(programFolder);
}

const char* runtimeBasePath() {
    // Worked out once: the program does not move while it runs.
    static const std::string folder = [] {
        const char* base = SDL_GetBasePath();
        return base ? runtimeFolderFor(base) : std::string();
    }();
    return folder.empty() ? nullptr : folder.c_str();
}

fs::path programsRoot() {
    const char* base = runtimeBasePath();
    if (!base) return fs::current_path();
    fs::path dir = fromUtf8(base).lexically_normal();
    if (!dir.has_filename()) dir = dir.parent_path(); // "bin/runtime/" -> "bin/runtime"
    return dir.filename() == "runtime" ? dir.parent_path() : dir;
}

fs::path findProgram(const std::string& name) {
#ifdef _WIN32
    const std::string file = name + ".exe";
#else
    const std::string& file = name;
#endif
    const fs::path root = programsRoot();
    std::error_code ec;
    for (const char* kind : {"editor", "games", "demos", "tools", "benchmark", "tests", ""}) {
        const fs::path p = (*kind ? root / kind : root) / file;
        if (fs::is_regular_file(p, ec)) return p;
    }
    return {};
}

std::string pythonProgram(const std::string& programs) {
    const fs::path root = programs.empty() ? programsRoot() : fromUtf8(programs);
#ifdef _WIN32
    const fs::path carried = root / "python" / "python.exe";
    const char* own = "python";
#else
    const fs::path carried = root / "python" / "bin" / "python3";
    const char* own = "python3";
#endif
    std::error_code ec;
    return !root.empty() && fs::is_regular_file(carried, ec) ? toUtf8(carried) : std::string(own);
}

namespace {

struct PathSetting {
    const char* name;
    SettingPath kind;
};

// Every setting the engine, games, demos and tools read as a file or folder.
// Not here: numbers and switches (KHY_TEXTURE_STREAMING_LOG=60,
// KHY_NET_REPLAY=0), name parts (KHY_UNITY_FILE) and lists (KHY_SHOTS).
constexpr PathSetting kPathSettings[] = {
    { "KHY_ANIMATIONS_DIR", SettingPath::Whole },   { "KHY_ASSETS_DIR", SettingPath::Whole },
    { "KHY_ASSET_TRACE", SettingPath::Whole },      { "KHY_AUDIO_HRTF", SettingPath::UnlessSwitch },
    { "KHY_AUDIO_RECORD", SettingPath::Whole },     { "KHY_BENCH_DIR", SettingPath::Whole },
    { "KHY_BODIES_DIR", SettingPath::Whole },       { "KHY_CLIMB_PROGRESS", SettingPath::Whole },
    { "KHY_COURSE_DIR", SettingPath::Whole },       { "KHY_CREATOR_UI", SettingPath::Whole },
    { "KHY_CROWD_BENCH", SettingPath::Whole },      { "KHY_HUMANS_DIR", SettingPath::Whole },
    { "KHY_INPUT_PLAYBACK", SettingPath::Whole },   { "KHY_INPUT_RECORD", SettingPath::Whole },
    { "KHY_LIFE_STATS", SettingPath::Whole },       { "KHY_LOCALES_DIR", SettingPath::Whole },
    { "KHY_LOD_DUMP", SettingPath::AfterFrameColon }, { "KHY_LOG_FILE", SettingPath::Whole },
    { "KHY_MIXAMO_DIR", SettingPath::Whole },       { "KHY_MODEL_CACHE", SettingPath::UnlessSwitch },
    { "KHY_OPTION_LAB_CSV", SettingPath::Whole },   { "KHY_THEORY_BENCH_FILE", SettingPath::Whole },
    { "KHY_PIPELINE_CACHE", SettingPath::UnlessSwitch }, { "KHY_PROFILE", SettingPath::CaptureSuffix },
    { "KHY_PROJECT_DIR", SettingPath::Whole },     { "KHY_REPO", SettingPath::Whole },
    { "KHY_REPLAY", SettingPath::Whole },           { "KHY_REPLAY_SAVE", SettingPath::Whole },
    { "KHY_REPLAY_VERIFY", SettingPath::Whole },    { "KHY_SANDBOX_BLOCKS", SettingPath::Whole },
    { "KHY_SANDBOX_LAYOUT", SettingPath::Whole },   { "KHY_SANDBOX_REPLAY", SettingPath::Whole },
    { "KHY_SANDBOX_SAVE", SettingPath::Whole },     { "KHY_SCENES_DIR", SettingPath::Whole },
    { "KHY_SCRIPTS_DIR", SettingPath::Whole },      { "KHY_SPRITES_DIR", SettingPath::Whole },
    { "KHY_SYNTY_DIR", SettingPath::Whole },        { "KHY_TENNIS_POSEDUMP", SettingPath::AfterFrameComma },
    { "KHY_TEXTURE_CACHE", SettingPath::UnlessSwitch }, { "KHY_THUMBNAIL_CACHE", SettingPath::UnlessSwitch },
    { "KHY_UI_ROOT", SettingPath::Whole },          { "KHY_UNITY_DIR", SettingPath::Whole },
    { "KHY_UNITY_STORE_DIR", SettingPath::Whole },  { "KHY_VULKAN_LIBRARY", SettingPath::Whole },
};

bool allDigits(std::string_view v) { return !v.empty() && v.find_first_not_of("0123456789") == std::string_view::npos; }

std::string anchored(std::string_view path, const fs::path& startDir) {
    if (path.empty()) return std::string(path);
    const fs::path p = fromUtf8(std::string(path));
    if (!p.is_relative()) return std::string(path);
    return toUtf8((startDir / p).lexically_normal());
}

} // namespace

std::string anchorSettingPath(std::string_view value, SettingPath kind, const fs::path& startDir) {
    switch (kind) {
    case SettingPath::Whole: return anchored(value, startDir);
    case SettingPath::UnlessSwitch:
        return value == "0" || value == "1" ? std::string(value) : anchored(value, startDir);
    case SettingPath::AfterFrameColon:
    case SettingPath::AfterFrameComma: {
        const size_t at = value.find(kind == SettingPath::AfterFrameColon ? ':' : ',');
        if (at == std::string_view::npos) return std::string(value);
        return std::string(value.substr(0, at + 1)) + anchored(value.substr(at + 1), startDir);
    }
    case SettingPath::CaptureSuffix: {
        // The same reading as Profiler::parseEnvCapture: "@<start>" last,
        // then ":<frames>" (a drive letter's colon is not followed by digits only).
        std::string_view path = value;
        if (const size_t at = path.rfind('@'); at != std::string_view::npos && allDigits(path.substr(at + 1))) path = path.substr(0, at);
        if (const size_t colon = path.rfind(':'); colon != std::string_view::npos && allDigits(path.substr(colon + 1))) path = path.substr(0, colon);
        return anchored(path, startDir) + std::string(value.substr(path.size()));
    }
    }
    return std::string(value);
}

bool isExportedGame() {
    static const bool exported = [] {
        const char* base = runtimeBasePath();
        if (!base) return false;
        std::error_code ec;
        return fs::exists(fromUtf8(base) / "isolated", ec);
    }();
    return exported;
}

bool sourceFolderUsable(const fs::path& folder) { return !isExportedGame() && runtimeBasePath() && builtFromSource(programsRoot(), folder); }

bool builtFromSource(const fs::path& programs, const fs::path& folder) {
    std::ifstream in(programs / ".source-dir", std::ios::binary);
    std::string source;
    if (!std::getline(in, source)) return false;
    while (!source.empty() && (source.back() == '\r' || source.back() == '/')) source.pop_back();
    if (source.empty()) return false;
    const fs::path within = folder.lexically_normal().lexically_relative(fromUtf8(source).lexically_normal());
    std::error_code ec;
    return !within.empty() && *within.begin() != ".." && fs::is_directory(folder, ec);
}

std::vector<fs::path> foldersAbove(const fs::path& from) {
    std::vector<fs::path> out;
    for (fs::path d = from; !d.empty() && d != d.root_path(); d = d.parent_path()) out.push_back(d);
    return out;
}

bool debugToolsAllowed() {
    static const bool allowed = [] {
        if (!isExportedGame()) return true;
        const char* base = runtimeBasePath();
        std::error_code ec;
        return base && fs::exists(fromUtf8(base) / "debug-tools", ec); // the export wrote it for a game that opted in
    }();
    return allowed;
}

bool isProofExport() {
    static const bool proof = [] {
        if (!isExportedGame()) return false;
        const char* base = runtimeBasePath();
        std::error_code ec;
        return base && fs::exists(fromUtf8(base) / "proof-build", ec); // build_apk.py wrote it for a "proof-..." version name
    }();
    return proof;
}

bool devConsoleAllowedFor(bool exported, bool proofBuild, bool asked) { return !exported || (proofBuild && asked); }

bool devConsoleAllowed() {
    if constexpr (!dev::kEnabled) return false; // a shipping build has no console at all
    return devConsoleAllowedFor(isExportedGame(), isProofExport(), dev::flag("KHY_DEV_CONSOLE"));
}

std::string exportedCacheName() {
    static const std::string name = [] {
        if (!isExportedGame()) return std::string();
        const char* base = runtimeBasePath();
        char hex[16];
        std::snprintf(hex, sizeof hex, "%08x", static_cast<unsigned>(std::hash<std::string>{}(base ? base : "")));
        return std::string("export-") + hex;
    }();
    return name;
}

bool isolatedProject() {
    // Worked out once: the program does not move while it runs.
    static const bool isolated = [] {
        if (const char* e = SDL_getenv("KHY_ISOLATE"); e && *e) return std::string_view(e) != "0" || isExportedGame();
        return isExportedGame();
    }();
    return isolated;
}

namespace {
// The settings that point at somewhere outside the program's own folder for art, sounds and animations.
constexpr const char* kOutsideSettings[] = {
    "KHY_ASSETS_DIR", "KHY_ANIMATIONS_DIR", "KHY_SYNTY_DIR",  "KHY_SPRITES_DIR", "KHY_SOUNDS_DIR",     "KHY_MIXAMO_DIR", "KHY_HUMANS_DIR",
    "KHY_BODIES_DIR", "KHY_KITS_DIR",       "KHY_LOCALES_DIR", "KHY_UNITY_DIR",   "KHY_UNITY_STORE_DIR", "KHY_ASSET_ROOT", "KHY_REPO",
    "KHY_RECORD_PACKS",
};

void unsetEnvironment(const char* name) {
#ifdef _WIN32
    const std::wstring entry = fromUtf8(name).wstring() + L"=";
    _wputenv(entry.c_str()); // "NAME=" removes it from the C runtime's copy
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name);
#else
    SDL_unsetenv_unsafe(name);
#endif
}

// A game of scripts exported (or packed for the web) runs in another game's program. The file runtime/project, which the
// export writes, names its folder ("games/starter_game"): it is then that project, as when the launcher opens it, with its
// own game.json (title, description, modules, the 2D tag, mood).
void openPackedProject() {
    const char* base = runtimeBasePath();
    if (!base) return;
    std::ifstream marker(fromUtf8(base) / "project");
    std::string folder;
    if (!marker || !std::getline(marker, folder)) return;
    while (!folder.empty() && (folder.back() == '\r' || folder.back() == ' ')) folder.pop_back();
    if (folder.empty()) return;
    const fs::path dir = (fromUtf8(base) / fromUtf8(folder)).lexically_normal();
    std::error_code ec;
    if (fs::is_directory(dir, ec)) setEnvironment("KHY_PROJECT_DIR", toUtf8(dir));
}
} // namespace

void anchorRelativePathSettings(const fs::path& startDir) {
    // An isolated program (an exported game) reads only its own folder: the settings that point elsewhere are dropped.
    if (isolatedProject()) {
        for (const char* name : kOutsideSettings) unsetEnvironment(name);
        unsetEnvironment("KHY_PROJECT_DIR"); // the PC's, not this game's
    }
    if (const char* open = SDL_getenv("KHY_PROJECT_DIR"); !open || !*open) openPackedProject();
    for (const PathSetting& s : kPathSettings) {
        // SDL's copy is UTF-8 on every system; std::getenv on Windows is
        // in the ANSI code page, which a path made from UTF-8 can't read.
        const char* v = SDL_getenv(s.name);
        if (!v || !*v) continue;
        try {
            const std::string fixed = anchorSettingPath(v, s.kind, startDir);
            if (fixed != v) setEnvironment(s.name, fixed);
        } catch (const std::exception&) {
            continue; // not a path this system can read: leave the setting as it was
        }
    }
}

void setEnvironment(const char* name, const std::string& value, bool overwrite) {
    if (!overwrite && (std::getenv(name) || SDL_getenv(name))) return;
#ifdef _WIN32
    // _wputenv changes the C runtime's copies (what std::getenv reads) and
    // the process environment, from UTF-16 so no character is lost;
    // SDL_setenv_unsafe would use SetEnvironmentVariableA (the ANSI code
    // page) and leave the C runtime's copy as it was.
    const std::wstring entry = fromUtf8(name).wstring() + L"=" + fromUtf8(value).wstring();
    _wputenv(entry.c_str());
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value.c_str(), true); // SDL keeps its own copy
#else
    SDL_setenv_unsafe(name, value.c_str(), 1); // setenv, and SDL's own copy
#endif
}

} // namespace khy
