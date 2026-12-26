# Releases and downloadable builds

Every release has a tag that starts with `v` (for example `v0.1.0-alpha`) and a
GitHub Release with ready-to-run builds of the engine's demos:

| File | Platform |
|---|---|
| `khymera-engine-<version>-windows-x86_64.zip` | Windows 10/11, 64-bit |
| `khymera-engine-<version>-linux-x86_64.tar.gz` | Linux, 64-bit, glibc 2.39+ (Ubuntu 24.04, Debian 13, Fedora 40 or newer) |

Each archive has a `.sha256` next to it. Unpack it anywhere and start
`./khy` (Linux), or double-click `games\khy_demo.exe` (the showcase) or
`editor\khy_editor.exe` (the editor) on Windows. The folders are the same
as in a build ([WHERE_IS_WHAT.md](WHERE_IS_WHAT.md)): `editor/`, `games/`,
`demos/`, `tools/`, `benchmark/`, and `runtime/` with what they read.
`benchmark/khy_benchmark` plays every
demo by itself and writes one results file to send back
([BENCHMARKS.md](BENCHMARKS.md#benchmark-for-everyone-khy_benchmark)). Both need a CPU with AVX2 and a Vulkan
1.3 GPU driver. README.txt inside the archive says the same for players.

## Making a release

Before the first public push, and the checks again before each release:
[RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md).

```sh
git tag v0.1.0-alpha
git push origin v0.1.0-alpha
```

The tag publishes nothing by itself. `release.yml` on both hosts then:

1. builds Linux (Release, FEMFX on, warnings as errors, libstdc++ static) and
   runs the unit tests;
2. packages it with `tools/packaging/package.sh`, unpacks the archive in
   another folder and runs every demo from an unrelated working directory
   under Xvfb and lavapipe;
3. cross-compiles Windows with MinGW-w64 (C++ runtime linked statically, so
   no MinGW DLLs ship), packages
   it, and runs the unit tests on a real Windows runner;
4. keeps the archives as run artifacts.

A push to `main` that changes `tools/packaging/`, `tools/docs_site/` or GitHub's `release.yml` starts the same run on
GitHub, with `main` as the version. Wait until it is green before you set a tag: only GitHub unpacks the Windows
archives with Windows' own unzip.

What people download is exactly what was tested:

1. Take the four archives and their `.sha256` files from the tag's run on
   Forgejo, try them on Windows and Linux, and search them for paid art.
2. Put them in the website's downloads folder, as `releases/<tag>/`, for as long as
   the next step needs them.
3. Push `.github/releases/<tag>.sha256` (the lines of the `.sha256` files) and
   `.github/releases/<tag>.md` (the release text) to main.
   `.github/workflows/publish-release.yml` fetches the four files, stops when one
   differs from its SHA-256, and makes the GitHub Release with them. A tag with
   a `-` in it (`-alpha`, `-rc1`) becomes a pre-release.

If a published download turns out to be faulty, push an empty `.github/releases/<tag>.hidden`: the release becomes a
draft that visitors don't see. When the repaired files are in the downloads folder, push the new `<tag>.sha256` and remove
`<tag>.hidden` in one commit: the release gets the new files and is shown again.

Without this check of the files by hand, a release can be made from the Actions tab:
run **Release** with the version (e.g. `v0.1.0-alpha`) and tick **publish**;
GitHub creates the tag on that commit as it publishes.

To try the pipeline without publishing anything, run the **Release**
workflow by hand from the Actions tab: the archives are kept as run
artifacts, and ticking **draft** also puts them in a draft release that only
maintainers see.

Packaging locally from any build tree:

```sh
tools/packaging/package.sh --bin build/bin --platform linux \
    --version dev --out dist --deps build/_deps
```

Every download at once on your own PC, built in Docker like CI (Linux,
AppImage, Windows, Android): `tools/bake` ([BAKING.md](BAKING.md)).

## Warnings in release builds

Optimized builds warn where Debug doesn't (GCC's `-Warray-bounds` only runs
with the optimizer), and `-Werror` covers only the engine's own code. So the
CI workflow also has a **release-build** job, and both release jobs end the
same way: `tools/ci/check_warnings.sh` fails on any compiler, linker or CMake
warning in the configure and build logs, third-party code included. Fixed so
far: RmlUi's `flat_map::operator[]` (build-setup/cmake/patch_rmlui.cmake), and SDL's
"XML failed validation" from Ubuntu's old wayland-scanner
(build-setup/cmake/wayland_scanner.cmake builds 1.26).

The same check on your own machine is one command, and it belongs before
every hand-off, with the newest compiler at hand:

```sh
tools/ci/strict_release.sh            # build-strict/: Release, warnings as errors, then check_warnings.sh
```

A newer compiler follows the code further than an older one, so it can warn
where the CI image does not. One such case: a `std::sort` on an 8-element
array in `HairStrands.cpp` made GCC 13 and GCC 16 report `-Warray-bounds`
inside the standard library (a false alarm: the count never passed 8, but
the compiler could not prove it). The fix was in the code, not a switch:
keeping the array sorted by inserting each new entry at its place needs no
sort and leaves nothing for the compiler to doubt.

## What goes in a package

Everything CMake puts in `bin/` (the program folders, `runtime/` with the
compiled shaders, fonts, branding and game manifests, the `khy` launcher)
except `tests/`, saves, logs, `imgui.ini`, benchmark results (they name the PC), ghosts and renders a run wrote,
the art cooker and link by-products, plus `README.txt`, `LICENSE.txt` and
`THIRD_PARTY_LICENSES.txt` (the licence of every bundled library, collected
by `tools/packaging/third_party_licenses.sh` from the build's `_deps/`,
`third_party/FEMFX`, the fonts, `third_party/LICENSES/` and, on Windows, the MinGW-w64
runtime; the full list is [DEPENDENCIES.md](DEPENDENCIES.md)).

**Paid art packs are never shipped.** Synty packs are found at run time from
`assets/synty/` or `KHY_ASSETS_DIR` and are never copied into `bin/`. The
installer's payload (`install/`) takes only the repository's own files, never
what a checkout holds beside them, such as art filled into a project's
`assets/`. Last, `package.sh` refuses to pack if any FBX, Unity file or
Synty/Polygon folder is anywhere in what it made, `install/` included. The
asset-pack demo (`sandbox`) starts empty in a download.

### The editor on its own

Every Linux and Windows download from `package.sh` (the editor-only one and
the full release alike) carries `python/`, its own Python, so export, the AI
assistant and `./khy` need nothing installed. It is pinned by name and SHA-256
in `tools/packaging/python_runtime.py` and comes from a build cache:
`package.sh` runs `python3 tools/packaging/python_runtime.py fetch linux` (or
`windows`) itself, which downloads it once into `~/.cache/khymera-engine/python`
(`KHY_PYTHON_CACHE`). `--no-python` leaves it out, for a quick local test
package only; never ship one.

`package.sh ... --editor-only` makes the editor's download without the example
games, demos, benchmark and the engine developers' own tools. It keeps the
editor, `games/starter_game` (it runs every game made from the starter kits),
`runtime/` (fonts, skies, the CC0 ambience loops, the offline manual), the
helper tools a game maker uses, and the starter template. Each game and demo
is a download of its own: `tools/packaging/export_game.py --game all`.

### Size: stripped programs, a symbols download, and --split (G1025)

The Windows 0.1.0 dry run (N31, on 40992f280) was 3.1 GB zipped and 8.46 GB unpacked in 9,453 files: 7.78 GB of
it were 52 programs of about 150 MB each. Each links the whole engine on its own (~63 MB of code) and still held
~52 MB of debug info, because `package.sh` ran without `--strip`. Now:

- **Programs are stripped by default** (Linux and Windows). `--strip <tool>` still names the tool; without it
  `package.sh` takes the platform's own (`x86_64-w64-mingw32-strip`, else `strip`). `--no-strip` keeps the debug
  info, for a local test package. macOS packages are stripped only with `--strip`.
- **The debug info is kept apart**: with objcopy from the same binutils, each program's goes to
  `<program>.debug` in `khymera-engine-<version>-<platform>-<arch>-symbols.zip` (`.tar.gz` on Linux), laid out
  like the package, and the program keeps a link to it (`.gnu_debuglink`). Unpack it over the package and gdb
  shows names and lines in a crash report again. Never part of the public download page.
- **A program no target makes** (not in `bin/.programs-made`, G655) is left out of games/ and demos/: N31 carried
  `games/starter_game179.exe`, a 138 MB copy that nothing starts.
- **Pictures of paid packs' models stay private**: what `tools/packaging/private_only.txt` names (the Kreative
  Destruction design doc's renders of Synty vehicles, `kd-veh-*.jpg` and `vehicles-page.jpg`) is left out of a
  public package, and the art guard refuses it there; `--private` and `--cooked` builds keep it.
- **`--split`** makes two downloads: the main one (the editor, the games with `starter_game`, the helper tools a
  game maker uses, `runtime/`, Python and the installer's payload) and `...-extras` (the feature demos, the
  benchmark and the engine developers' own tools such as the dedicated server, with their data and the demos'
  projects). The extras unpack into the main download's folder. `--editor-only` is the smaller cut: it leaves the
  example games out as well.

Worked out from N31's file list (unpacked; the zips are smaller): stripping saves ~2.5 GB; with `--split` the main
download is ~2.6 GB and the extras ~2.6 GB; `--editor-only` is ~0.8 GB. What stays big is the 23 game programs in
the main download, each ~90 MB of which ~63 MB is the same engine code.

**One shared engine library** (weighed, not done): `khy_engine` as one DLL (`.so` on Linux) would take ~60 MB off
every program, ~1.4 GB of the main download. On Windows it needs an export list (a DLL exports at most 65,535
names; the engine's own `khy::` names are about 9,000, so the hot-reload list in `tools/hot/host_exports.py` is a
start, plus Lua, ImGui and whatever else the games call), the GCC runtime as DLLs instead of static (two static
copies on either side of a DLL break exceptions and streams thrown across), and a check that every inline
`static` the games and the engine share (registries, singletons) ends up as one copy. That is a build change to
prove on every game, after 0.1.0.

## One game (export)

`tools/packaging/export_game.py` packs a single game for a player, where
`package.sh` packs the whole engine build. The editor's **File > Export
Game** runs it too (docs/EDITOR.md "Export").

```bash
tools/packaging/export_game.py --build build-release --game climb_race --out dist --version v0.1 --rebuild
```

For Windows or Android from this PC, add `--platform windows` or
`--platform android` (no `--build`): the game's target is built in its
Docker container (build-setup/docker-compose.yml, `KHY_TARGET` in
build-setup/docker/build.sh) into `build-docker/<platform>/`. Windows gives
the same folder with `<game>.bat` and a `.zip`; Android gives
`dist/climb_race-v0.1-android-arm64.apk`, packed by
build-setup/android/build_apk.py with `--game`, so it starts the game.

It writes `dist/climb_race-v0.1-linux/` and `climb_race-v0.1-linux.tar.gz`
(`.zip` from a Windows build): `games/<program>` laid out as in `bin/` (so
it finds `runtime/` and `lib/` one folder up), `runtime/` without saves,
logs, layouts and other games' folders, `lib/`, a `play.sh` (or
`<game>.bat`) that starts it, `README.txt` and the licences. It packs what
the build holds for the platform it was built for. Paid art never goes
out: the art check (`art_guard.sh`) refuses the export, so a game with
Synty art needs its art cooked first (docs/COOKED_ART.md). `--json` ends
with one JSON line (`ok`, `folder`, `archive`, `files`, `bytes`).
Tests: `tools/packaging/test_export_game.py`.

## Running from any folder

Games open shaders, fonts and manifests by relative path. When the working
directory has no compiled shaders (`shaders/*.spv`), `khy::Application`
switches to the runtime folder before anything is loaded and logs that it
did (engine/src/Application.cpp, `enterRuntimeDirectory`). The runtime folder
is `runtime/` next to the program's kind folder (`bin/games/khy_demo` uses
`bin/runtime/`), or the program's own folder in a flat build (web, Android)
(engine/src/backends/sdl/RuntimeFolder.cpp). Path settings given as relative paths
(`KHY_ASSETS_DIR=../packs`, `KHY_INPUT_RECORD=run.tape`) are made absolute first,
from the folder you started in, so they still mean what you typed. So
`./build/bin/games/khy_demo` from the repository root, `./khy editor`, a
desktop launcher, or a file manager's double-click all work.

## Not done yet

- macOS `.app` bundles (the Platforms workflow builds macOS but nothing
  packages it).
- Code signing: Windows SmartScreen warns on first start.
- A bundled software Vulkan driver for machines without a GPU driver.

### Symbols

A crash report from a released program can only be turned into function names and lines with the symbols of exactly that
build, so a release run keeps them: `tools/packaging/keep_symbols.sh` encrypts the `-symbols` archives and the run holds
them as the artifacts `symbols-linux` and `symbols-windows`. They are not part of the release. Take them off the run
before it drops its artifacts, and keep them with the version in the folder name. To open one:

```bash
tools/packaging/keep_symbols.sh --open khymera-engine-v0.1.0-alpha.1-linux-x86_64-symbols.tar.gz.enc <private key>
```

The private key is the maintainer's and not in the repository. A fork that makes its own releases puts its own public
key in `tools/packaging/symbols_public.pem`:

```bash
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out symbols-private.pem
```

```bash
openssl pkey -in symbols-private.pem -pubout -out tools/packaging/symbols_public.pem
```
