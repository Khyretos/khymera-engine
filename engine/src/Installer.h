#pragma once

// The installer (task 158-40j, docs/INSTALL.md): copies the running program's own folder and the install payload
// next to it (bin/install/, written by tools/packaging/install_layout.py --payload) into the folder the person picks,
// laid out as docs/INSTALL.md shows, then adds a menu entry. The editor's installer screen
// (EditorInstallerUi.cpp) drives it; tests drive it directly.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace khy::installer {

struct Options {
    std::filesystem::path to;   // the install folder (landingFolder of what the person picked)
    bool manual = true;         // the offline manual (bin/runtime/manual, docs/index.html)
    bool demos = true;          // the feature demos (bin/demos, demos/)
    bool shortcut = true;       // a menu entry (Linux .desktop, Windows Start menu)
};

// One row of "what goes where" on the screen.
struct Part {
    std::string folder;  // "skills/"
    std::string what;    // "What the AI assistant knows how to do: yours to change"
    bool kept = false;   // an update keeps what the person changed there
};

// Where an install goes unless the person picks another folder:
// Linux ~/.local/share/kreative-kompas, Windows %LOCALAPPDATA%\Programs\Kreative Kompas.
std::filesystem::path defaultFolder();
// The programs' folder (bin/) of the running program, and its payload (bin/install/); empty when there is none.
// KHY_INSTALL_PROGRAMS and KHY_INSTALL_PAYLOAD name others (tests, proofs).
std::filesystem::path programsFolder();
std::filesystem::path payloadFolder();
// True for a file a program writes for whoever ran it (`file`: its place in the programs folder): its log, saves, settings,
// window layout and CrashGuard's session.lock (as PERSONAL in tools/packaging/runtime_layout.py lists them). The copy of the
// programs leaves them out. The installer is such a program itself: on Windows nobody else can read its log while it runs, so
// copying that one stopped the install.
bool perRunFile(const std::filesystem::path& file);
// True when this program can install: it has a payload next to it.
bool canInstall();
// True when `folder` already holds an install (it is updated, not installed fresh).
bool isInstalled(const std::filesystem::path& folder);
// True when an install may write in `folder`: it isn't there yet, is empty, or holds an earlier install. The programs, docs
// and tools are replaced as whole folders, so anywhere else that would erase the person's own bin/, docs/ and tools/ (R23).
bool mayInstallIn(const std::filesystem::path& folder);
// Where an install goes when the person picks `picked`: that folder when mayInstallIn, else a new "Kreative Kompas" folder in
// it. The screen shows it before Install, and Run refuses any other folder that has things in it.
std::filesystem::path landingFolder(const std::filesystem::path& picked);
// The rows of the screen's "what goes where" list, for these options.
std::vector<Part> parts(const Options& options);

// An install running on its own thread: the screen reads its progress every frame.
class Run {
public:
    explicit Run(Options options);
    ~Run();
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    struct Step {
        std::string title;   // "Programs to bin/"
        bool done = false;
    };
    // A copy of the steps and where it is: the step running, files copied of the step's files.
    std::vector<Step> steps() const;
    int current() const { return m_current.load(); }
    uint64_t filesDone() const { return m_files.load(); }
    uint64_t filesTotal() const { return m_total.load(); }
    bool finished() const { return m_finished.load(); }
    std::string error() const; // "" when it went well
    const Options& options() const { return m_options; }

private:
    void work();
    Options m_options;
    mutable std::mutex m_lock;
    std::vector<Step> m_steps;
    std::string m_error;
    std::atomic<int> m_current{ 0 };
    std::atomic<uint64_t> m_files{ 0 }, m_total{ 0 };
    std::atomic<bool> m_finished{ false };
    std::thread m_thread;
};

// Starts the installed editor (its khy launcher with "editor"), on its own. False and why when it can't.
bool openInstalled(const std::filesystem::path& folder, std::string* error);

} // namespace khy::installer
