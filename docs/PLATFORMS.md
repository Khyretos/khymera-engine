# Platforms and hardware targets

What a game made with khymera-engine can run on today, what needs more work,
and what consoles take. Short version:

- **Windows, Linux and Steam Deck work now.** Android builds an
  installable APK of every demo ([ANDROID.md](ANDROID.md)); iOS and macOS
  are planned ([#56](https://github.com/Khyretos/khymera-engine/issues/56),
  [#26](https://github.com/Khyretos/khymera-engine/issues/26)).
- **Consoles need a licence from the console maker.** That's not something
  an open-source engine can get around, but the engine is laid out so a
  licensed developer can add a console without changing the engine itself.
- **Same engine, same game, predictable scaling.** A phone will never be as
  fast as a gaming PC. What the engine promises is that each kind of device
  starts on settings that suit it, and that `khy_bench` measures each one.

---

## 1. What runs where

| Platform | Status | Graphics | Build it with |
|---|---|---|---|
| Linux (x86-64) | ✅ works | Vulkan | `cmake --workflow --preset default` |
| Windows (x86-64) | ✅ works | Vulkan | MinGW cross build: `docker compose -f build-setup/docker-compose.yml run --rm windows` ([BUILDING.md](BUILDING.md)). Every game's .exe carries the engine icon (assets/branding/khymera-engine.rc); a game lists its own .rc in its sources to use its own |
| Steam Deck | ✅ works (it's Linux) | Vulkan | `cmake --workflow --preset steam-deck` |
| PC handhelds (ROG Ally, Legion Go, MSI Claw) | ✅ works (Windows or Linux) | Vulkan | `cmake --workflow --preset handheld-pc` |
| Old / low-end PCs | ✅ works | Vulkan, or software (lavapipe) | `cmake --workflow --preset low-end-pc` |
| Android (arm64) | 🟡 APK builds in CI, FEMFX on NEON through SIMDe, a Google Play bundle (`--store`, not uploaded); on-screen touch controls | Vulkan | `cmake --workflow --preset android-arm64` + `build-setup/android/build_apk.py`, or `docker compose -f build-setup/docker-compose.yml run --rm android` ([ANDROID.md](ANDROID.md)) |
| iPhone / iPad | 🟡 builds as an .app with Xcode on a Mac (simulator first); not run yet ([MACOS.md](MACOS.md)) | Vulkan via MoltenVK | a Mac with Xcode: `cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS` |
| macOS (Intel and Apple Silicon) | 🟡 builds and unit tests on the macOS CI job; games start on MoltenVK, `.app` per game ([MACOS.md](MACOS.md)); waiting for a run on a real Mac | Vulkan via MoltenVK | a Mac: `cmake -S . -B build -G Ninja && cmake --build build`, then `tools/packaging/macos_app.sh` |
| Web browser | 🟡 starter_game plays in Chromium (WebGL2); online play joins PC hosts and servers over WebSocket (no hosting, LAN search or join codes in a browser); FEMFX and what the GL tier doesn't draw yet are missing ([WEB.md](WEB.md)) | WebGL2 (the GL tier) | `emcmake cmake --preset web`, then `tools/packaging/web_export.py` ([WEB.md](WEB.md)) |
| Nintendo Switch / Switch 2 | 🔒 licensed developers only | Vulkan is supported there | see [section 4](#4-consoles) |
| Xbox Series X\|S | 🔒 licensed developers only | Direct3D 12 (needs a render backend) | see [section 4](#4-consoles) |
| PlayStation 5 | 🔒 licensed developers only | Sony's own API (needs a render backend) | see [section 4](#4-consoles) |

Why FEMFX is missing on ARM: AMD's deformable physics is written with x86
AVX instructions. Phones and Apple Silicon get Jolt (rigid bodies, ragdolls,
breakables) until the port in [#26](https://github.com/Khyretos/khymera-engine/issues/26).

---

## 2. Hardware targets

A **hardware target** is a kind of device plus the settings a game starts
on there (`khy/HardwareTarget.h`). The engine picks one at startup and logs
it:

```
[Application] Hardware target: steam-deck (DMI product Jupiter); platform backend: desktop
```

| Target | Picked when | Starts on |
|---|---|---|
| `desktop` | any other PC | engine defaults (4x MSAA, shadows, full resolution) |
| `desktop-low` | 2 cores or fewer, or under 6 GB RAM | no MSAA, shadows, bloom or contact shadows; 60% render scale with dynamic resolution; 768 MB texture budget; closer LOD; 60 fps cap. "2 cores" and "6 GB" are what the program may use: a taskset or a cgroup limit counts (tools/benchmarks/constrained.sh) |
| `software-gpu` | the only Vulkan device is the CPU (Mesa lavapipe: a graphics chip with no Vulkan driver), instead of `desktop` or `desktop-low` | no MSAA, no shadows, 75% render scale, no fps cap; the UI stays at full resolution |
| `steam-deck` | Steam Deck LCD or OLED, or Steam's Game Mode | fullscreen, 2x MSAA, 60 fps cap, UI 25% larger |
| `handheld-pc` | ROG Ally, Legion Go, MSI Claw | fullscreen, 2x MSAA, 75% render scale, 60 fps cap, UI 25% larger |
| `android` | Android | no shadows, 70% render scale, 60 fps cap, UI 50% larger |
| `ios` | iPhone / iPad | no shadows, 75% render scale, 60 fps cap, UI 50% larger |
| `web` | a web build ([WEB.md](WEB.md)) | 1024 shadow tiles, no fps cap (the browser paces frames to the display) |

**The player always wins.** A target only changes the *defaults*. Anything
the player set in the Settings menu (saved in `settings.json`) keeps their
value, and "Reset to defaults" goes back to the device's defaults, not the
desktop ones.

### Choosing a target yourself

In order of priority:

1. `KHY_TARGET=steam-deck ./games/my_game`: try any target on your own PC. Great
   for checking that your UI is readable at Steam Deck size.
2. A build preset: `cmake --preset steam-deck` compiles with
   `KHY_DEFAULT_TARGET=steam-deck`, so that build starts as a Steam Deck.
3. Automatic detection (the "Picked when" column).

### Your own targets and tiers

Ship a `targets.json` (or `targets.yml`, see [DATA_FILES.md](DATA_FILES.md))
next to your game to add targets or tune the built-in ones. The `settings`
part uses exactly the same format as `settings.json`:

```yaml
# targets.yml
targets:
  - name: steam-deck        # tune a built-in: only what you list changes
    targetFps: 40
    settings:
      graphics: { frameRateLimit: 40 }
  - name: arcade-cabinet    # a brand-new one; pick it with KHY_TARGET
    displayName: Arcade cabinet
    targetFps: 120
    settings:
      graphics: { fullscreen: true, msaa: 8, frameRateLimit: 120 }
```

In code, `app.hardwareTarget()` tells you where you're running
(`targetFps` is the frame rate to budget your content for), and
`khy::registerHardwareTarget()` adds a target from C++.

### Build presets

Every preset is in `CMakePresets.json`; `cmake --list-presets` shows them.

| Preset | CPU code | Notes |
|---|---|---|
| `steam-deck` | `-march=znver2` (Zen 2) | Also runs on Zen 2 or newer AMD PCs; not guaranteed on Intel or older AMD |
| `handheld-pc` | `-march=x86-64-v3` (AVX2) | Any Intel/AMD CPU from about 2015 on |
| `low-end-pc` | baseline x86-64 (SSE2) | Only for CPUs without AVX2, which we don't support otherwise: you build it yourself (see [CPUs without AVX2](#cpus-without-avx2)) |
| `android-arm64` | arm64-v8a, Android 9+ | Needs the Android NDK in `$ANDROID_NDK_HOME` |

The downloadable builds on GitHub Releases ([RELEASES.md](RELEASES.md)) are
x86-64 builds **that need a CPU with AVX2**. They detect the device at
startup, so one download works on a desktop and a Steam Deck alike.

### CPUs without AVX2

**The engine needs a CPU with AVX2.** That is every AMD Ryzen, every Intel
Core from 2013 (Haswell) on, the Steam Deck and the PC handhelds, and the
current consoles. Some cheap or old chips lack it: Intel Core and AMD CPUs
from before about 2013 to 2015, and many low-cost Pentium, Celeron and Atom
chips sold until about 2021. On those, our downloads don't start: every
program of the engine checks the CPU first, before any AVX2 code runs, and
says so in plain words (in the terminal, and in a window when it was started
without one: a message box on Windows, zenity or kdialog on Linux), then exits
with code 86. On a 2010 Intel Core (Westmere):

```text
This build of Khymera Engine needs a CPU with AVX2, and this CPU does not have it.
(Most PCs from 2013 to 2015 on have AVX2.)
Missing: AVX, AVX2, FMA, F16C, LZCNT, BMI1.

To run on older hardware, rebuild the engine with the low-end preset:
    cmake --preset low-end-pc
    cmake --build --preset low-end-pc

How, and what it costs: docs/PLATFORMS.md, "CPUs without AVX2"
https://khyretos.github.io/khymera-engine/PLATFORMS.html#cpus-without-avx2
```

`KHY_PRETEND_OLD_CPU=1` shows that message on a new PC. The check compares
what the build was compiled for with what the CPU and the operating system
can run, so it fits any preset; how it gets to run first is in
[`khy/CpuCheck.h`](../engine/include/khy/CpuCheck.h).

This is a choice: we build for the newer instruction sets because that is
where the speed is (see [Which version we use](DEPENDENCIES.md#which-version-we-use)).
Supporting every old CPU in the same download would cost every player
speed. A developer who wants a game to run on such hardware can still have
it, by building the engine for it:

```sh
cmake --preset low-end-pc            # baseline x86-64: SSE2 only
cmake --build --preset low-end-pc
```

The job `low-end-build` keeps this promise (task 107b; it runs by hand, workflow "Beta builds"): it builds the preset and
`tools/ci/check_no_avx.py` disassembles every object, failing on any AVX, FMA, F16C, BMI or SSE4
instruction outside the libraries that ask the CPU first (Opus, RNNoise, miniaudio, Box2D's
wide solver, SDL's blitters, meshoptimizer).

What that preset changes, and what it costs:

| Part | In the normal build | In `low-end-pc` |
|---|---|---|
| Jolt (3D physics) | SSE4, AVX, AVX2, FMA, F16C, LZCNT/TZCNT (Jolt's `USE_*` options; Jolt passes them on, so every file of the engine and of everything built on it is compiled with them) | All off: Jolt's plain SSE2 code, slower |
| AMD FEMFX (soft bodies, squashy and breakable objects) | On in our release builds; needs AVX2 | Off: `tennis`, the physics demo and the physics tools are not built |
| Opus, RNNoise, Box2D | Pick their AVX2 code at run time | The same: they check the CPU themselves, so nothing to change |
| Your own game code | Whatever you write | Don't use AVX2 intrinsics without a CPU check |

What it costs in speed, `khy_bench` on the same machine (task 107, a
4-core cloud machine, GCC 13, Release, FEMFX off in both, medians):
3D physics steps (Jolt crates, cloth, hair) about 10 to 20% slower, Jolt
raycasts 1.8 times as slow, the MLS-MPM water step and the light-probe bakes
1.3 to 1.4 times, 2D physics 1.3 to 1.5 times; audio, Lua and networking
within 10 to 20%. A frame that fits in 16.7 ms (60 fps) with time to spare
on a newer PC usually still fits; a busy physics scene may not. These
numbers compare the two builds on one new CPU; an old CPU is also slower
in itself, so measure on the hardware you target (`khy_bench`,
[BENCHMARKS.md](BENCHMARKS.md)).

The same works for any other part: every library version is a line in
`CMakeLists.txt` or `third_party/*/KHY_VENDORED.md`, so a game that has to
run on old hardware can pin an older version of a library or switch an
optional part off (`KHY_ENABLE_*`, `cmake -LH` lists them) and rebuild.
We don't test or ship those builds. `low-end-pc` was last checked by hand
in task 107 (2026-11-14): it builds, it starts on an emulated CPU without
AVX (`qemu-x86_64 -cpu Westmere`), and the engine's own code has no AVX
instruction left (a disassembly count); no CI job builds it yet (task 107b).

---

### The constrained test (PF9)

A weak PC can be imitated on a strong one: few cores, a RAM cap, the Low preset picked by the program itself.

```
tools/benchmarks/constrained.sh build/bin out/constrained --cores 0-1 --ram 4G sandbox tennis_singles ...   # ids: tools/benchmarks/profile.sh build/bin out --list
python3 tools/benchmarks/constrained_table.py out/constrained --md
```

- No `KHY_TARGET` is set. The program reads what it MAY use: the CPUs it is pinned to (`taskset`) and the cgroup limits
  (`cpu.max`, `memory.max`), so two cores or under 6 GB RAM picks `desktop-low` by itself (`khy::platform::deviceHints()`;
  unit tests `HardwareTarget.ACgroupLimitIsReadAsCoresAndMegabytes`).
- The table lists, per demo, the frame ms (p50, p95) against 16.7 (60 fps) and 33.3 (the 30 fps floor), the peak memory and the
  cores the program saw. A demo that does not start or finish is listed under the table and the script exits 1.
- This imitates the CPU and the RAM, not an iGPU: the GPU is the machine's own. The real iGPU check is a weak PC or the Mac Air.

## 3. Performance: what "the same everywhere" can mean

The hope is that every build performs the same. Honestly: the same **code**
runs everywhere, but a Steam Deck has about a tenth of a high-end PC's GPU
and a phone has to stay cool in a hand. What the engine does instead:

- **Starts each device on settings that fit it** (the targets above).
- **Takes only what it needs** ([ResourceGovernor](../engine/include/khy/ResourceGovernor.h)):
  half the cores by default (every core but one up to 4 cores), frame caps, a low cap in the background; the FEMFX step also takes the free core while the main thread waits for it (`performance.stepBorrowsCore`).
- **Measures instead of guessing.** `khy_bench` writes the target and the
  platform backend into every report, and
  `tools/benchmarks/docker/compose.yml` has hardware profiles from a 1-core
  floor to a Steam Deck-sized box (`docker compose -f tools/benchmarks/docker/compose.yml run --rm steam-deck`).
  Containers match cores and memory, not speed, so the numbers that matter
  come from running `khy_bench` on the real device ([BENCHMARKS.md](BENCHMARKS.md)).
- **Scales content**, not just resolution: debris budgets, physics LOD and
  particle counts ([SCALING.md](SCALING.md)).

So the promise is: *if your game hits 60 fps on the `steam-deck` target on
a Deck, it will hit it on every Deck*, because consoles and handhelds are
fixed hardware. PCs and phones vary, which is what the tiers are for.

---

## 4. Consoles

### What it takes

All three console makers only give their SDKs (the tools, libraries and
documentation needed to build for their hardware) to approved developers,
under a non-disclosure agreement (NDA). There is no legal way around this,
and it's why no open-source engine, Godot included, has console code in its
public repository.

| Console | Programme | What you need | Cost |
|---|---|---|---|
| Xbox | [ID@Xbox](https://www.xbox.com/en-US/developers/id) (Microsoft GDK) | Apply with your game; a company helps but small teams get in | Programme is free; dev kits are provided to approved developers |
| PlayStation | [PlayStation Partners](https://partners.playstation.net/) | A registered company | Free to apply; dev kits are bought |
| Nintendo Switch / Switch 2 | [Nintendo Developer Portal](https://developer.nintendo.com/) | Register, then apply with your game | Free to register; dev kits are bought |

Approval, dev kits and certification rules (each maker has a checklist a
game must pass before release) are between the developer and the console
maker. Porting studios also do this as a service for games built on
open-source engines.

### How khymera-engine is ready for it

The engine is split so that everything a console changes lives in a few
replaceable places:

| Layer | What handles it | On a console |
|---|---|---|
| Window, input, gamepads, audio device, threads, timers | **SDL3** | SDL's console ports are available to licensed developers from the SDL team; Xbox (GDK) support is in public SDL already |
| OS services SDL doesn't cover: device ID, secure random, CPU count, memory stats, cache folder, aligned memory, device detection | **`khy::platform`** (`khy/Platform.h`) | A private backend folder, below |
| Settings per device | **Hardware targets** | A `registerHardwareTarget()` or `targets.json` entry for the console |
| Rendering | Vulkan | Switch: Vulkan works. Xbox and PlayStation: need a render backend layer first ([#68](https://github.com/Khyretos/khymera-engine/issues/68)) |
| Physics, Lua, networking code, game code | plain C++ | Unchanged. FEMFX needs AVX2, which the current consoles' AMD CPUs have |

**Adding a platform backend.** Copy `engine/src/platform/desktop/` to a
private folder, implement the functions in `khy/Platform.h` with the
console SDK, and configure with:

```sh
cmake --preset default -DKHY_PLATFORM_BACKEND_DIR=/path/to/private/khy-platform-console
```

The folder's `backend.cmake` lists its sources (`KHY_PLATFORM_BACKEND_SOURCES`)
and libraries (`KHY_PLATFORM_BACKEND_LIBRARIES`). The engine itself doesn't
change, and the private code never has to touch this public repository,
which is what the NDAs require.

Anything that still says `#ifdef _WIN32` / `__linux__` outside
`engine/src/platform/` is either about a library (miniaudio's ALSA
messages) or a best-effort extra that returns nothing elsewhere (gamepad
port paths, the `/proc/cpuinfo` CPU name). New OS-specific code belongs in
the platform backend.

---

## 5. What's next

- **Render backend layer** so Direct3D 12 (Xbox), PlayStation and WebGPU
  (browsers) can sit next to Vulkan. First step: try SDL3's GPU API, which
  already has Vulkan, D3D12 and Metal backends and private console ones
  ([#68](https://github.com/Khyretos/khymera-engine/issues/68)).
- **Console-ready basics**: saves and settings through SDL3's storage API
  (consoles don't have a normal file system), suspend/resume, controller-only
  menus, a certification checklist ([#69](https://github.com/Khyretos/khymera-engine/issues/69)).
- **Steam Deck Verified**: controller glyphs, the on-screen keyboard, text
  readable at 1280x800, checked on a real Deck ([#70](https://github.com/Khyretos/khymera-engine/issues/70)).
- **iPhone / iPad** ([#56](https://github.com/Khyretos/khymera-engine/issues/56)),
  **Android APK and FEMFX on ARM, macOS, Web** ([#26](https://github.com/Khyretos/khymera-engine/issues/26)).
