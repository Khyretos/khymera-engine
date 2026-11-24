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

## The plan, one click per step

> [!WARNING]
> **[theory]** The mouse-test replay (2026-11-24) says steps 3 and 4 do **not** work as written: in the Wave Function
> Collapse view no control is called **Make**, and no tab is called **2D** (it only shows for a game that has a
> tilemap). Step 2 (Assets > Import) opens. The rest was not tried. These steps are a plan, not instructions.

1. Make a game called `scribble_dungeon` (Lesson 1).
2. **Assets > Import**: pick the dungeon tile sheet and the character PNGs. (gap G2)
3. **Procedural** view > **Wave Function Collapse**: make a dungeon. Click **Make**.
4. **2D** tab: fix tiles with the paint tool. (gap G1)
5. Put the player, 2 enemies per room, 5 coins and the exit on the map. (gap G5)
6. Switch the game's view: top-down, isometric, side. (gap G4)
7. Click **Play**. ++e++ at the exit wins.
