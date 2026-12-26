# khy/CrashGuard.h

Crash-loop fail-safe (docs/SAFE_START.md). A bad setting can crash the game on every start, and then the player can never reach the Settings menu to undo it. Every start writes a small lock file next to the saved settings; a start that finds the lock still there knows the last run did not end well (it crashed or was killed before it counted as stable, see markStable). After `limit` such starts in a row, or when a reset is asked for, the saved settings are moved aside (never deleted: "<name>.backup") and the game starts on the device's own defaults. Everything lives in the game's own folder, so on Android clearing the app's data resets it too.

- `struct StartResult`: What a start check found: whether the last starts crashed, and whether this start uses safe settings.
- `StartResult onStart(const std::filesystem::path& dir, bool resetAsked, int limit = kDefaultLimit)`: Call once, before the settings load. `dir` is the folder holding settings.json (tests pass a temporary one).
- `void markStable(const std::filesystem::path& dir)`: The run was fine (a clean exit, or kStableSeconds of running): the next start is a normal one.
- `bool resetAsked(const std::filesystem::path& dir)`: Whether this program was started with --reset-settings (Linux and Windows), KHY_RESET_SETTINGS=1 is set, or the folder has a file called "reset-settings" (which is removed here). For phones: `adb shell touch .../reset-settings`.
