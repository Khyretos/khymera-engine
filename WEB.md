# Web export

A game made with Khymera Engine can play in a web browser: on our site, on
itch.io, or from any static web host. The engine is built with
[Emscripten](https://emscripten.org) (MIT / NCSA) into WebAssembly and
draws through the GL tier ([plans/rhi.md](plans/rhi.md) R2) as WebGL2,
which every current browser has.

Status (P5, [plans/rhi.md](plans/rhi.md) R3): **starter_game builds and
plays in a browser** (checked in headless Chromium on a software GPU). What
the GL tier draws today (models, Lua, the sky, shadows, the menus, the tone
map, terrain, the ocean, particle effects, the Lua 2D layer, the day and
night cycle) draws on the web the same way; what it doesn't draw
(volumetric clouds, hair strands, the editor: compute or Vulkan only, see
[plans/rhi.md](plans/rhi.md)) isn't there on the web either. The log's
"GL tier: left out" line names what a game goes without.

## Build and export

You need the Emscripten SDK once (`emsdk install latest`, or your
distribution's `emscripten` package, 3.1.29 or newer: SDL3 needs it).

```sh
source ~/emsdk/emsdk_env.sh            # not needed with a distribution package
emcmake cmake --preset web             # build-web/, Release
cmake --build build-web --target starter_game
tools/packaging/web_export.py --build build-web --game starter_game --out dist/web
python3 tools/packaging/web/serve.py dist/web/starter_game   # then open http://localhost:8080/
```

`web_export.py` writes `dist/web/<game>/` and `dist/web/<game>.zip`:

| File | What it is |
|---|---|
| `index.html` | The page: a full-window canvas, a loading bar, and plain messages when the browser can't run the game |
| `<game>.js`, `<game>.wasm.gz` | The engine and the game |
| `<game>.data.gz`, `<game>.data.js` | The game's files (scripts, models, scenes, moods, shaders, fonts) and their loader |
| `<game>.late1.gz`, `.late2.gz`, ..., `<game>.late.json` | Big files the game starts without, fetched while it runs (see "Download size") |
| `khy-isolation.js` | Cross-origin isolation for hosts that can't set headers (see below) |
| `khy-saves.js` | Keeps what the game writes in the browser (see "Saves in the browser") |
| `LICENSE.txt`, `THIRD_PARTY_LICENSES.txt` | Ours, and every third-party part linked in, Emscripten's runtime too |
| `SOUND_CREDITS.txt` | With `--sounds`: the credit lines of the sound packs in it |

The game's files are what its CMake copies into `bin/` (the same files a
desktop download has), minus other games. Paid art packs never go in: the
export refuses, as `package.sh` does for downloads.

## Download size

Static hosts (itch.io too) send `.wasm` and `.data` files as they are, so
the export gzips them and the page unpacks them itself
(`DecompressionStream`; a host that unpacks them on the way is fine too).
And the big files the game can start without come after the start, one
batch after the other: first Noto Sans CJK (19 MB) and the color emoji
(11 MB), then the recorded sounds when the export has them ("Sound"), then
the sky pictures (10 of them, ~45 MB). Until a batch
arrives, a second or a few later on a fast line, Chinese, Japanese and
Korean text and emoji show as boxes and a mood with a sky picture shows its
gradient sky; then the UI and the sky pick them up (`khy::lateFilesArrived`,
khy/LateFiles.h). A game that starts on a picture sky keeps that one in the
first download: `--early assets/skies/clear_day.hdr`.

| starter_game | Before it starts | While it runs |
|---|---|---|
| Before (one .data, plain .wasm) | 90 MB | none |
| Now | 23 MB (wasm 5.7 MB, data 16.8 MB) | 25.5 MB of fonts, then the skies |

Measured in headless Chromium from a local server: the game runs 2.5 s
after the page opens and has its late fonts 1.2 s later. `--late PATTERN`
moves more files to after the start (a game's music, say); `--no-late`
keeps everything in the first download. The zip itself stays ~48 MB.

## Saves in the browser

The engine writes its files where it does on a PC (settings.json, save
slots, replays, the character creator's characters); in a browser those
live in the page's memory. `khy-saves.js` copies every file the game
wrote or changed into the browser's IndexedDB a moment later (every 2 s
when something changed, and when the tab is hidden or closed) and puts
them back before `main()` the next time the page opens, after the game's
own files, so a saved settings.json wins. The engine does nothing for it,
and it watches the whole file system rather than one save folder (games
save in several places). The engine's model cache comes along too, which
makes the second start faster.

The saves stay in that browser on that device, for that page's address:
clearing the site's data deletes them. Cloud saves
([SAVING.md](SAVING.md)) carry them further.

## Sound

A browser plays the engine's mixer through an AudioWorklet
(`engine/src/modules/WebAudioOutput.cpp`): a thread mixes 32 ms ahead
into a ring in the game's shared memory, and a few lines of JavaScript on
the browser's audio thread copy it out, so a slow frame on the main
thread no longer starves the sound (miniaudio's web backend used the
deprecated ScriptProcessorNode, on the main thread). Browsers start sound
only after the player clicks, taps or presses a key on the page; until
then the mixer runs on at real time and drops what it mixes, so sounds
end when they should.

Recorded sounds (AUDIO.md "Sound library") are not in git, so a build from
the repository has only the engine's own ambience loops. `web_export.py
--sounds DIR` adds a library to the export. The browser downloads its files
and anyone may take them, so it must hold CC0 effects only; make one from
the free packs:

```sh
python3 tools/sounds/map_sounds.py --source <folder of pack zips> --out DIR \
    --only Essentials_Series_NOX_SOUND --only inteface_sfx_pack_1 --only "Convenience Store" \
    --skip "*/music/*" --pins tools/sounds/cc0_pins.json --flac --trim "inteface*"
```

The sounds come after the game starts (a late batch, about 25 MB, the same
file for every demo on a site). Events those packs have nothing for (guns,
explosions, breaking) stay silent.

## Putting it online

- **itch.io:** upload the zip as an HTML game and tick **"SharedArrayBuffer
  support"** in the embed options.
- **Our site, GitHub Pages, any static host:** copy the folder. Hosts that
  can't send headers get them from `khy-isolation.js`, which installs itself
  as the page's service worker and reloads the page once.
- **Trying it locally:** `serve.py` sends the headers itself. Opening
  `index.html` as a file doesn't work: browsers don't run WebAssembly
  threads from `file://`.

Why the headers: the engine's task pool, background loading and audio are
threads, which in a browser are Web Workers sharing one memory
(SharedArrayBuffer). Browsers give that only to a page sent with
`Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`.

## Frame times

`index.html?stats` shows the frame time in the top right corner, against the
16.7 ms a 60 fps frame has: **work** is the game's own time in a frame (the
engine times it between two waits for the browser), **shown** the time
between frames on screen. Work under 16.7 ms on a 60 Hz display means the
game keeps up; shown then stays at the display's refresh.

## Trying switches

A developer build reads `KHY_*` switches from the page's address, as the
desktop builds read them from the environment:
`index.html?KHY_MOOD=night&KHY_FIXED_DT=60`. `KHY_SHOTS=90:/shot.png` saves a
screenshot into the page's memory, where `Module.FS.readFile('/shot.png')` reads it back. Shipping builds
(`KHY_SHIPPING=ON`) ignore them, as they ignore the environment.

## How it works

- **Flags for everything** (`build-setup/cmake/web.cmake`): every library is compiled
  with `-pthread` and `-fexceptions`, no shared libraries, and each game
  links with WebGL2, a growing memory and a pool of workers started with
  the page (`KHY_WEB_WORKER_POOL`, 4 x `KHY_WEB_CORES` + 9 = 25; the engine counts at most `KHY_WEB_CORES`, 4, cores in a browser).
- **The renderer:** a web build always starts on the GL tier as GLES 3.0
  (`gpuBackendFromEnvironment`), which is WebGL2. The Vulkan code is
  compiled in but never started (volk finds no driver), the same as a
  desktop run with `KHY_RENDERER=gles`.
- **The frame loop:** a browser draws only when the page gives control
  back, so `Window::pollEvents` waits for the next animation frame once a
  frame. Asyncify keeps `Application::run`'s loop and every local in it as
  they are: only the functions on the stack at that moment (`main`,
  `Application::run`, `Window::pollEvents`, `build-setup/cmake/web_asyncify.json`) are
  rewritten, so the rest of the engine runs at full speed. The browser
  paces animation frames to the display, so that is the vsync.
- **Hardware target:** `web` (khy/HardwareTarget.h): 1024 shadow tiles, no
  fps cap.

## Online play

A web build joins games over WebSocket (`khy::net::WebSocketTransport`
on the browser's own WebSocket); every host on a PC and every
`khy_server` listens for it beside ENet, so browser and PC players share
a match (NETWORKING.md "Browser players"). Type the host's address as on
a PC, or a `ws://`/`wss://` URL; developer builds also take it from the
page address: `index.html?KHY_NET=join:ws://192.168.1.20:27960/`.

`tools/web_net_probe` checks it end to end: the engine's client
(WebSocket, encryption, NetClient) compiled to WebAssembly joins a
desktop `khy_server` in Chromium and walks a circle:

```sh
emcmake cmake --preset web && cmake --build build-web --target web_net_probe
build/bin/tools/khy_server --port 27960 &                 # a desktop build
python3 tools/web_net_probe/run_probe.py build-web  # prints PROBE OK players=... id=...
```

The server list works in a browser too (NETWORKING.md "Browser
players"). With `--directory` the probe asks a directory for the list
over WebSocket first and joins the first server there that takes browser
players:

```sh
build/bin/tools/khy_server --roles directory &
build/bin/tools/khy_server --port 27960 --public --directory 127.0.0.1:27950 &
python3 tools/web_net_probe/run_probe.py build-web --directory ws://127.0.0.1:27950/
# PROBE OK players=... id=... listed=1 via=<the server's name>
```

Voice chat works in a browser too (NETWORKING.md "Browser players"). The
probe checks it with Chromium's fake microphone (a beep): one tab sends,
another listens.

```sh
build/bin/tools/khy_server --port 27960 &
python3 tools/web_net_probe/run_probe.py build-web --voice listen --name Listener --port 8096 --timeout 70 &
python3 tools/web_net_probe/run_probe.py build-web --voice send --name Talker --port 8097
# PROBE OK ... mic=384768 sent=400 (on)        8 s of microphone, 400 Opus frames
# PROBE OK ... heard=212 level=0.103           the other tab decoded the beep
```

The demos that always have networking (Climb Race, Racing, Party, Rollback
Fight, Tennis, Flying) build for the web too: on their own, split screen, or
joining over WebSocket. Rollback Fight's online matches need UDP, so a browser
offers its matches against the bot, for two players and the rollback test.

## Soft bodies (FEMFX)

A web build with `-DKHY_ENABLE_FEMFX=ON` compiles AMD FEMFX to WebAssembly:
its x86 SSE/AVX2 code runs on WebAssembly SIMD through SIMDe, as on phones
(third_party/simde/KHY_VENDORED.md). Every library in a web build is compiled
with `-msimd128` (build-setup/cmake/web.cmake; every current browser has it), Jolt uses
its SSE 4.2 path there too (`USE_WASM_SIMD`).

Checked with `khy_physics_lab` in Node against the x86 build on the same PC:

| Check | x86 (AVX2) | WebAssembly |
|---|---|---|
| Resting stress, grid crate (decides whether a prop breaks under its own weight) | 369598 | 368830 (0.2% lower) |
| Resting stress, snapped crates, 3 seeds | 473991 / 582630 / 663943 | 473040 / 582430 / 655110 |
| Crate shot at 18 m/s: strength where it stops breaking | between 100000 and 300000 | the same |
| Fracture drops, pieces (Voronoi / splinters / shards / glass) | 16.0 / 28.7 / 37.7 / 32.0 | 16.0 / 29.0 / 35.3 / 32.3 |
| Step time, fracture drops (one thread) | 0.04-0.16 ms | 0.08-0.32 ms (about 2x) |

The physics module draws on the GL tier too (its meshes, textures and
shadows go through the RHI device), so `physics_demo` exported with
`web_export.py` from such a build shows its soft and breaking bodies in the
browser, as on the desktop.

The strength where the shot crate stops breaking sits right at 100000,
FEMFX materials' usual `fractureStressThreshold` (the showcase's glass and
stone): with `LAB_BASES=60000,...,160000` the cloud's x86 build and the
WebAssembly build both break into 19 pieces up to 100000 and stay whole
from 110000, while a Ryzen 9800X3D's x86 build already stays whole at
100000. Such a hit is a coin toss at that strength on any machine; it isn't
the browser.

Piece counts differ by a piece or two, as on ARM: float rounding decides
which crack opens first. To repeat it: `emcmake cmake --preset web
-DKHY_ENABLE_FEMFX=ON`, build `khy_physics_lab`, then `node
khy_physics_lab.js rest 3` (also `freefall`, `shoot voronoi 18`, `fracture
all 3 1`) next to the same commands on a desktop build.

Two things were needed: SIMDe's plain vector types (`SIMDE_NO_NATIVE`; with
WebAssembly's own type `__m128` and `__m128i` are the same type and FEMFX
overloads on them), and `-fhonor-nans -fhonor-infinities` after FEMFX's
`-ffast-math` (without them every stress read about 250000).

## Not on the web (yet)

| What | Why | Plan |
|---|---|---|
| Hosting, LAN search, server lists, join codes | They are UDP (ENet, the directory, the relay) | Join codes: the relay speaking WebSocket too. Hosting stays on PCs and servers |
| Valkey and Postgres storage | Sockets | Never (servers). Voice chat works (the browser's microphone, "Online play") |
| More than 16 lights at once | The many-lights pass needs compute. The 14 point lights reaching nearest the camera are drawn (`khy::foldManyLights`), without shadows | With a WebGPU back end (R5) |
| Recorded guns, explosions, breaking and music in the site's demos | Only CC0 sounds may be handed to a browser ("Sound"), and the free packs have none of these | When CC0 recordings of them are in a pack |
| Vulkan-only effects (SSGI, SSR, volumetric clouds, TAA, ray tracing) | WebGL2 has no compute shaders | A WebGPU back end later (R5); WebGL2 first as it runs everywhere now |
| Sound before the first click | Browsers start audio only after the player clicks, taps or presses a key | Never: the page asks for nothing, sound starts with the first input |
| Saves on the player's disk or in the cloud | A browser keeps files in its own storage (IndexedDB, "Saves in the browser") | Cloud saves (SAVING.md) through a WebSocket or HTTPS backend |
