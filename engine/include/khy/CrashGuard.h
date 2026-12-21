#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace khy::crashguard {

// Crash-loop fail-safe (docs/SAFE_START.md). A bad setting can crash the game on every start, and then the player can never reach the
// Settings menu to undo it. Every start writes a small lock file next to the saved settings; a start that finds the lock still there
// knows the last run did not end well (it crashed or was killed before it counted as stable, see markStable). After `limit` such starts in
// a row, or when a reset is asked for, the saved settings are moved aside (never deleted: "<name>.backup") and the game starts on the
// device's own defaults. Everything lives in the game's own folder, so on Android clearing the app's data resets it too.
inline constexpr int kDefaultLimit = 3;
// Seconds of running after which a start counts as good (a player force-closing a long session must not count as a crash).
inline constexpr double kStableSeconds = 30.0;
// The lock file each start writes next to the saved settings and a stable run removes (the installer never copies it: it
// comes and goes while the program runs, U1 round 3).
inline constexpr const char* kLockFile = "session.lock";

// What a start check found: whether the last starts crashed, and whether this start uses safe settings.
struct StartResult {
    bool resetAsked = false;           // a reset was asked for: KHY_RESET_SETTINGS=1, --reset-settings, or a "reset-settings" file
    bool safeMode = false;             // `limit` bad starts in a row
    int badStarts = 0;                 // consecutive starts that did not end well, before this one
    std::vector<std::string> movedAside; // the settings files that were moved, as "settings.json.backup"
    // A sentence for the player and the log; empty on a normal start.
    std::string message;
};

// Call once, before the settings load. `dir` is the folder holding settings.json (tests pass a temporary one).
StartResult onStart(const std::filesystem::path& dir, bool resetAsked, int limit = kDefaultLimit);
// The run was fine (a clean exit, or kStableSeconds of running): the next start is a normal one.
void markStable(const std::filesystem::path& dir);
// Whether this program was started with --reset-settings (Linux and Windows), KHY_RESET_SETTINGS=1 is set, or the
// folder has a file called "reset-settings" (which is removed here). For phones: `adb shell touch .../reset-settings`.
bool resetAsked(const std::filesystem::path& dir);

} // namespace khy::crashguard
