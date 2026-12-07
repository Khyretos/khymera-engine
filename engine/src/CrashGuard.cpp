#include "khy/CrashGuard.h"

#include "khy/Platform.h"

#include <fstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

namespace khy::crashguard {
namespace fs = std::filesystem;

namespace {

const char* kLock = "session.lock";
const char* kSettingsFiles[] = { "settings.json", "settings.yml", "settings.yaml" };

int readLock(const fs::path& lock) {
    std::ifstream in(lock);
    if (!in) return -1; // no lock: the last run ended well
    int n = 0;
    in >> n;
    return n < 0 ? 0 : n;
}

void writeLock(const fs::path& lock, int bad) {
    std::ofstream out(lock, std::ios::trunc);
    out << bad << "\n";
}

std::vector<std::string> moveSettingsAside(const fs::path& dir) {
    std::vector<std::string> moved;
    for (const char* name : kSettingsFiles) {
        const fs::path from = dir / name;
        std::error_code ec;
        if (!fs::exists(from, ec)) continue;
        const fs::path to = dir / (std::string(name) + ".backup");
        fs::remove(to, ec); // one backup: the latest
        fs::rename(from, to, ec);
        if (ec) fs::remove(from, ec); // a rename that fails must not leave the bad file in place
        moved.push_back(to.filename().string());
    }
    return moved;
}

} // namespace

StartResult onStart(const fs::path& dir, bool resetAsked, int limit) {
    StartResult r;
    const fs::path lock = dir / kLock;
    const int previous = readLock(lock);
    r.badStarts = previous < 0 ? 0 : previous + 1; // the lock was left behind: that run did not end well
    r.resetAsked = resetAsked;
    if (resetAsked) {
        r.movedAside = moveSettingsAside(dir);
        r.message = "Settings were reset on request; the device's own defaults are used.";
        r.badStarts = 0;
    } else if (r.badStarts >= limit) {
        r.safeMode = true;
        r.movedAside = moveSettingsAside(dir);
        r.message = "The game did not close properly " + std::to_string(r.badStarts) +
                    " times in a row, so it started on the device's default settings. Your old settings are kept as settings.json.backup.";
        r.badStarts = 0;
    }
    writeLock(lock, r.badStarts);
    return r;
}

void markStable(const fs::path& dir) {
    std::error_code ec;
    fs::remove(dir / kLock, ec);
}

bool resetAsked(const fs::path& dir) {
    if (const std::string env = platform::environment("KHY_RESET_SETTINGS"); env == "1") return true;
    std::error_code ec;
    if (fs::exists(dir / "reset-settings", ec)) {
        fs::remove(dir / "reset-settings", ec);
        return true;
    }
#if defined(__linux__) && !defined(__ANDROID__)
    std::ifstream in("/proc/self/cmdline", std::ios::binary);
    std::string arg;
    while (std::getline(in, arg, '\0'))
        if (arg == "--reset-settings") return true;
#elif defined(_WIN32)
    if (std::string(GetCommandLineA()).find("--reset-settings") != std::string::npos) return true;
#endif
    return false;
}

} // namespace khy::crashguard
