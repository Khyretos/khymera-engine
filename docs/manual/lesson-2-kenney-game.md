# Lesson 2: one game, three views, with Kenney's free art

The goal: **one dungeon game shown three ways**: from above, isometric and from the side. In every view you
collect 5 coins, there are 2 enemies in each room, and you can win by reaching the exit and pressing ++e++.
You fight three ways: sword, bow, and (in the side view) jumping on an enemy.

The art is **Kenney Scribble** (CC0, free for any use). Kenney asks for no credit but we give it:
see `licences` in the game's credits.

> [!WARNING]
> **[theory]** Status: plan, not finished. The editor can't do every step of this by mouse yet. The steps that are
> missing are in [the gaps list](../lessons/EDITOR-GAPS.md) (G1 to G12). This page will get its pictures and its
> final steps when the mouse-driven run is done. Nothing below is claimed to work until a picture shows it.

The design (what each view does, which engine piece it uses, where it hits a limit) is in
`games/scribble_dungeon/docs/DESIGN.md`. It was written from the engine's docs; nothing in it has been run.

## The art

Where it is: `assets/sprites/kenney_scribble/` (dungeons, platformer, platformer-expansion, planes). Each pack has a
`License.txt` (CC0). Your game copies the pieces it uses into its own `assets/` folder together with the licence
file, so a friend you send the game to gets it too.

## Steps 1 to 3: tile picture [proven], steps 4 to 6: tilemap and dungeon [theory]

**[proven]** (steps 1 to 3) means a mouse-driven run followed these steps and took these pictures (driver-clicked, real graphics card,
2026-11-24, `tools/editor/lessons_shots.py 2d`). The run opened Starter Game, so your game must be built (see
[Lesson 1](lesson-1-first-game.md) and gap G9).

1. Press ++ctrl+shift+p++, type `2D`, press ++enter++. The **2D** tab opens at the bottom. (The **View** menu has no 2D
   entry yet: gap G15.)

![The View menu: no 2D entry](lessons-media/lesson2d-02-view-menu.jpg)
![The command box with 2D typed](lessons-media/lesson2d-03-palette-2d.jpg)

2. The tab says **No tilemap yet** and shows **Tile picture**. Click the **Picture** box.

![The Tile picture section](lessons-media/lesson2d-05-2d-tools.jpg)

3. Click the tile sheet in the list (your game's pictures from its `assets` folder).

![The list of the game's pictures](lessons-media/lesson2d-06-picture-list.jpg)

4. The editor says how it cuts the sheet: *896 x 704 pixels: 14 tiles across and 11 down, 154 tiles in all*, and shows
   it with the grid. Leave **Tile size** at 64 and click **Add tile picture**.

![The sheet picked and cut into tiles](lessons-media/lesson2d-07-picture-picked.jpg)
![The tile picture added](lessons-media/lesson2d-08-picture-added.jpg)

5. Scroll down to **New tilemap** and click **Make tilemap**. A map of 32 by 24 tiles appears with the tiles to paint
   with. Click **Save** to keep it in the project (it is written to `twod_project.json`). **Undo** takes the map away.

![A new tilemap, ready to paint](lessons-media/lesson2d-10-tilemap-made.jpg)
![After Save](lessons-media/lesson2d-11-saved.jpg)

## Step 6: make a dungeon [theory]

The run clicked this, but its picture does not yet show a dungeon you can see: the game view still shows the 3D scene, so it stays [theory] until it is fixed (R8 check).

6. Open the section **Tile pictures, tilemaps and dungeons** at the bottom of the 2D tab and scroll to **Dungeon**. Leave
   the numbers (seed, 10 rooms, 2 enemies per room, 5 coins) and click **Make dungeon**. The editor says *Made dungeon:
   10 rooms, 18 enemies, 5 coins. You start at 26, 3 and the exit is at 7, 30.* The dungeon is drawn over the game, walls
   solid. The same seed always gives the same dungeon; **New seed** gives another. **Undo** takes it away, **Save** keeps it.

![The Dungeon section and its answer](lessons-media/lesson2d-12-dungeon-made.jpg)

## Steps 7 and on: the game [theory]

> [!WARNING]
> **[theory]** Nothing below was clicked. It is the plan: the view switch top-down, isometric, side (G4) and the walls of
> the isometric view (G12) are being built, and the game's rules (coins, enemies, sword, bow, exit) are Lua still to be typed.

7. Put the player, the enemies, the coins and the exit on the map from what `twod.dungeon` gives.
8. Switch the game's view: top-down, isometric, side. (G4, G12)
9. Click **Play**. ++e++ at the exit wins.
