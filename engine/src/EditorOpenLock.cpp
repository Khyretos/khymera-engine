#include "khy/EditorOpenLock.h"

#include "khy/Isolation.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif

namespace khy::editorlock {
namespace fs = std::filesystem;

fs::path lockFile(const fs::path& gameDir) { return gameDir / ".khy" / "editor-open.json"; }

long ownProcess() {
#ifdef _WIN32
    return long(GetCurrentProcessId());
#else
    return long(getpid());
#endif
}

bool processRuns(long pid) {
    if (pid <= 0) return false;
#ifdef _WIN32
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
    if (!h) return false;
    DWORD code = 0;
    const bool running = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return running;
#else
    return kill(pid_t(pid), 0) == 0 || errno == EPERM; // EPERM: it runs, as another user
#endif
}

namespace {
long readPid(const fs::path& file) {
    std::ifstream in(file);
    if (!in) return 0;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object() || !j.contains("pid") || !j["pid"].is_number_integer()) return 0;
    return j["pid"].get<long>();
}
} // namespace

bool claim(const fs::path& gameDir, std::string* why) {
    const fs::path file = lockFile(gameDir);
    std::error_code ec;
    isolation::makeFolders(file.parent_path(), ec); // the game's own .khy folder (assistant scratch, git-ignored)
    isolation::ofstream out(file, std::ios::trunc);
    if (!out) {
        if (why) *why = "can't write " + file.string();
        return false;
    }
    out << nlohmann::json{ { "about", "The editor that has this game open (its process number); removed when it closes." }, { "pid", ownProcess() } }.dump(2)
        << "\n";
    return true;
}

void release(const fs::path& gameDir) {
    const fs::path file = lockFile(gameDir);
    if (readPid(file) != ownProcess()) return;
    std::error_code ec;
    fs::remove(file, ec);
}

long heldBy(const fs::path& gameDir) {
    const long pid = readPid(lockFile(gameDir));
    return pid != 0 && pid != ownProcess() && processRuns(pid) ? pid : 0;
}

} // namespace khy::editorlock
