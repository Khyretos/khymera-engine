# Web export

A game made with kk-engine can play in a web browser: on our site, on
itch.io, or from any static web host. The engine is built with
[Emscripten](https://emscripten.org) (MIT / NCSA) into WebAssembly and
draws through the GL tier ([plans/rhi.md](plans/rhi.md) R2) as WebGL2,
which every current browser has.

Status (P5, [plans/rhi.md](plans/rhi.md) R3): **starter_game builds and
plays in a browser** (checked in headless Chromium on a software GPU). What
the GL tier draws today (models, Lua, the sky, shadows, the menus, the tone
map) draws on the web the same way; what it doesn't draw yet (terrain,
ocean, particles, the Lua 2D layer: R2 part 5c) isn't there on the web
either.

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
| `<game>.js`, `<game>.wasm` | The engine and the game |
| `<game>.data`, `<game>.data.js` | The game's files (scripts, models, scenes, moods, shaders, fonts) and their loader |
| `kke-isolation.js` | Cross-origin isolation for hosts that can't set headers (see below) |
| `LICENSE.txt`, `THIRD_PARTY_LICENSES.txt` | Ours, and every third-party part linked in, Emscripten's runtime too |

The game's files are what its CMake copies into `bin/` (the same files a
desktop download has), minus other games. Paid art packs never go in: the
export refuses, as `package.sh` does for downloads.

## Putting it online

- **itch.io:** upload the zip as an HTML game and tick **"SharedArrayBuffer
  support"** in the embed options.
- **Our site, GitHub Pages, any static host:** copy the folder. Hosts that
  can't send headers get them from `kke-isolation.js`, which installs itself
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

A developer build reads `KKE_*` switches from the page's address, as the
desktop builds read them from the environment:
`index.html?KKE_MOOD=night&KKE_FIXED_DT=60`. `KKE_SHOTS=90:/shot.png` saves a
screenshot into the page's memory, where `Module.FS.readFile('/shot.png')` reads it back. Shipping builds
(`KKE_SHIPPING=ON`) ignore them, as they ignore the environment.

## How it works

- **Flags for everything** (`cmake/web.cmake`): every library is compiled
  with `-pthread` and `-fexceptions`, no shared libraries, and each game
  links with WebGL2, a growing memory and a pool of workers started with
  the page (`KKE_WEB_WORKER_POOL`, 4 x `KKE_WEB_CORES` + 8 = 24; the engine counts at most `KKE_WEB_CORES`, 4, cores in a browser).
- **The renderer:** a web build always starts on the GL tier as GLES 3.0
  (`gpuBackendFromEnvironment`), which is WebGL2. The Vulkan code is
  compiled in but never started (volk finds no driver), the same as a
  desktop run with `KKE_RENDERER=gles`.
- **The frame loop:** a browser draws only when the page gives control
  back, so `Window::pollEvents` waits for the next animation frame once a
  frame. Asyncify keeps `Application::run`'s loop and every local in it as
  they are: only the functions on the stack at that moment (`main`,
  `Application::run`, `Window::pollEvents`, `cmake/web_asyncify.json`) are
  rewritten, so the rest of the engine runs at full speed. The browser
  paces animation frames to the display, so that is the vsync.
- **Hardware target:** `web` (kke/HardwareTarget.h): 1024 shadow tiles, no
  fps cap.

## Online play

A web build joins games over WebSocket (`kke::net::WebSocketTransport`
on the browser's own WebSocket); every host on a PC and every
`kke_server` listens for it beside ENet, so browser and PC players share
a match (NETWORKING.md "Browser players"). Type the host's address as on
a PC, or a `ws://`/`wss://` URL; developer builds also take it from the
page address: `index.html?KKE_NET=join:ws://192.168.1.20:27960/`.

`tools/web_net_probe` checks it end to end: the engine's client
(WebSocket, encryption, NetClient) compiled to WebAssembly joins a
desktop `kke_server` in Chromium and walks a circle:

```sh
emcmake cmake --preset web && cmake --build build-web --target web_net_probe
build/bin/kke_server --port 27960 &                 # a desktop build
python3 tools/web_net_probe/run_probe.py build-web  # prints PROBE OK players=... id=...
```

## Not on the web (yet)

| What | Why | Plan |
|---|---|---|
| Hosting, LAN search, server lists, join codes | They are UDP (ENet, the directory, the relay) | Join codes: the relay speaking WebSocket too. Hosting stays on PCs and servers |
| Voice chat, Valkey and Postgres storage | Sockets | Voice over the WebSocket transport later; never (servers) |
| FEMFX (melting, deformable objects) | x86 AVX code | The SIMD port (P2, sse2neon/SIMDe also gives WebAssembly SIMD) |
| Terrain, ocean, particles, 2D | Not on the GL tier yet | R2 part 5c, then they come to the web as they are |
| Vulkan-only effects (SSGI, SSR, volumetric clouds, TAA, ray tracing) | WebGL2 has no compute shaders | A WebGPU back end later (R5); WebGL2 first as it runs everywhere now |
| Smaller downloads | starter_game is 48 MB zipped: the mannequin FBX (24 MB) and the CJK font (19 MB) are most of it | Cook the mannequin; fetch a script's font only when its language is picked |
| Sound before the first click | Browsers start audio only after the player touches the page; Chromium warns that miniaudio uses ScriptProcessorNode | miniaudio's AudioWorklet backend (`-sAUDIO_WORKLET`) |
| Saving to the player's disk | A browser keeps files in its own storage | IndexedDB through Emscripten's IDBFS (linked in, not wired to `kke::storage` yet) |
