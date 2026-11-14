---
id: platforms/web-download-saves-sound
title: A web game that starts fast, keeps its saves and plays sound
area: platforms
kind: technique
status: merged
date: 2026-11-02
tasks: [P5]
tags: [web, download size, saves, audio]
what: Download size, saves that survive and sound that plays in the browser.
why: Web players leave if it is slow or forgets them.
how: Measure what the player downloads, not the zip; see the body.
source: thread lesson file lessons/web-download-saves-sound.md
---

## The lesson as written by its thread

### 1. Download size: measure what the player downloads, not the zip
- The zip was 48 MB, but static hosts serve `.wasm` and `.data` uncompressed, so a player downloaded 90 MB before the game started.
- Gzip `.wasm` and `.data` at export, and unpack them in the page with `DecompressionStream('gzip')`. If the first two bytes are not `1f 8b`, the host already unpacked the file: use the bytes as they are.
- Hand the bytes to Emscripten with hooks, not by changing its loader:
  - `Module.getPreloadedPackage(name)` returns the unpacked `.data`.
  - `Module.instantiateWasm(imports, ready)` instantiates the unpacked `.wasm`. Pass `ready(instance, module)` the module too, because pthread workers get it from there.
- Big files the game can start without (CJK 19 MB, emoji 11 MB) go in a second blob. Fetch it after `onRuntimeInitialized`, write it with `FS.writeFile`, then bump a counter (`Module.kkeLateFiles`). The engine reads the counter with `EM_JS` on the main thread and retries what was missing.
- After loading fonts late in RmlUi, call `Rml::ReleaseFontResources()`. It drops the glyph caches and re-shapes text already on screen. `ReloadStyleSheet` fails for documents built from memory.
- Result: 23 MB before start (was 90 MB). The game runs in 2.5 s locally, and the fonts arrive 1.2 s later.

### 2. Saves: watch the file system, not a save folder
- Games write in several places: settings.json next to the game, save slots, SDL's pref path, the model cache. Mounting IDBFS on one folder misses most of them.
- Every 2 s, walk the MEMFS tree (`FS.readdir` / `FS.lstat`, about 1000 files, cheap). Store in IndexedDB every file that is new since start or has a changed mtime, and delete the ones that disappeared. Also sync on `visibilitychange` (hidden) and on `pagehide`.
- Restore in a `preRun` that is added after the data loader's: hold a run dependency until IndexedDB answers. The package's files are already written by then (a microtask), so a saved settings.json wins.
- Ignore files the page writes itself (the late fonts), or you store 30 MB of fonts per player.

### 3. Sound: keep engine code off the audio thread
- miniaudio 0.11 on the web uses ScriptProcessorNode. It is deprecated, runs on the main thread (a slow frame means a gap in the sound), and only unlocks on click or tap, so keyboard players heard nothing.
- miniaudio's own AudioWorklet path spins with `emscripten_sleep`, which needs the whole call stack under Asyncify.
- What works: a normal pthread mixes 32 ms ahead into a ring in wasm memory, using atomic read and write counters. A 15-line JS `AudioWorkletProcessor` gets `HEAPU8.buffer` (a SharedArrayBuffer) in `processorOptions` and copies 128 frames per call using `Atomics.load` and `Atomics.store`. It needs no extra link flags and no locks on the audio thread.
- Resume the AudioContext on `pointerdown`, `keydown`, `touchend` or `click`. While the browser isn't playing, keep mixing at real time and drop the output, so sounds don't pile up.
- One more thread in the pool: raise `PTHREAD_POOL_SIZE` by 1.

### 4. The bug only a browser showed
- `size_t cursor` in 16.16 fixed point overflows at 65536 samples on wasm32. Converting the double back saturates, so every sound longer than 1.4 s replayed the same block forever.
- Use `uint64_t` for any fixed-point position, never `size_t`.
- How it was found: capture the real output with a tap AudioWorklet (`port.postMessage` of every block, nothing lost), then autocorrelate. The period equaled the mixer's block size, and changing the block size changed the period.
- Don't sample a ring from the page's main thread to check audio: it falls behind and reads overwritten data, which looks like repetition too.

Tested in headless Chromium:
- The page starts from the gzipped files, the late fonts load (log "emoji loaded, 1 more world face").
- A file written in run 1 is back before main in run 2, and settings.json survives a reload.
- The ring flows with 0 gaps over 2 minutes.
- The captured output has no repeat and no clicks.
- The ScriptProcessorNode warning is gone.

From the thread lesson file lessons/web-download-saves-sound.md.
