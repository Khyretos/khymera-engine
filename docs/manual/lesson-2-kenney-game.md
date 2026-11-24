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

## Steps 1 to 5: tile picture and tilemap [proven]

**[proven]** means a mouse-driven run followed these steps and took these pictures (driver-clicked, real graphics card,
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

## Steps 6 and on: the game [theory]

> [!WARNING]
> **[theory]** Nothing below was clicked. It is the plan and the editor cannot do it yet: the dungeon maker with rooms,
> enemies and coins (G5), the view switch top-down, isometric, side (G4) and the walls of the isometric view (G12) are being
> built. The mouse-test replay also found no **Make** button in the Wave Function Collapse view.

6. Make a dungeon (Procedural view > Wave Function Collapse, or the dungeon maker panel to come) and see it in the new tilemap. (G5)
7. Put the player, 2 enemies per room, 5 coins and the exit on the map. (G5)
8. Switch the game's view: top-down, isometric, side. (G4, G12)
9. Click **Play**. ++e++ at the exit wins.
