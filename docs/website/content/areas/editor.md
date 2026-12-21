---
title: The editor
description: One window with everything built in. Change the game while it runs, write Lua with completion, animate and paint the land.
weight: 40
---
**What works in 0.1.0**

- Open a project by playing it: the scene tree, your files, and every value of what you pick, changed while the game runs.
- A code editor for Lua with completion, hover help and a list of problems as you type, and a node graph for those who prefer blocks.
- Animation tools: an animation studio, state machines, a timeline and a motion recorder.
- Levels saved as scene files, a modelling mode for blocking out a level (box, extrude, snap), splines and paths, and colliders you can see.
- A terrain brush that raises, lowers, flattens and cuts holes, a world map of streamed cells, lighting, materials and shaders.
- Project history with or without Git, and one window to export a game.
- An optional AI assistant that uses a model of your choice, local or online.
- Works with a mouse and keyboard, or with a controller.

<div class="gallery">

{{< shot src="media/alpha/G934-cbeb2c006-step5-extrude-snap.webp" caption="Modelling mode for blocking out a level: box, extrude, snap." >}}

{{< shot src="media/alpha/G899-45d549a92-street-before-after-restart.webp" caption="Level content lives in scene files and is still there after a restart." >}}

{{< shot src="media/alpha/G265-451b063b5-build-bar.webp" caption="The sandbox build bar, with big buttons for touch screens." >}}

</div>

**Try it:** start the editor from the download and open any demo project. Read more on the [editor page](/editor/) and in the manual's [editor guide](/docs/EDITOR.html).

**Still rough**

- The editor is heading toward feature complete, but some level content is still made in scripts rather than placed in the editor.
- Exporting for the web, macOS, iOS and consoles from the editor's window is not there yet.
