---
title: Tools for making games
description: Lua that reloads while you play, a cookbook of recipes, lessons for beginners, profiling, export and a command line.
weight: 70
---
**What works in 0.1.0**

- Lua scripting that reloads the moment you save, with errors that show the file and line and never stop the game.
- A cookbook of recipes you drop into a running game, and lessons that take a beginner from the first steps to a small 2D game.
- A starter template for your own game: one command makes it, one command runs it. The download comes with 21 example games and 23 demos to open and change.
- Profiling built in: frame timings per part of the engine, a live view with Tracy in development builds, and a sampler that names what a slow frame waited on.
- Export a game as one folder for Windows or Linux, as an Android app, or for the browser.
- A command line (`khy`) to build, run, test and export, which scripts and AI agents can drive too.

<div class="gallery">

{{< shot src="media/alpha/G324-322e12fe7-load.webp" video="media/alpha/G324-322e12fe7-load.mp4" caption="The loading screen with progress, the step it is on, and tips." >}}

{{< shot src="media/alpha/alpha-pkg-40992f280-sheet.webp" caption="The Windows install: the installer, the editor opening, and the starter game." >}}

</div>

**Try it:** `tools/new_game my_game`, then `./khy game my_game`, and edit `scripts/game.lua` while it runs. Read more on [Lua that reloads while you play](/features/scripting/), [A cookbook that can't go stale](/features/cookbook/), [Send your game to a friend](/features/export/) and in the manual's [getting started](/docs/tutorials/getting-started.html).

**Still rough**

- The browser export leaves out some graphics features.
- Some older demos still need a pass to use the newest sky, terrain and models.
