---
id: platforms/browser-demos-that-stop-or-show-sky
title: A browser demo that shows only sky, or stops as it starts
area: platforms
kind: fix
status: queued
date: 2026-11-29
tasks: [158]
tags: [web, webgl, asyncify, sqlite, threads, gl tier, demos]
what: "Most of the engine's demos showed only sky in a browser, or stopped at start with 'invalid state', 'indirect call to null' or 'unreachable executed'."
why: "A module the GL tier leaves out draws nothing; a Vulkan-only helper, a thread past the web's pool or a call that waits on the main thread stops the page."
how: "Give each drawing module drawsOnGlTier() and RHI paths, keep SQLite off fsync, count cores with platform::usableCpuCount(), and start every demo page in a headless browser before it gets a Play button."
purpose: Any demo or game exported for the web.
settings: []
proof: []
---

## What it looked like, and why

| In the browser | Cause |
|---|---|
| Only the sky, log "GL tier: left out X, Y" | The module (and every module that needs it) has `drawsOnGlTier()` false |
| `Aborted(invalid state: 1)` | SQLite's `fsync` is an async call in Emscripten; under `ASYNCIFY_ONLY` no other function may sleep (`SQLITE_NO_SYNC`, <https://sqlite.org/compile.html>) |
| `indirect call to null` | A shared class made its Vulkan side (`FluidSurfaceRenderer`): there is no Vulkan on the GL tier |
| `unreachable executed` or `Aborted()` once loading is done | More threads than the page's pool: sized from `std::thread::hardware_concurrency()` |
| A page that shows an empty box on the website | The site's `Content-Security-Policy` blocked the page's own game frame |

## The fix

- Modules say whether they draw on GL, and draw through `app.gpu()`,
  `tierShader` and `Application::retire` ([the GL tier lesson](the-gl-tier-has-no-vulkan-device.md)).
- Work that is compute on Vulkan gets a plain stand-in (liquids as spheres,
  engine/src/FluidDots.h), and the GL frame calls `Module::prepass` too.
- Thread counts come from `platform::usableCpuCount()`.
- The test is the page a player opens, in Chromium and Firefox, not only the
  game's own files: `tools/website/check_demo_headers.py` checks the headers.
