#include "khy/Isolation.h"

#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/UserData.h"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace khy::isolation {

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
    else if (const std::string audit = platform::environment("KHY_ISOLATE_AUDIT"); !audit.empty()) {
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
    if (const std::string cache = platform::userCacheDir(); !cache.empty()) s.allowed.push_back(normal(fs::path(cache) / "khymera-engine"));
    // A proof folder run with KHY_SCRIPTS_DIR is its own project too.
    if (const std::string scripts = platform::environment("KHY_SCRIPTS_DIR"); !scripts.empty()) s.allowed.push_back(normal(fs::path(scripts).parent_path()));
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
    fs::path full = normal(a.is_absolute() ? a : project / a);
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
    if (const std::string cache = platform::userCacheDir(); !cache.empty()) out.push_back(fs::path(cache) / "khymera-engine");
    if (const std::string pipelines = platform::environment("KHY_PIPELINE_CACHE"); !pipelines.empty() && pipelines != "0") out.push_back(pipelines);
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

namespace {

struct Writes {
    std::mutex mutex;
    bool armed = false;
    fs::path project;
    std::vector<fs::path> allowed;
    std::set<std::string> seen;
    std::vector<std::string> refused;
};

Writes& writes() {
    static Writes w;
    return w;
}

// The user's own folders: the editor's settings and layouts (the parent of every userDataFolder), the engine's cache
// and the temp folder. Never the program's folder, never the source tree.
std::vector<fs::path> userWriteFolders() {
    std::vector<fs::path> out;
    if (const std::string data = userDataFolder("editor"); !data.empty()) out.push_back(normal(fs::path(data)).parent_path());
    if (const std::string cache = platform::userCacheDir(); !cache.empty()) out.push_back(normal(fs::path(cache) / "khymera-engine"));
    for (const fs::path& own : engineFolders()) out.push_back(normal(own));
    std::error_code ec;
    if (const fs::path tmp = fs::temp_directory_path(ec); !ec && !tmp.empty()) out.push_back(normal(tmp));
    return out;
}

} // namespace

void guardWrites(const fs::path& project) {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.armed = true;
    w.project = project.empty() ? fs::path() : normal(project);
    if (w.allowed.empty()) w.allowed = userWriteFolders(); // folders added by allowWritesIn stay when another project opens
}

void allowWritesIn(const fs::path& folder) {
    if (folder.empty()) return;
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.allowed.push_back(normal(folder));
}

void unguardWrites() {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.armed = false;
    w.project.clear();
    w.allowed.clear();
    w.seen.clear();
    w.refused.clear();
}

bool writesGuarded() {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    return w.armed;
}

fs::path guardedProject() {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    return w.armed ? w.project : fs::path();
}

bool checkWrite(const fs::path& file, std::string* why) {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    if (!w.armed) return true;
    const fs::path p = normal(file);
    if (!w.project.empty() && inside(p, { w.project })) return true;
    if (inside(p, w.allowed)) return true;
    const std::string text = w.project.empty()
        ? "Not written: " + p.string() + ". No project is open, and the editor writes only into the open project."
        : "Not written: " + p.string() + " is outside the project " + w.project.string() +
              ". The editor writes only into the open project (docs/ISOLATION.md).";
    if (why) *why = text;
    if (w.seen.insert(p.string()).second) {
        w.refused.push_back(p.string());
        log::get("Isolation")->warn("{}", text);
    }
    return false;
}

std::vector<std::string> refusedWrites() {
    Writes& w = writes();
    std::lock_guard<std::mutex> lock(w.mutex);
    return w.refused;
}

bool makeFolders(const fs::path& folder, std::error_code& ec) {
    ec.clear();
    if (!checkWrite(folder / ".")) {
        ec = std::make_error_code(std::errc::permission_denied);
        return false;
    }
    // True when the folder is there afterwards, made now or before: create_directories says false for one that
    // already existed, which read as a failure ("Interaction scene not made: Success", BUILD 2026-12-01).
    fs::create_directories(folder, ec);
    return !ec;
}

bool rename(const fs::path& from, const fs::path& to, std::error_code& ec) {
    ec.clear();
    if (!checkWrite(from) || !checkWrite(to)) {
        ec = std::make_error_code(std::errc::permission_denied);
        return false;
    }
    fs::rename(from, to, ec);
    return !ec;
}

bool saveWhole(const fs::path& file, std::string_view text, std::string* error) {
    std::error_code ec;
    return checkWrite(file, error) && (!fs::is_symlink(file, ec) || checkWrite(fs::weakly_canonical(file, ec), error)) && replaceWhole(file, text, error);
}

bool replaceWhole(const fs::path& file, std::string_view text, std::string* error) {
    const auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code ec;
    // A link stays a link: the file it points at is the one replaced.
    const fs::path target = fs::is_symlink(file, ec) ? fs::weakly_canonical(file, ec) : file;
    fs::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return fail("can't write " + file.string() + " (is the folder there and writable?)");
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close(); // only now is the text out of memory, and only now does a full disk show
        if (!out) {
            fs::remove(tmp, ec);
            return fail("writing " + file.string() + " failed (disk full?): the file is as it was");
        }
    }
    if (const fs::file_status was = fs::status(target, ec); !ec && fs::is_regular_file(was)) fs::permissions(tmp, was.permissions(), ec);
    fs::rename(tmp, target, ec);
    if (ec) {
        const std::string why = ec.message();
        fs::remove(tmp, ec);
        return fail("can't replace " + file.string() + ": " + why);
    }
    return true;
}

bool copyFile(const fs::path& from, const fs::path& to, std::error_code& ec) {
    return copyFile(from, to, fs::copy_options::none, ec);
}

bool copyFile(const fs::path& from, const fs::path& to, fs::copy_options options, std::error_code& ec) {
    ec.clear();
    if (!checkWrite(to)) {
        ec = std::make_error_code(std::errc::permission_denied);
        return false;
    }
    return fs::copy_file(from, to, options, ec);
}

std::vector<std::string> offenders() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.list;
}

} // namespace khy::isolation
