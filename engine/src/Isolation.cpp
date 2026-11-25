#include "kke/Isolation.h"

#include "kke/Log.h"
#include "kke/Platform.h"
#include "kke/RuntimeFolder.h"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace kke::isolation {

namespace {

struct State {
    std::mutex mutex;
    bool ready = false;
    Mode mode = Mode::Off;
    std::vector<fs::path> allowed;
    std::string report;
    std::set<std::string> seen;
    std::vector<std::string> list;
};

State& state() {
    static State s;
    return s;
}

fs::path normal(const fs::path& p) {
    std::error_code ec;
    const fs::path abs = fs::absolute(p, ec);
    return (ec ? p : abs).lexically_normal();
}


void init(State& s) {
    if (s.ready) return;
    s.ready = true;
    s.allowed.clear();
    s.report.clear();
    if (isolatedProject()) s.mode = Mode::Strict;
    else if (const std::string audit = platform::environment("KKE_ISOLATE_AUDIT"); !audit.empty()) {
        s.mode = Mode::Audit;
        s.report = audit == "1" ? std::string() : audit;
    } else s.mode = Mode::Off;
    if (s.mode == Mode::Off) return;
    if (const fs::path project = currentProjectFolder(); !project.empty()) s.allowed.push_back(normal(project));
    if (const char* runtime = runtimeBasePath(); runtime && *runtime) {
        s.allowed.push_back(normal(runtime));
        if (isExportedGame()) {
            s.allowed.push_back(normal(fs::path(runtime).parent_path())); // the exported game's own folder
            // An AppImage runs the game from ~/.local/share/<game>, whose entries link to the files inside it: that folder is the game's own.
            std::error_code cwdError;
            if (const fs::path here = fs::current_path(cwdError); !cwdError) s.allowed.push_back(normal(here));
        }
    }
    for (const fs::path& own : engineFolders()) s.allowed.push_back(normal(own));
    // What the engine rebuilds in the user's cache (models, pipelines) is not a project file.
    if (const std::string cache = platform::userCacheDir(); !cache.empty()) s.allowed.push_back(normal(fs::path(cache) / "kk-engine"));
    // A proof folder run with KKE_SCRIPTS_DIR is its own project too.
    if (const std::string scripts = platform::environment("KKE_SCRIPTS_DIR"); !scripts.empty()) s.allowed.push_back(normal(fs::path(scripts).parent_path()));
}

} // namespace

bool inside(const fs::path& path, const std::vector<fs::path>& allowed) {
    const fs::path p = normal(path);
    for (const fs::path& root : allowed) {
        const fs::path r = normal(root);
        const auto rel = p.lexically_relative(r);
        if (!rel.empty() && *rel.begin() != "..") return true;
    }
    return false;
}

fs::path saveTarget(const fs::path& project, const std::string& asked, std::string* why) {
    auto refuse = [&](std::string text) {
        if (why) *why = std::move(text);
        return fs::path();
    };
    if (project.empty()) return refuse("No project is open: open or make one first, the file is saved into it.");
    if (asked.empty()) return refuse("No file name to save to.");
    const fs::path a(asked);
    const fs::path full = normal(a.is_absolute() ? a : project / a);
    if (!inside(full, { project }) || normal(full) == normal(project))
        return refuse("\"" + asked + "\" is outside the project " + normal(project).string() +
                      ". The editor only writes into the open project: give a path inside it (for example dependencies/" + a.filename().string() + ").");
    return full;
}

fs::path saveCopyIn(const fs::path& project, const std::string& folder, const fs::path& opened) {
    if (project.empty()) return {};
    if (inside(opened, { project })) return normal(opened);
    return normal(project / folder / opened.filename());
}

std::vector<fs::path> engineFolders() {
    // The engine's own cache (compiled pipelines): the engine writes it, not the game, so it is not a project leak.
    std::vector<fs::path> out;
    if (const std::string cache = platform::userCacheDir(); !cache.empty()) out.push_back(fs::path(cache) / "kk-engine");
    if (const std::string pipelines = platform::environment("KKE_PIPELINE_CACHE"); !pipelines.empty() && pipelines != "0") out.push_back(pipelines);
    return out;
}

void configure(Mode mode, std::vector<fs::path> allowed, const std::string& reportFile) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.ready = true;
    s.mode = mode;
    s.allowed = std::move(allowed);
    s.report = reportFile;
    s.seen.clear();
    s.list.clear();
}

void reset() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.ready = false;
    s.seen.clear();
    s.list.clear();
}

Mode mode() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    init(s);
    return s.mode;
}

bool check(const std::string& path, std::string* why) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    init(s);
    if (s.mode == Mode::Off || inside(path, s.allowed)) return true;
    const std::string key = normal(path).generic_string();
    if (s.seen.insert(key).second) {
        s.list.push_back(key);
        log::get("Isolation")->warn("{} is outside this project's own folder (docs/ISOLATION.md: copy it into the project's assets/)", key);
        if (!s.report.empty()) std::ofstream(s.report, std::ios::app | std::ios::binary) << key << "\n";
    }
    if (s.mode == Mode::Strict) {
        if (why) *why = "'" + key + "' is outside this project's own folder (project isolation)";
        return false;
    }
    return true;
}

std::vector<std::string> offenders() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.list;
}

} // namespace kke::isolation
