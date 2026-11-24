# The lessons plan: make your first game

**[theory]** This is a plan, not a set of lessons. Nothing here has been clicked yet; every step becomes **[proven]** only after
a mouse-driven run followed it and its pictures were looked at (see [proof tags](../lessons/feel/proof-tags.md)).
Written 2026-11-24 from Kees's plan; the editor pieces it needs are listed at the end with who owns them.

The person these are for gets lost easily. So: one click or one line per step, plain words, a picture per step, no terminal,
and every line of code explained in a short sentence next to it. Every lesson starts from a **Blank** project, uses only the
editor, and ends as a **base kit** anyone can start from again (New project > the kit, or File > Import Starter Kit).

## Series 1: make your first game by coding (Lua)

| # | Lesson | Starts from | You make | Ends as | Deliberate error |
|---|---|---|---|---|---|
| 1 | The 3D base game | Blank | a plane, stairs built from boxes, the mannequin from the Universal animation library, a script that moves it | **3D base** kit | a misspelled function name: read the message in Problems, find the line, fix it |
| 2 | 2D top-down | Blank | Kenney tiles as a tile picture, a tilemap with walls (solid) and floor, the character, a movement script | **2D top-down** kit | a wall tile that is not marked solid: the character walks through; find the Solid box |
| 3 | 2D isometric | Blank | the same game on a diamond grid: a hidden top-down grid that collides, a picture drawn on top | **2D isometric** kit | a sprite put at the grid position instead of `twod.isoScreen`: it floats away from where it collides |
| 4 | 2D side-scroller | Blank | rooms side by side, gravity, a jump | **2D side-scroller** kit | gravity forgotten: the character floats; find where gravity is set |
| 5 | The dungeon game | the three kits | one game in three views (`twod.dungeon`): 5 coins, 2 enemies per room, sword, bow, jump on an enemy (side-scroller), exit with **E** | **Scribble Dungeon** | a coin counted twice: use Output to see the count |
| 6 | Send it to a friend | any finished game | an export folder with its pictures and sounds inside | a folder to send | the export refuses a paid pack: read why |

The "send to a friend" lesson ([lesson-3-send-to-a-friend.md](lesson-3-send-to-a-friend.md) today) stays last. Lessons 0 and 1
as written ([lesson-0](lesson-0-open-the-editor.md), [lesson-1](lesson-1-first-game.md)) become the first two pages of the
series: "look around" and "make a new project".

### Lesson 1 in steps (3D base)

1. **New project > Blank.** The editor opens with an empty scene: nothing in the Scene list but the sun and the camera. (Editor
   thread: Blank must load no 3D world, no character, no animation library.)
2. **Make a plane:** a box, made flat and wide (name it Floor). Explain: a *box* is the one shape; making it flat makes a floor.
3. **Stairs from boxes:** four boxes, each higher and further along. Explain: stairs are steps; each is a box a little higher.
4. **Drag in the mannequin** from the Assets view (the Universal animation library's character). Explain: the mannequin is
   the character; its animations make it walk.
5. **Make a script:** New script, called `walk.lua`, attached to the mannequin. Explain: a script is a text file the game
   reads; attached to the mannequin it belongs to it.
6. **Write the movement** line by line, each with its sentence (the calls come from `docs/SCRIPTING.md` and a cookbook recipe;
   the first run of this lesson checks that each exists, and any that does not is logged as a gap, never invented).
7. **Make the mistake on purpose** (a misspelled call). Press **Play**: the Problems tab shows the message with the file and the
   line. Click it, fix the spelling, save: the game updates while it runs.
8. **Save as base kit:** File > Export as starter kit (or the kit button), so the next lesson can start from it.

### Lessons 2 to 4 in steps (2D)

Each follows this order; the first three steps are built and clicked in the 2D panel today ([lesson 2](lesson-2-kenney-game.md)):

1. **New project > Blank.** 2. **Import** the Kenney Scribble files (Assets > Import). 3. **Tile picture:** pick the sheet, 64 pixels.
4. **New tilemap** (or **Make dungeon** with the view set to top-down, isometric or side-scroller). 5. **Paint** tiles; mark which
are **Solid**. 6. **Add the character** (a Kenney character picture as a sprite). 7. **Movement script**, line by line explained.
8. **Side-scroller only:** gravity and a jump (what each number does). 9. **Deliberate error**, read it, fix it. 10. **Save as base kit.**

## Series 2: the same games with the node editor [plan only]

The node editor (the Graph view) draws logic as boxes and generates the Lua. The same six lessons are repeated with nodes:
each lesson shows the nodes, then the Lua they generate beside them, so a learner sees both. Only the outline is decided:
lesson order and kits are the same as Series 1, a lesson ends when the generated Lua matches Series 1's, and the deliberate
error is a wire joined to the wrong box. Nothing about it is built yet.

## Kenney's art ships with the engine

Kenney Scribble is CC0 (public domain), so the engine may carry it. What that takes: a folder under the repository that git does
not ignore (today `assets/sprites/` is ignored and a project's `assets/` too), each pack's `License.txt` beside its files, a row in
[DEPENDENCIES.md](../DEPENDENCIES.md) (done: "Kenney Scribble packs"), a credit line in the game's README and in the About
page, and `python3 tools/ci/check_credits.py` and `check_licences.py` green. The base kits carry the pieces they use.

## What the editor must give (and who builds it)

| Need | Status | Owner |
|---|---|---|
| New project > Blank / 3D base / 2D base, File > Import Starter Kit (no 3D loads in Blank) | being built | editor thread (G16) |
| Build button; no terminal to open a new project (G9) | being built | editor thread |
| Add a box and make it a floor and steps from the menus, without Lua | to check | editor thread / me |
| Assign a script to an object from the editor | to check | editor thread |
| A Lua template and Code tab editing that reloads while playing | exists (Code tab, live reload) | |
| Which Lua calls move a character (3D and 2D) | to check against docs/SCRIPTING.md | me |
| 2D panel: Tile picture, New tilemap, Dungeon with three views, isometric collision grid | built, being re-photographed | me (this branch) |
| An AI pointer that shows where to click (G7) | being built | editor thread |
