# Safe start: getting out of a crash loop

A setting the device cannot take can crash the game at every start, before the player reaches the Settings menu. The engine has two ways out,
on every platform and for every game (`khy/CrashGuard.h`).

## Crash-loop detection

Each start writes `session.lock` next to `settings.json`. A run that lasts 30 seconds (`crashguard::kStableSeconds`) or exits normally removes
it. A start that finds the lock still there knows the last run crashed or was killed early. After **three bad starts in a row** the next start
moves `settings.json` (and `.yml`/`.yaml`) aside as `settings.json.backup`, starts on the device's own defaults (the hardware target, see
[DEVICE_PROFILE.md](DEVICE_PROFILE.md)) and says so in the log. `Application::safeStartNotice()` holds the sentence for a game to show. The old
settings are not deleted: copy the backup back to try them again.

A player who force-closes a long session is not counted (the lock is gone after 30 seconds of running).

## Reset on request

Any one of these starts on the defaults, once:

| Where | How |
|---|---|
| Linux, Windows | start the game with `--reset-settings` |
| Any | set `KHY_RESET_SETTINGS=1` |
| Any | create an empty file named `reset-settings` in the game's folder; it is removed when used. On a phone: `adb shell run-as <package> touch files/reset-settings` |
| Android | clear the app's data (or its cache and data) in the system settings: the settings, the lock and every saved file live in the app's own private folder, nothing is stored elsewhere |
| In the game | Settings > Defaults |

The backup `settings.json.backup` is made each time.

## For game makers

Nothing to do: `Application` runs it before the settings load. Save your own files in the game's folder (the working directory the engine
sets; on Android the app's private files) and clearing the data resets everything. Tests: `tests/test_device_profile.cpp` (`CrashGuard.*`).
