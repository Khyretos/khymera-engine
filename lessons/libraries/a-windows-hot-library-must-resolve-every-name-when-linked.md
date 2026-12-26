---
id: libraries/a-windows-hot-library-must-resolve-every-name-when-linked
title: "A Windows hot library must find every name it calls when it is linked, not when it loads"
area: libraries
kind: technique
status: queued
date: 2026-12-19
tasks: [G876]
tags: [hot-reload, windows, linking, mingw, kreative-destruction]
what: "KD's gameplay library linked on Linux and failed on Windows (MinGW, 19 Dec) with 186 undefined names: Lua's API, spdlog's and fmt's __imp_ names, and starter::PlayerModule's. The Windows list the game exported held only the engine's khy:: names."
why: "A Linux .so may leave names open and finds them in the game when it loads. A PE DLL has to name, at link time, the file each name comes from, so every library the hot code calls must either be exported by the game (and be on the import library's list) or be a DLL of its own."
how: "tools/hot/host_exports.py lists khy::, Lua's API (Lua is compiled as C++: _Z12lua_setfield...) and, for games that link khy_player, the player module's names (khy_host_player.def; a module says PLAYER). spdlog is a DLL in this build, so a module links its import library. Never link a static copy of Lua or the player module into the library: the game would hold two."
proof: [tools/hot/host_exports.py, CMakeLists.txt, docs/HOT_RELOAD.md]
source: "Windows PC G876 interim on 5f6dd2289 (19 Dec): bin/hot/libkd_gameplay.dll, 186 undefined references"
related: [libraries/a-game-module-built-twice-gets-names-of-its-own]
---

## How to check it

On a Windows PC (MSYS2 MinGW), configure Debug with `-DKHY_HOT_RELOAD=ON` and build the target `kd_gameplay`. The link has
no undefined references, and the build log prints `host_exports: N names in .../khy_host_player.def (... engine, ... Lua,
... from .../libkhy_player.a)`.
