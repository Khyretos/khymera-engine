# Manual how-to verification plan (not run yet)

Rule: each script follows the written steps literally (same menu names, same order, nothing from our own knowledge),
screenshots every step, compares with the manual's picture. A step that does not match or cannot be done is a failed
test, one plain line in `U-FAIL.md`, tagged `[manual text wrong]` or `[editor bug]`.

## Inventory (docs/manual, from the commit cf7424213)

| Page | Steps | What a script does |
|---|---|---|
| lesson-0-open-the-editor.md | 2 starts, 2 open, 6 table "Try it" rows, 2 play/stop | open the Projects page, click climb_race, double-click it, click Scene icon, Files, a thing in the game, Help > Manual, green Play then F2, Ctrl+Shift+P palette |
| lesson-1-first-game.md | 12 | File > Projects (Ctrl+Shift+O), New game, name `my_first`, Make, double-click, Assets icon, drag a character, gizmo drag red/blue, Ctrl+Z, Play, F2, Ctrl+S |
| lesson-2-kenney-game.md | 7 | read literally when its turn comes (2D Kenney game) |
| lesson-3-send-to-a-friend.md | 7 | read literally (export / send; the Export button is the part the crawl skips) |
| editor.md, projects.md, animation.md | no numbered steps | "Opening a project" and "Make a new project" in projects.md are how-tos; the rest is description, checked only for menu and view names that exist |
| make/*.md (~50 demo pages) | "how to make a game like it" sections | out of scope for now; list and pick later |
| docs/lessons/editor (29 lessons) | design notes, not click steps | only the ones that name a menu or button (16 files mention Help/menu/click) |

## Already found without clicking
- U-FAIL-0001 [manual text wrong]: every lesson shows **[picture N]**, and the text says the pictures are in
  `docs/manual/lessons-media/lessonN-N.png`. That folder does not exist, so there is nothing to compare with.
- lesson 1: "Click **New game** next to the search box" and "a new game must be built once before it opens"
  (will be tested: does double-click do nothing).

## Order
1. Basic crawl works (needs an editor build with ui_input; the current build-release lacks it).
2. Deliberate Play/Pause/Stop test.
3. Lessons 0, 1, 2, 3 in order, each in a fresh profile and the scratch repo (make_scratch.sh), mouse lock held.
4. projects.md how-tos.
