# build-setup

How the engine is built. You don't need this folder to build on your own
PC: `cmake --workflow --preset default` does it
([docs/BUILDING.md](../docs/BUILDING.md)). This is what those commands, CI
and the release builds use behind the scenes.

| Here | What it is |
|---|---|
| `cmake/` | CMake helpers the top `CMakeLists.txt` includes: patches for fetched libraries, fonts, skies, the web and iOS builds, and `toolchains/` (the MinGW-w64 cross build for Windows). |
| `docker/` | The build images: one Dockerfile per platform (Linux, Windows cross, Android, AppImage, CI, the Windows test VM) and `build.sh`, which every image runs; `server/` is the dedicated server image. |
| `build-cc0.sh`, `build-own.sh` | The two asset builds: free CC0 assets only, or your own packs from a folder you give ([docs/BUILDING.md](../docs/BUILDING.md), "Two ways to build"). |
| `docker-compose.yml` | One service per platform: `docker compose -f build-setup/docker-compose.yml run --rm linux` builds Linux in a container, the same way CI does. |
| `android/` | The Android app project: the manifest, the Java activity, `build_apk.py` (makes the APK), and the Play Store helpers. |

Where the build puts things (`bin/games`, `bin/demos`, `bin/runtime`, ...):
[docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
