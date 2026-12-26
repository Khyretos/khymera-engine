#include "Installer.h"
#include "khy/CrashGuard.h"

#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/Window.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

namespace khy::installer {

namespace fs = std::filesystem;

namespace {

// Top-level parts of the payload and how an update treats them.
enum class Keep { Mine, Replace };
struct PayloadPart {
    const char* name;
    Keep keep;
};
// games/, kits/, skills/ and config/ are the person's: a file already there stays (new ones are added). docs/ and tools/
// are the engine's. kits/ holds the starter kits ProjectList::kits reads for New project (U1 round 2: an install had none).
constexpr PayloadPart kPayload[] = {
    { "games", Keep::Mine }, { "demos", Keep::Mine }, { "kits", Keep::Mine }, { "skills", Keep::Mine },
    { "config", Keep::Mine },
    { "docs", Keep::Replace }, { "tools", Keep::Replace },
};

bool inside(const fs::path& child, const fs::path& parent) {
    std::error_code ec;
    const fs::path c = fs::weakly_canonical(child, ec), p = fs::weakly_canonical(parent, ec);
    auto ci = c.begin(), pi = p.begin();
    for (; pi != p.end() && !pi->empty(); ++pi, ++ci)
        if (ci == c.end() || *ci != *pi) return false;
    return true;
}

// The files under `from` that a step copies, `skip` naming top folders (relative paths) to leave out. `programs`: `from` is a
// programs folder, where what the programs wrote for whoever ran them stays behind too (perRunFile).
std::vector<fs::path> filesOf(const fs::path& from, const std::vector<fs::path>& skip, bool programs = false) {
    std::vector<fs::path> out;
    std::error_code ec;
    if (!fs::exists(from, ec)) return out;
    if (!fs::is_directory(from, ec)) return out;
    for (fs::recursive_directory_iterator d(from, fs::directory_options::skip_permission_denied, ec), end; !ec && d != end; d.increment(ec)) {
        const fs::path rel = d->path().lexically_relative(from);
        bool skipped = false;
        for (const fs::path& s : skip)
            if (rel == s || inside(d->path(), from / s)) skipped = true;
        if (skipped) {
            if (d->is_directory(ec) && !d->is_symlink(ec)) d.disable_recursion_pending();
            continue;
        }
        const bool left = programs ? perRunFile(rel) : rel.filename() == crashguard::kLockFile;
        if ((d->is_symlink(ec) || d->is_regular_file(ec)) && !left) out.push_back(rel);
    }
    return out;
}

#ifndef _WIN32 // Windows uses %LOCALAPPDATA% and the Start menu instead
std::string home() {
    const char* h = std::getenv("HOME");
    return h ? h : "";
}
#endif

} // namespace

bool perRunFile(const fs::path& file) {
    const auto lower = [](const fs::path& part) {
        std::string out;
        for (const auto c : part.u8string()) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        return out;
    };
    if (file.filename() == crashguard::kLockFile) return true;
    if (!file.empty() && *file.begin() == "python") return false; // the carried Python's own files
    for (const fs::path& part : file)
        if (const std::string name = lower(part); name == "logs" || name == "save" || name == "saves") return true;
    const std::string name = lower(file.filename());
    if (name == "settings.json" || name == "imgui.ini") return true;
    for (const char* end : { ".log", ".db", "_save.json", "_progress.json", "_lobby.json" })
        if (name.ends_with(end)) return true;
    return false;
}

fs::path defaultFolder() {
#ifdef _WIN32
    const char* local = std::getenv("LOCALAPPDATA");
    return fs::path(local ? local : "C:\\") / "Programs" / "Kreative Kompas";
#else
    const char* data = std::getenv("XDG_DATA_HOME");
    return (data && *data ? fs::path(data) : fs::path(home()) / ".local" / "share") / "kreative-kompas";
#endif
}

fs::path programsFolder() {
    if (const char* given = std::getenv("KHY_INSTALL_PROGRAMS"); given && *given) return given; // tests, proofs
    // The runtime folder sits in the programs' folder (bin/runtime); the program itself one folder down (bin/editor/).
    const char* runtime = runtimeBasePath();
    if (runtime && *runtime) {
        fs::path folder(runtime);
        if (!folder.has_filename()) folder = folder.parent_path(); // it ends in a separator: ".../bin/runtime/"
        return folder.parent_path();
    }
    const std::string self = platform::programFolder();
    return self.empty() ? fs::path() : fs::path(self).parent_path().parent_path();
}

fs::path payloadFolder() {
    if (const char* given = std::getenv("KHY_INSTALL_PAYLOAD"); given && *given) return given;
    const fs::path bin = programsFolder();
    return bin.empty() ? fs::path() : bin / "install";
}

bool canInstall() {
    std::error_code ec;
    const fs::path p = payloadFolder();
    return !p.empty() && fs::is_directory(p / "skills", ec);
}

bool isInstalled(const fs::path& folder) {
    std::error_code ec;
    return fs::exists(folder / ".khy-install", ec);
}

bool mayInstallIn(const fs::path& folder) {
    std::error_code ec;
    if (!fs::exists(fs::symlink_status(folder, ec))) return !ec || ec == std::errc::no_such_file_or_directory;
    if (isInstalled(folder)) return true;
    const bool empty = fs::is_empty(folder, ec); // a file, or a folder that can't be read: not ours to touch
    return !ec && empty && fs::is_directory(folder, ec);
}

fs::path landingFolder(const fs::path& picked) {
    return picked.empty() || mayInstallIn(picked) ? picked : picked / "Kreative Kompas";
}

std::vector<Part> parts(const Options& o) {
    std::vector<Part> out = {
        { "khy", "Start here: khy editor opens the editor on your projects", false },
        { "bin/", "The programs: the editor, the example games, helper tools, shaders and fonts", false },
        { "games/", "Your games, the starter template and the example games", true },
    };
    if (o.demos) out.push_back({ "demos/", "One project per engine feature, to learn from and copy", true });
    out.push_back({ "kits/", "The starter kits New project starts from: yours to change and add to", true });
    out.push_back({ "docs/", o.manual ? "The manual, offline: docs/index.html, or Help > Manual in the editor" : "The manual's pages, as text", false });
    out.push_back({ "skills/", "What the AI assistant knows how to do: yours to change and add to", true });
    out.push_back({ "config/assistant.yaml", "Which AI models the assistant talks to", true });
    out.push_back({ "tools/", "The agent tools the assistant and khy use", false });
    out.push_back({ "AGENT-RULES.md", "What the assistant may and may not do here", false });
    return out;
}

Run::Run(Options options) : m_options(std::move(options)) {
    m_steps = { { "Check the folder", false }, { "Programs to bin/", false }, { "Games, demos, kits, skills and config", false },
                { "Manual and agent tools", false } };
    if (m_options.shortcut) m_steps.push_back({ "Menu entry", false });
    m_steps.push_back({ "Done", false });
    m_thread = std::thread([this] { work(); });
}

Run::~Run() {
    if (m_thread.joinable()) m_thread.join();
}

std::vector<Run::Step> Run::steps() const {
    std::lock_guard<std::mutex> hold(m_lock);
    return m_steps;
}

std::string Run::error() const {
    std::lock_guard<std::mutex> hold(m_lock);
    return m_error;
}

void Run::work() {
    std::error_code ec;
    const fs::path to = m_options.to, bin = programsFolder(), payload = payloadFolder();
    auto fail = [&](const std::string& why) {
        std::lock_guard<std::mutex> hold(m_lock);
        m_error = why;
        m_finished = true;
    };
    auto stepDone = [&](int i) {
        std::lock_guard<std::mutex> hold(m_lock);
        m_steps[size_t(i)].done = true;
        m_current = i + 1;
        m_files = 0;
        m_total = 0;
    };
    // A list of files from one folder into another; `mine`: a file already there is kept.
    auto copyAll = [&](const fs::path& from, const fs::path& into, const std::vector<fs::path>& files, bool mine) -> bool {
        m_total = files.size();
        for (const fs::path& rel : files) {
            const fs::path src = rel.empty() ? from : from / rel, dst = rel.empty() ? into : into / rel;
            fs::create_directories(dst.parent_path(), ec);
            const bool there = fs::exists(fs::symlink_status(dst, ec));
            if (!(mine && there)) {
                if (there) fs::remove(dst, ec);
                if (fs::is_symlink(src, ec)) fs::copy_symlink(src, dst, ec);
                else fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
                // Gone since the list was made (a program running from that folder removed a file of its own): nothing
                // to copy, and no reason to stop with half an install.
                std::error_code gone;
                if (ec && !fs::exists(fs::symlink_status(src, gone))) ec.clear();
                if (ec) {
                    fail("couldn't copy " + src.string() + ": " + ec.message());
                    return false;
                }
            }
            ++m_files;
        }
        return true;
    };

    // 1. The folder: writable, and not the one this program runs from.
    if (to.empty()) return fail("pick a folder to install to");
    if (!canInstall()) return fail("this program has nothing to install (no install/ folder next to it)");
    if (inside(bin, to)) return fail("the installer runs from inside that folder: start it from the download instead");
    // R23: the programs, docs and tools below replace whole folders. In a folder with the person's own things those would be
    // their own bin/, docs/ and tools/, so only an empty folder or an earlier install is written to (landingFolder).
    if (!mayInstallIn(to)) return fail("there are other files in " + to.string() + ": pick an empty folder, or a new one");
    fs::create_directories(to, ec);
    if (ec) return fail("can't make " + to.string() + ": " + ec.message());
    if (std::ofstream probe(to / ".khy-probe"); !probe) return fail("can't write in " + to.string());
    fs::remove(to / ".khy-probe", ec);
    // The mark that says this folder is an install (an update reads it): from before the first file, so one that stopped
    // half way can be run again over what it left.
    auto writeMark = [&] {
        std::ofstream(to / ".khy-install") << "{ \"manual\": " << (m_options.manual ? "true" : "false") << ", \"demos\": "
                                           << (m_options.demos ? "true" : "false") << " }\n";
    };
    if (!isInstalled(to)) writeMark();
    stepDone(0);

    // 2. The programs, replaced as a whole.
    std::vector<fs::path> skip = { "install", "tests" };
    if (!m_options.demos) skip.emplace_back("demos");
    if (!m_options.manual) skip.emplace_back(fs::path("runtime") / "manual");
    fs::remove_all(to / "bin", ec);
    if (!copyAll(bin, to / "bin", filesOf(bin, skip, true), false)) return;
    stepDone(1);

    // 3. The person's parts: kept where they changed them.
    std::vector<fs::path> mine;
    for (const PayloadPart& p : kPayload) {
        if (p.keep != Keep::Mine || (!m_options.demos && std::string(p.name) == "demos")) continue;
        for (const fs::path& f : filesOf(payload / p.name, {})) mine.push_back(fs::path(p.name) / f);
    }
    if (!copyAll(payload, to, mine, true)) return;
    stepDone(2);

    // 4. The engine's parts: replaced; the top files (khy, README.md, AGENT-RULES.md...).
    std::vector<fs::path> engine;
    for (const PayloadPart& p : kPayload) {
        if (p.keep != Keep::Replace) continue;
        fs::remove_all(to / p.name, ec);
        for (const fs::path& f : filesOf(payload / p.name, {}))
            if (m_options.manual || f != fs::path("index.html")) engine.push_back(fs::path(p.name) / f);
    }
    for (fs::directory_iterator d(payload, ec), end; !ec && d != end; d.increment(ec))
        if (d->is_regular_file(ec)) engine.push_back(d->path().filename());
    if (!copyAll(payload, to, engine, false)) return;
    fs::permissions(to / "khy", fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
    stepDone(3);

    int next = 4;
    // 5. A menu entry that starts the editor, with the logo.
    if (m_options.shortcut) {
#ifdef _WIN32
        const char* appData = std::getenv("APPDATA");
        if (appData) {
            const fs::path menu = fs::path(appData) / "Microsoft" / "Windows" / "Start Menu" / "Programs";
            fs::create_directories(menu, ec);
            // A .url to the editor's program: Windows shows it in Start with the program's own icon, no COM needed.
            fs::remove(menu / "Kreative Kompas.url", ec); // the engine's old name, from an earlier install
            std::ofstream url(menu / "Khymera Engine.url");
            const std::string exe = (to / "bin" / "editor" / "khy_editor.exe").string();
            url << "[InternetShortcut]\r\nURL=file:///" << exe << "\r\nIconFile=" << exe << "\r\nIconIndex=0\r\n";
        }
        // Right-click a folder > Open with Khymera Engine (this user's own Classes, no admin): the editor opens the
        // game in it (its first argument, ProjectList.h folderArgument). The key keeps its name, so an update replaces
        // the earlier entry instead of adding a second one.
        {
            const std::wstring exe = (to / "bin" / "editor" / "khy_editor.exe").wstring();
            const std::wstring command = L"\"" + exe + L"\" \"%1\"";
            auto set = [](const wchar_t* key, const wchar_t* name, const std::wstring& value) {
                HKEY k = nullptr;
                if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
                RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), DWORD((value.size() + 1) * sizeof(wchar_t)));
                RegCloseKey(k);
            };
            set(L"Software\\Classes\\Directory\\shell\\KreativeKompas", nullptr, L"Open with Khymera Engine");
            set(L"Software\\Classes\\Directory\\shell\\KreativeKompas", L"Icon", exe);
            set(L"Software\\Classes\\Directory\\shell\\KreativeKompas\\command", nullptr, command);
        }
#else
        const char* data = std::getenv("XDG_DATA_HOME");
        const fs::path share = data && *data ? fs::path(data) : fs::path(home()) / ".local" / "share";
        const fs::path icon = to / "bin" / "runtime" / "assets" / "branding" / "app-512.png";
        fs::create_directories(share / "applications", ec);
        fs::create_directories(share / "icons" / "hicolor" / "512x512" / "apps", ec);
        fs::copy_file(icon, share / "icons" / "hicolor" / "512x512" / "apps" / (std::string(kAppIdentifier) + ".png"),
                      fs::copy_options::overwrite_existing, ec);
        std::ofstream entry(share / "applications" / (std::string(kAppIdentifier) + ".desktop"));
        entry << "[Desktop Entry]\nType=Application\nName=Khymera Engine\nComment=Fuse your ideas: make games with the Khymera Engine editor\n"
              << "Exec=\"" << (to / "khy").string() << "\" editor %f\nIcon=" << kAppIdentifier << "\nTerminal=false\n"
              << "Categories=Development;Game;\nStartupWMClass=" << kAppIdentifier << "\n"
              // A folder's right-click menu offers it (Open With): the editor opens the game in that folder.
              << "MimeType=inode/directory;\n";
#endif
        stepDone(next++);
    }
    // 6. The mark, with this run's choices.
    writeMark();
    stepDone(next);
    m_finished = true;
}

bool openInstalled(const fs::path& folder, std::string* error) {
    platform::ProcessSpec spec;
#ifdef _WIN32
    spec.args = { (folder / "bin" / "editor" / "khy_editor.exe").string() };
    spec.setEnvironment = { { "KHY_REPO", folder.string() }, { "KHY_BIN", (folder / "bin").string() }, { "KHY_INSTALL", "1" },
                            { "KHY_EDITOR_PAGE", "projects" }, { "KHY_LIVE", "1" } };
#else
    spec.args = { (folder / "khy").string(), "editor" };
#endif
    spec.workingFolder = folder.string();
    spec.detached = true;
    spec.unsetEnvironment = { "KHY_INSTALLER", "KHY_INSTALL_PAYLOAD", "APPIMAGE", "APPDIR" };
    std::string why;
    if (!platform::Process::start(spec, &why)) {
        if (error) *error = why;
        return false;
    }
    return true;
}

} // namespace khy::installer
