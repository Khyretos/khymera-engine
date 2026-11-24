# Figures: pictures and videos on the manual's pages

<!--
tools/docs_site/book.py puts these at the top of each named page, under "See it working", after the page's first
paragraph, so the pages themselves stay plain text that reads well on GitHub too.

  ## ../PAGE.md                    the page (relative to this file)
  - media/systems/x.jpg | caption  a picture or video in docs/manual/media/ (kept small: JPEG, H.264 yuv420p MP4)
  - showcase:physics/x.mp4 | ...   a video in the showcase folder on the PC (book.py --showcase DIR); a copy built
                                   without it says where the video lives instead

Pictures come from the Recent work tab of the task board (cloud and PC renders); each caption says what it proves.
-->

## ../MATERIALS.md
- media/systems/glass-before-hit-after.jpg | A 30 kg ball at 22 m/s: glass breaks where it is hit, not all at once (before, hit, after; task 220c).
- media/systems/glass-breaks.mp4 | Plain glass falls out of its frame after the hit (task 220c step 3).
- media/systems/wood-breaks.mp4 | Wood splinters along the grain.
- media/systems/steel-dents.mp4 | Steel dents instead of breaking.

## ../BREAKABLES.md
- media/systems/fracture-pillars.jpg | Fracture modes: two stone pillars with a thin waist; left without modes, right with.

## ../MOTION_MATCHING.md
- media/systems/motion-matching.mp4 | Motion matching for 17 seconds: the clip picks itself, and the feet slide tens of centimetres a second instead of hundreds (task 46d-d).
- media/systems/matching-tab.jpg | The clip viewer's Matching tab: cost bars and the closest frames on the left, the view from above on the right.

## ../LOD.md
- media/systems/hlod-atlas-bake.jpg | An HLOD bake with one texture atlas: 247,296 triangles become 37,090 (task 72f).

## ../MATERIAL_GRAPH.md
- media/systems/material-graph-in-game.jpg | A material made from nodes, on a surface in the running game (task 220b).
- media/systems/material-look-panel.jpg | The material graph's Show look panel.

## ../BIG_CROWDS.md
- media/systems/crowd-town.jpg | The crowd town with occlusion on; the frame time is printed top left (task PF7).

## ../PROCESS.md
- media/systems/process-good.jpg | A game process that can be finished from start to end: every step reachable (task 209f).

## ../TWO_D.md
- media/systems/isometric-map.jpg | An isometric map made in Tiled, loaded and drawn by the engine (task F19).

## ../NETWORKING.md
- media/systems/split-screen.jpg | Two players on one screen: each half has its own HUD (Chaos Buddies, game 225).

## ../SOUND_GRAPH.md
- media/systems/sound-graph.jpg | The Sound Graph: a sound made from nodes; the canvas zooms with the mouse wheel.

## ../PARTICLE_EFFECTS.md
- media/systems/effects.jpg | The Effects panel: a particle effect's curves, with a bar to make them taller.

## ../MOODS.md
- media/systems/lighting.jpg | The Lighting panel: sun, sky, fog and the look, live on the running game.

## ../ZONES.md
- media/systems/zones.jpg | The Zones panel: trigger areas in the level and what they do.

## ../PARTS.md
- media/systems/things.jpg | The Things panel: things made of parts, each part with its own values.

## ../WIRES.md
- media/systems/wires.jpg | The Wires panel: connect a button to a door without writing code.

## ../TERRAIN.md
- media/systems/terrain.jpg | The Terrain panel: sculpt and paint the ground while the game runs.

## ../CITY.md
- media/systems/city.jpg | The City panel: a town made from data.
- media/systems/city-plans.jpg | City plans: the same building with one wall removed (task 158-9b).

## ../VOXELS.md
- media/systems/voxels.jpg | The Voxels panel: dig and build in ground made of blocks or smooth voxels.

## ../TIMELINE.md
- media/systems/timeline.jpg | The Timeline panel: tracks and keys for a cutscene.

## ../WORLD_GENERATORS.md
- media/systems/world.jpg | The World panel: one command makes a world; its layers are listed here.

## ../PATH_TRACE.md
- media/systems/path-trace.jpg | The path-traced reference view: a samples bar and the Trace settings.

## ../LOCALIZATION.md
- media/systems/menu-hebrew-english.jpg | The same main menu in Hebrew (right to left) and English (task 102d).

## ../ASSISTANT.md
- media/howto/assistant.jpg | The assistant answers in the right side bar: it opened the Timeline panel and looked the question up in the manual.

## editor.md
- media/howto/editor-welcome.jpg | The editor around the running game: menus and Play at the top, the side bar left, the inspector right, Problems and Output at the bottom.
- media/editor/scene-inspector.jpg | The scene tree and the inspector: pick a thing, change its values while the game runs.
