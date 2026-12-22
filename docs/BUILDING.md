# Building and running Khymera Engine

This document exists because a real person, on real hardware (AMD
Radeon RX 9070XT + Ryzen 7 9800X3D, Arch Linux), tried to build this
engine following only HISTORY.md and hit several real, undocumented
gaps: missing system packages, a Boost detection quirk, and a Vulkan
crash that only showed up on real hardware, not the sandbox this
engine was originally built in. Everything below was written to close
those specific gaps, not written speculatively.

## 1. System packages

You need packages for: a C++20 compiler + build tools, Vulkan
development headers, X11/Wayland windowing libraries (SDL3 is built
from source, so *its* build-time dependencies are yours too), and —
only if you want the CGAL-based tetrahedralizer tool
(`KHY_ENABLE_TETRAHEDRALIZER=ON`) — CGAL, Boost, GMP, MPFR, and Eigen3.

### Debian / Ubuntu

```bash
sudo apt-get update
sudo apt-get install -y \
    build-essential cmake ninja-build git \
    libvulkan-dev vulkan-tools mesa-vulkan-drivers glslang-tools \
    libdrm-dev libxkbcommon-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev \
    libxinerama-dev libwayland-dev \
    libfreetype-dev pkg-config libudev-dev libdbus-1-dev \
    libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libdecor-0-dev \
    libexpat1-dev libxml2-dev

# The last line keeps SDL's configure free of warnings: EGL for its Wayland
# backend, ALSA audio, libdecor (window borders on GNOME/Weston), and
# expat/libxml2 so build-setup/cmake/wayland_scanner.cmake can build the newer
# wayland-scanner SDL's protocol XML needs (Ubuntu 24.04 ships 1.22).

# Strongly recommended, not required to build or run: Vulkan validation
# layers. This project's own sandboxed development environment ran
# without these for most of its history, and it genuinely cost real
# debugging time — a real crash (RmlUi's debugger "Outlines" tool)
# showed up as a bare, symbol-less segfault deep inside the graphics
# driver, with nothing actionable to go on, until these were finally
# installed and turned it into an exact, specific error message
# instead. See HISTORY.md "Immediate next slices" for the full account of
# what that one install uncovered (three real bugs, not just one).
sudo apt-get install -y vulkan-validationlayers

# Only needed for -DKHY_ENABLE_TETRAHEDRALIZER=ON:
sudo apt-get install -y libcgal-dev libgmp-dev libmpfr-dev libboost-dev libeigen3-dev
```

### Arch Linux

```bash
sudo pacman -S --needed \
    base-devel cmake ninja git \
    vulkan-icd-loader vulkan-headers vulkan-tools glslang \
    extra-cmake-modules libdrm libxkbcommon xorg-server-devel \
    wayland libdecor alsa-lib expat libxml2 freetype2

# Strongly recommended, not required — see the Debian/Ubuntu block
# above for why.
sudo pacman -S --needed vulkan-validation-layers

# Only needed for -DKHY_ENABLE_TETRAHEDRALIZER=ON:
sudo pacman -S --needed cgal boost boost-libs eigen
```

Install the Vulkan driver package matching your actual GPU too, if
`vulkan-tools`' `vulkaninfo` doesn't already report a usable device —
`vulkan-radeon` (AMD, open-source RADV) or `amdvlk` (AMD's own
closed-source driver) on Arch; `mesa-vulkan-drivers` (already listed
above) generally covers AMD/Intel on Debian/Ubuntu. NVIDIA needs the
proprietary driver package for your distro either way.

### A note on why this list might still be incomplete for you

This list was assembled by cross-referencing what a real Debian-based
sandbox needed to build this engine successfully, translated to Arch
package names, plus the exact extra packages one real Arch user
reported needing that weren't documented anywhere before. If you hit a
missing-package error this list doesn't cover, that's a real gap in
this document -- please report it (or add it here) rather than
silently working around it, so the next person doesn't hit the same
wall.

## 2. Building -- the short version

```bash
cmake --workflow --preset everything
```

That's the whole thing: configures **and** builds, with every optional
feature (FEMFX physics, the CGAL tetrahedralizer, GPU profiling, Lua)
turned on at once. This needs CMake 3.25+ (`cmake --version` to check --
Arch's `cmake` package is always current enough; Debian/Ubuntu LTS
releases sometimes ship older CMake, in which case see the manual
build below instead).

A `default` preset also exists (`cmake --workflow --preset default`) --
matches this project's actual default option values: FEMFX on (task 15j;
off only in a browser), no tetrahedralizer, no GPU profiler (Lua is on).
`-DKHY_ENABLE_FEMFX=OFF` gives the smallest, fastest build: the core
engine, `khy_demo` and the test suite, without the games, demos and tools
that need FEMFX (tennis, the physics bench, sea, jiggle, melt).
FEMFX costs build time: see "FEMFX is on by default" below.

Hardware presets build for one kind of device: `steam-deck`,
`handheld-pc`, `low-end-pc` and `android-arm64` (for example
`cmake --workflow --preset steam-deck`). What each one changes, and how a
game picks its settings per device, is in [PLATFORMS.md](PLATFORMS.md).

### Two ways to build: free CC0 assets only, or your own

The engine finds art in `assets/`: the free CC0 parts are committed or downloaded, and your own licensed
packs (Synty, Unity Asset Store, Mixamo, your sprite and sound packs) are never in git ([ASSETS.md](ASSETS.md)).
Two commands say which of the two a build uses (task 58):

| Command | What it does |
|---|---|
| `cmake --workflow --preset cc0` (or `build-setup/build-cc0.sh`) | **Free CC0 assets only.** Works from a fresh clone, also in the cloud. Licensed and non-free packs are never looked for, even if they are on this machine: the asset search skips `assets/synty`, `assets/unity-store`, `assets/sprites`, `assets/sounds`, `assets/animations/mixamo` and `assets/animations/synty`, and ignores `KHY_ASSETS_DIR` and the other settings that point at a pack. A game that wants a pack falls back to its CC0 stand-in (the blockout shapes) or says what is missing; the log says once "CC0-only build: skipping ...". Output goes to `build-cc0/`. |
| `build-setup/build-own.sh /path/that/holds/assets` | **Your own assets.** The same build, with the folder that holds your `assets/` baked in as the default `KHY_ASSET_ROOT`; setting `KHY_ASSET_ROOT` yourself still wins. Output goes to `build-own/`. The same in two commands (also the Windows steps): `cmake --preset own-assets -DKHY_OWN_ASSETS_DIR=/path/that/holds/assets`, then `cmake --build --preset own-assets`. Without a folder, a plain `cmake --workflow --preset everything` is also "own": it finds your packs the way ASSETS.md says. |

The CMake option behind them is `KHY_ASSETS` (`own`, the default, or `cc0`); `cc0` with `KHY_OWN_ASSETS_DIR` set
is refused. CI checks at every run that git tracks no licensed pack file. The CC0 build itself, and
`python3 tools/ci/check_cc0_build.py build-cc0` on its folder, run by hand (the workflow "Beta builds") and before the
beta. To check a download too: `python3 tools/ci/check_cc0_build.py build-cc0 path/to/the/unpacked/download`.

### FEMFX is on by default

`KHY_ENABLE_FEMFX` defaults to ON (task 15j), so a plain `cmake -B build` builds tennis and the deformable-physics demos
and CI's plain Debug job (`-DKHY_WARNINGS_AS_ERRORS=ON`) compiles FEMFX on every push. It is OFF by default for the web
export (Emscripten) only; the `low-end-pc` and `android-x86_64` presets, and the server's Docker build, set it OFF
themselves.

Build cost (2026-11-25, GCC 13, Debug, 3 jobs, a cloud sandbox with 4 CPUs and 15 GB; [theory] for other machines): switching it on
recompiles the engine once, because the compile definition and the AVX2/FMA flags change for every file that includes FEMFX's headers. The
FEMFX library is about 40 files; its demos (physics, sea, jiggle, melt, tennis) add their own. Everything that FEMFX turns on (the library, the
engine, the tests and those demos) built in about 16 minutes here with no warnings. A machine that only needs the rigid-body side can
keep the old speed with `-DKHY_ENABLE_FEMFX=OFF`. Note that `tennis` also needs voice chat (`KHY_ENABLE_VOICE`, on by default): with it
off tennis fails to link, whatever FEMFX is set to.

### Building manually, without presets

Equivalent to the `everything` preset, spelled out -- useful if your
CMake is older than 3.25, or you want a specific subset of features
rather than all of them:

```bash
cmake -B build -G Ninja \
    -DKHY_ENABLE_FEMFX=ON \
    -DKHY_ENABLE_TETRAHEDRALIZER=ON \
    -DKHY_ENABLE_GPU_PROFILER=ON \
    -DENGINE_ENABLE_LUA=ON

cmake --build build -j
```

Drop whichever `-D...=ON` flags you don't want -- everything defaults
to `OFF`.

Headphone sound with Steam Audio's measured HRTF (docs/AUDIO.md
"Steam Audio") is its own switch, not in any preset because the SDK is a
180 MB download (Linux and Windows x64): add `-DKHY_ENABLE_STEAM_AUDIO=ON`.
It puts `libphonon.so` in `bin/lib/` (Linux) and `phonon.dll` next to each program (Windows). See the root `CMakeLists.txt`'s own `option(...)` calls for
the exact list and what each one gates.

### If one test fails: `IsolationWrites.TheArmedGuardRefusesTheProgramsFolder`

The write guard allows the temp folder by design. The test stands in a "program folder" next to where you run it, so a build tree *inside* the temp folder
(a RAM disk under `/tmp`, as in the cloud) used to make it fail. It now puts the stand-in at the filesystem root in that case. Running as root changes
nothing here: the guard is the engine's own check, not the filesystem's.

### Unity build (clean builds and CI only)

`-DKHY_UNITY_BUILD=ON` (off by default; the normal build is exactly as before) compiles the engine library in combined units of 16
files. A clean build of the engine library is faster (the cpp-usage audit measured 281 s down to 159 s on 4 cores with 59 files left
out; with the longer list below the gain is smaller, and not measured yet), but changing one `.cpp` recompiles its whole unit (about
9 s became 20 s), so use it for a clean build or CI and leave it off for day-to-day work. About 130 of the engine's 430 files stay out of the units and build on their own (`KHY_UNITY_SKIP` in
`engine/CMakeLists.txt`): they have private helpers or types named like another file's (`lower`, `positionOf`, `Reader`, `Writer`,
`colourVec`...), a header library's implementation, or a type with internal linkage inside a class. To bring a file back into the
units, give its private helpers names no other file uses, take it off the list and build with the option on and
`-DKHY_WARNINGS_AS_ERRORS=ON`: any clash is then a compile error that names both files. The timed clean build with GCC 16, with and
without the option, is the PC's to measure.

### Link-time optimisation (release builds)

`-DKHY_ENABLE_LTO=ON` optimises across the whole program (task 112): the expected gain is a few percent in frame time and size (not yet measured here; the timings with and without LTO on GCC 16 are still to be taken), and the optimised hardware presets (`everything-release`, `steam-deck`, `handheld-pc`,
`low-end-pc`) turn it on. Costs: the link takes minutes and a lot of memory (use `-j` with care on a small machine), and it is off in
Debug, in the web build, in the Android presets and for the hot-reload libraries on purpose. Without a preset: `cmake -B build -G Ninja
-DCMAKE_BUILD_TYPE=Release -DKHY_ENABLE_LTO=ON`.

Vendored code and LTO: FSR2, FSR3 and astcenc are kept out of LTO (FSR2 and FSR3 define same-named structs with different layouts, which
LTO reports as one-definition-rule violations; astcenc has two similar warnings). Lua and RmlUi get link-time `-Wno-stringop-overflow`
and `-Walloc-size-larger-than=max` respectively, because GCC reports those warnings at the link, where compile-time flags do not
reach. Result on GCC 13 (rmlui_demo, Release + LTO): 0 warnings. GCC 16 and clang 18 link logs still need a look.

### If Boost isn't found automatically (a known Arch/CGAL/CMake quirk)

The tetrahedralizer's `CMakeLists.txt` now auto-detects the standard
`/usr/include/boost` location as a fallback if CGAL's own internal
Boost search comes up empty -- this was a real, reported problem on
Arch (Boost genuinely installed, but not found without manually
passing `-DBoost_INCLUDE_DIR=/usr/include`), and the fallback should
handle it automatically now. If you still hit a Boost-related CMake
error, that manual flag is the direct workaround:

```bash
cmake -B build -G Ninja -DKHY_ENABLE_TETRAHEDRALIZER=ON -DBoost_INCLUDE_DIR=/usr/include
```

## 3. Running the demos

Everything you can start is in `build/bin`, one folder per kind
(`editor/`, `games/`, `demos/`, `tools/`, `benchmark/`, `tests/`), and
`build/bin/runtime/` holds the compiled shaders, fonts, assets and each
game's `game.json`. A program finds `runtime/` by itself, so it runs from
any folder ([WHERE_IS_WHAT.md](WHERE_IS_WHAT.md)). With the
`everything-release` preset the folder is `build-release/bin` instead
(each preset's `binaryDir`, plus `/bin`).

`./khy` in `build/bin` starts anything by name:

```bash
cd build/bin
./khy editor              # the editor
./khy game racing         # a game from games/
./khy demo cloth          # a demo from demos/ ("_demo" may be left out)
./khy list                # every program, by kind
./khy install-icon        # Linux: the compass icon in the taskbar and app menu (EDITOR.md "The icon")
```

Or start a program by its path:

```bash
cd build/bin
./games/khy_demo          # the walkable showcase: every system in one small level
./tools/khy_physics_bench # needs KHY_ENABLE_FEMFX=ON (the default now) -- deformable objects falling, the scripted physics benchmark (KHY_PHYSICS_BENCH) and the Bodies lab (KHY_OPTION_LAB=bodies)
./tests/khy_tests         # the test suite -- safe to run from anywhere, no assets needed
./tools/khy_physics_benchmark   # needs KHY_ENABLE_FEMFX=ON (the default now) -- measures the real multithreading speedup on YOUR hardware
```

The whole test suite side by side, one part per processor (what CI does with
its two unoptimized builds):

```bash
python3 tools/ci/run_test_parts.py build/bin/tests/khy_tests
```

A test that fails there runs once more by itself, since a few tests measure
time; failing twice, or a part that crashes, fails the run.

`khy_tetrahedralizer` (needs `KHY_ENABLE_TETRAHEDRALIZER=ON`) is a
command-line tool, not an interactive demo:

```bash
./khy_tetrahedralizer <input.off> <output.ktet.json> [facet_size] [cell_size]
```

## 4. The GPU profiler (VulkanProfiler) -- optional, and a separate build of its own

`-DKHY_ENABLE_GPU_PROFILER=ON` alone only makes this engine *look for*
the `VK_LAYER_PROFILER_unified` Vulkan layer at startup. If it isn't
installed on your system, the engine logs a warning and runs normally
without it -- this is intentional, not a bug. To get the actual
profiler overlay, you need to separately clone, build, and install
VulkanProfiler (<https://github.com/lstalmir/VulkanProfiler>) itself:

```bash
# Debian/Ubuntu build deps for VulkanProfiler specifically:
sudo apt-get install -y extra-cmake-modules libdrm-dev libxkbcommon-dev \
    libx11-dev libxext-dev libxcb1-dev libxcb-shape0-dev

git clone --recursive https://github.com/lstalmir/VulkanProfiler
cd VulkanProfiler && mkdir cmake_build && cd cmake_build
cmake .. -DCMAKE_BUILD_TYPE=Release && make all -j$(nproc)
sudo cmake --install . --prefix /usr/local/
sudo ldconfig   # do not skip this -- the layer won't be found without it
```

See HISTORY.md "GPU profiler (VulkanProfiler) integration" for what's
actually verified to work once it's installed, and what's honestly
still incomplete (`vkGetProfilerFrameDataEXT` querying real per-frame
data is written but disabled behind a separate, off-by-default flag
after a real, diagnosed crash -- see that section for the full account).

## 5. Cross-machine build benchmarking

```bash
cmake -P tools/build_benchmark.cmake everything   # or "default"
```

One command, works identically on Windows/Linux/macOS (it's a CMake
script, not bash/PowerShell — CMake is already required either way, so
this needs nothing extra). It **deletes any existing `build/`
directory first** — this matters: a partially-built or stale `build/`
would make the timing numbers meaningless for comparing against
someone else's from-scratch build, so every run genuinely starts clean.

It configures, builds, and runs the full test suite, timing each step
and counting warnings/errors directly from the captured compiler
output — not just the exit code. Everything gets written to a single,
timestamped, hostname-tagged file under `benchmark_logs/` (e.g.
`benchmark_logs/build_log_20260905_042808_yourhostname.txt`), with a
short summary at both the top (system info: OS, CPU core counts,
memory, CMake version) and bottom (configure/build/test times and
pass/fail), plus the complete raw output below that for anyone who
needs to dig into a specific failure.

**Send that whole log file back** for a direct, apples-to-apples
comparison against results from other machines — different OS,
different CPU, different core count, integrated vs. discrete GPU, and
eventually laptop and mobile hardware too. This tool covers build and
test performance only; a separate *runtime* performance benchmark
(frame rates, physics throughput across different GPUs) is real,
planned future work, not something this script measures.

## 6. If something still doesn't work

**`Fatal error: Vulkan error (-6) in: vkCreateInstance(...)`** -- this
was a real bug, found on exactly this kind of report (real AMD
hardware, GPU profiler enabled) and fixed: a required Vulkan extension
(`VK_EXT_layer_settings`) wasn't being enabled alongside the profiler
layer's settings, which some real drivers reject more strictly than
this project's original software-rendered test environment did. If
you're on a version of this engine from before that fix, updating
should resolve it. If you still hit this after updating, the engine
retries automatically without the profiler layer rather than crashing.
That case is the machine's layer install (its manifest is registered but
its library doesn't load), not a problem in the game, so it is one info
line in the log, `optional layer 'VK_LAYER_PROFILER_unified' is installed
but does not load on this machine`, and nothing in the editor's Problems
(task 149). Reinstall the layer, or remove its manifest, to make the line
go away.

**Build warnings** -- a genuinely clean build (compiler warnings, not
CMake messages) is expected now; if you see warnings from `third_party/
FEMFX` or SDL3's vendored source specifically, that's a regression
worth reporting, not something to ignore. Newer compilers (GCC 15/16)
include fewer standard headers through other headers, so a file must
include what it uses; `python3 tools/ci/check_std_includes.py` (a CI job)
catches a missing `#include <algorithm>` and similar before a GCC 16 user
does. Warnings from your own game
code, if you're writing one, are not suppressed -- that's deliberate.

**Something else** -- check HISTORY.md "What's not done yet" sections
throughout (each major feature area has one) before assuming a gap is
a bug; several genuine, honestly-documented limitations exist (no
GPU-based physics, single-shape-only content pipeline, no dynamic
lighting, and others) and are not build problems.
