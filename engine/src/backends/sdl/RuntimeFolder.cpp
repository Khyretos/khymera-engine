// The shared-files folder (kke/RuntimeFolder.h).
#include "kke/RuntimeFolder.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <fstream>
#include <functional>
#include <cstdlib>
#include <exception>
#include <string_view>
#include <system_error>

namespace kke {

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
// Not here: numbers and switches (KKE_TEXTURE_STREAMING_LOG=60,
// KKE_NET_REPLAY=0), name parts (KKE_UNITY_FILE) and lists (KKE_SHOTS).
constexpr PathSetting kPathSettings[] = {
    { "KKE_ANIMATIONS_DIR", SettingPath::Whole },   { "KKE_ASSETS_DIR", SettingPath::Whole },
    { "KKE_ASSET_TRACE", SettingPath::Whole },      { "KKE_AUDIO_HRTF", SettingPath::UnlessSwitch },
    { "KKE_AUDIO_RECORD", SettingPath::Whole },     { "KKE_BENCH_DIR", SettingPath::Whole },
    { "KKE_BODIES_DIR", SettingPath::Whole },       { "KKE_CLIMB_PROGRESS", SettingPath::Whole },
    { "KKE_COURSE_DIR", SettingPath::Whole },       { "KKE_CREATOR_UI", SettingPath::Whole },
    { "KKE_CROWD_BENCH", SettingPath::Whole },      { "KKE_HUMANS_DIR", SettingPath::Whole },
    { "KKE_INPUT_PLAYBACK", SettingPath::Whole },   { "KKE_INPUT_RECORD", SettingPath::Whole },
    { "KKE_LIFE_STATS", SettingPath::Whole },       { "KKE_LOCALES_DIR", SettingPath::Whole },
    { "KKE_LOD_DUMP", SettingPath::AfterFrameColon }, { "KKE_LOG_FILE", SettingPath::Whole },
    { "KKE_MIXAMO_DIR", SettingPath::Whole },       { "KKE_MODEL_CACHE", SettingPath::UnlessSwitch },
    { "KKE_PIPELINE_CACHE", SettingPath::UnlessSwitch }, { "KKE_PROFILE", SettingPath::CaptureSuffix },
    { "KKE_PROJECT_DIR", SettingPath::Whole },     { "KKE_REPO", SettingPath::Whole },
    { "KKE_REPLAY", SettingPath::Whole },           { "KKE_REPLAY_SAVE", SettingPath::Whole },
    { "KKE_REPLAY_VERIFY", SettingPath::Whole },    { "KKE_SANDBOX_BLOCKS", SettingPath::Whole },
    { "KKE_SANDBOX_LAYOUT", SettingPath::Whole },   { "KKE_SANDBOX_REPLAY", SettingPath::Whole },
    { "KKE_SANDBOX_SAVE", SettingPath::Whole },     { "KKE_SCENES_DIR", SettingPath::Whole },
    { "KKE_SCRIPTS_DIR", SettingPath::Whole },      { "KKE_SPRITES_DIR", SettingPath::Whole },
    { "KKE_SYNTY_DIR", SettingPath::Whole },        { "KKE_TENNIS_POSEDUMP", SettingPath::AfterFrameComma },
    { "KKE_TEXTURE_CACHE", SettingPath::UnlessSwitch }, { "KKE_THUMBNAIL_CACHE", SettingPath::UnlessSwitch },
    { "KKE_UI_ROOT", SettingPath::Whole },          { "KKE_UNITY_DIR", SettingPath::Whole },
    { "KKE_UNITY_STORE_DIR", SettingPath::Whole },  { "KKE_VULKAN_LIBRARY", SettingPath::Whole },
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

bool debugToolsAllowed() {
    static const bool allowed = [] {
        if (!isExportedGame()) return true;
        const char* base = runtimeBasePath();
        std::error_code ec;
        return base && fs::exists(fromUtf8(base) / "debug-tools", ec); // the export wrote it for a game that opted in
    }();
    return allowed;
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
        if (const char* e = SDL_getenv("KKE_ISOLATE"); e && *e) return std::string_view(e) != "0" || isExportedGame();
        return isExportedGame();
    }();
    return isolated;
}

namespace {
// The settings that point at somewhere outside the program's own folder for art, sounds and animations.
constexpr const char* kOutsideSettings[] = {
    "KKE_ASSETS_DIR", "KKE_ANIMATIONS_DIR", "KKE_SYNTY_DIR",  "KKE_SPRITES_DIR", "KKE_SOUNDS_DIR",     "KKE_MIXAMO_DIR", "KKE_HUMANS_DIR",
    "KKE_BODIES_DIR", "KKE_KITS_DIR",       "KKE_LOCALES_DIR", "KKE_UNITY_DIR",   "KKE_UNITY_STORE_DIR", "KKE_ASSET_ROOT", "KKE_REPO",
    "KKE_RECORD_PACKS",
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
    if (fs::is_directory(dir, ec)) setEnvironment("KKE_PROJECT_DIR", toUtf8(dir));
}
} // namespace

void anchorRelativePathSettings(const fs::path& startDir) {
    // An isolated program (an exported game) reads only its own folder: the settings that point elsewhere are dropped.
    if (isolatedProject()) {
        for (const char* name : kOutsideSettings) unsetEnvironment(name);
        unsetEnvironment("KKE_PROJECT_DIR"); // the PC's, not this game's
    }
    if (const char* open = SDL_getenv("KKE_PROJECT_DIR"); !open || !*open) openPackedProject();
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

} // namespace kke
