---
id: lighting/overview-of-a-dark-level-gets-its-own-mood
title: A dark level seen from above gets its own mood
area: lighting
kind: fix
status: merged
date: 2026-11-15
tasks: [162, 162c, 162d, 193, 165b]
tags: [mood, ambient, dungeon, overview, camera, torches]
what: The world builder's dungeon, watched from above while it filled, was a black screen; walking in, only the player showed, lit from behind.
why: Ambient light is the sky's colour times ambientStrength, so a black sky gives no ambient at any strength; torches 2 m up never reach wall tops 4 m up; and the entrance torch hung behind the player.
how: Ceilings hidden while the camera is up (shown when you walk in); a second mood (wfc_dungeon_above) with a dim blue sky and a cold high light while the camera is up, the dark torchlit mood (wfc_dungeon) once you walk in; the entrance torch on a side wall one cell ahead of the spawn.
purpose: Any dark level that is also shown from above (a map view, a build mode, a level reveal, an editor fly-over).
settings:
  - name: wfc_dungeon_above sun
    default: "azimuth 135, elevation 58, colour #fff0d8, intensity 2.6 (task 193; was a cold 1.6 at 72)"
    range: mood file
    does: Daylight that shows the layout from above, with shadows beside the walls for depth.
  - name: wfc_dungeon_above ambientStrength
    default: "0.38 (sky #4f7fb8 / #a9c2db)"
    range: 0 to 1
    does: Fill for the floors between the walls; useless with a black sky.
  - name: wfc_dungeon sky
    default: "zenith #080b12, horizon #0c1018, ambientStrength 0.3"
    range: mood file
    does: Just enough fill that walls far from a torch are a shape, not nothing.
  - name: entrance torch
    default: "one cell ahead of the spawn, on a side wall, intensity 12"
    range: Lua (wfc_world.lua)
    does: You start in its light, facing the way in.
proof: [demos/wfc_demo/moods/wfc_dungeon_above.yaml, demos/worlds_demo/moods/worlds_dungeon_above.yaml, demos/wfc_demo/moods/wfc_dungeon.yaml, demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

Task 162's world builder fills a dungeon while the camera watches from
above. Headless screenshots (lavapipe) showed a black frame for the whole
fill and a red figure in the dark when the walk began; the town, under
clear_day, looked fine.

## The fix

1. Raising `ambientStrength` from 0.12 to 1.0 changed nothing: the mood's sky
   was `#000000`, and the ambient is the sky's colour times the strength.
2. A mood for the view from above (`wfc_dungeon_above`): a dim blue sky and
   a high cold light, so walls, rooms and corridors read. The script switches
   to the dark `wfc_dungeon` when you walk in and back when you look from
   above again.
3. The dark mood got a sky that is almost black but not quite, so walls away
   from a torch are a shape.
4. The entrance torch moved from the dead end's back wall (behind you) to a
   side wall one cell ahead, a bit brighter (12): you start in its light.

5. (Task 162c, on the PC with POLYGON_Dungeon) still near black from above:
   the dungeon's ceiling pieces covered everything. They are spawned hidden
   (`models.visible(inst, false)`) and only shown when you walk in; the
   bounce light is baked after that, with the ceilings holding it in.

6. (Task 162d) still black on the PC: the real cause was the camera's draw
   distance. It draws 100 m by default; with POLYGON_Dungeon's tiles the
   overview camera sat further from the dungeon than that, so all of it was
   cut away. The cloud's 4 m stand-in blocks kept it just inside. See
   `camera/overview-sets-its-draw-distance`.

## How to check it

`KHY_OPTION_FILL=2 KHY_SHOTS=110:above.png,400:walk.png
KHY_QUIT_AT_FRAME=405 ./wfc_demo`: from above the layout reads while it
fills; walking, the corridor ahead is lit by the torch beside you.

## Lesson

A black sky means no ambient light, whatever the strength says. A level that
is shown both from above and from inside needs two looks: one that shows the
layout, one for the mood, switched with the camera.

## Soucouyant result (2026-11-15)

Merged at 87603da2, but on soucouyant the dungeon overview is still near
black: the fix is not enough yet, so this lesson stays open.

## Soucouyant result (2026-11-15)

162c (hidden ceilings until you walk in) merged at 679a709d, but the dungeon from above is still being worked on in 162d, so this lesson stays open.

## Soucouyant result (2026-11-15)

Merged with 162d (PC batch 17, HEAD 3e7b40c5, 3002 pass): the dungeon now shows from above. Solved.

## Task 193 (2026-11-15): a real sun from above

Kees on the PC: the top view of the dungeon generator had "no lighting making
it look terrible", though the building blocks showed the generation was good.
The dim blue sky and cold 1.6 light of 162 read as unlit. Now the view from
above is daylight: a blue sky, a warm sun at 58 degrees (intensity 2.6) that
throws shadows beside the walls, ambient 0.38. The worlds demo's dungeon scene
does the same (worlds_dungeon_above while the overview camera is up,
`ctx.moods(above, inside)`; "night" once you walk in). Waiting for Kees's look.
