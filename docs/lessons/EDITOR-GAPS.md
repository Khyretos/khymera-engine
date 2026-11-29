# Editor gaps found while writing the beginner lessons

Tags (docs/lessons/feel/proof-tags.md): [theory] = read in the docs or source, not clicked; [proven] = clicked by a mouse-driven run, pictures in docs/manual/lessons-media/. Each entry is one step a beginner needs and the editor can't do yet. Format: the exact step, what should
happen, what happens. Found by reading `docs/EDITOR.md`, `docs/manual/editor.md` and the editor source on
2026-11-24; each is to be **re-confirmed by hand with the mouse** when the screenshot run is done (marked
`read, not clicked yet`). Lessons 0 to 3: `docs/manual/lesson-0-*.md` ... `lesson-3-*.md`.

## G1. No "new tilemap" in the 2D panel [theory] (read, not clicked yet)

- **Step:** Scene view > bottom tab **2D**, in a brand new game made with Projects > New game.
- **Expected:** a **New tilemap** button: pick a size, pick a Kenney sheet as the atlas, start painting.
- **Actual:** the 2D panel only lists tilemaps that Lua scripts made with `twod.tilemap` / `twod.tiled`
  (docs/EDITOR.md "The 2D panel"). A new game has none, so the panel is empty and a beginner cannot start.

## G2. No "use this picture as an atlas" [theory] (read, not clicked yet)

- **Step:** Assets view > **Import** with a Kenney PNG sheet (e.g. `assets/sprites/kenney_scribble/kenney_scribble-dungeons/Tilesheet`).
- **Expected:** the import window offers "this is a tile sheet: tile size ___" and it then shows as a palette.
- **Actual:** Import accepts models, textures and sounds only and copies them to `assets/textures/`. The tile size and
  atlas are set in Lua.

## G3. Export has no "Include the game's assets" checkbox [theory] (read, not clicked yet)

- **Step:** File > **Export Game**.
- **Expected:** a checkbox **Include assets** (default on for free/CC0 art, refused for paid art) and the licence
  files copied beside it.
- **Actual:** on this branch the window has Game, Version, Into, For, Build it first. (The build thread's commit 9e5d0a08e,
  "Export window 'include art and sounds'", adds this box on another branch: re-check G3 once that is merged.)
  Before it: The art that goes in is decided by
  `tools/packaging/export_game.py` (docs/EDITOR.md "Export"). No checkbox. Lesson 3 describes what happens today.

## G4. No view switch for one game in top-down, isometric and side view [theory] (read, not clicked yet)

- **Step:** try to turn one dungeon into the three views from the editor.
- **Expected:** a "View" setting on the game.
- **Actual:** the view is whatever the game's Lua draws. Needs scripts.

## G5. The procedural dungeon generator has no "enemies per room" or "coins" settings [theory] (read, not clicked yet)

- **Step:** Procedural view > Wave Function Collapse: ask for 2 enemies per room and 5 coins.
- **Expected:** two number boxes.
- **Actual:** WFC makes tiles; things placed in rooms come from a script.

## G6. Controls (sword, bow, jump) are not editable in the editor [theory] (read, not clicked yet)

- **Step:** give the player a sword, a bow and "jump on an enemy kills it".
- **Expected:** tick boxes on a character.
- **Actual:** Lua only (`docs/skills/lua-scripting`).

## G7. The AI assistant can't point at a part of the editor [theory] (read, not clicked yet)

Kees, 2026-11-24: he wants to open the editor, talk to the AI in the assistant window, and have the AI do the work
**and show him the part he is looking for**.

- **Step:** View > AI Assistant (Ctrl+Alt+I), type "where do I make a new game?".
- **Expected:** the answer names the place and the editor lights it up: a glowing frame and an arrow on the button
  or panel, with a short label ("Click here"), until he clicks or says "ok". It also works for "do it for me": the
  assistant moves a visible pointer, clicks, and says each step in plain words.
- **Actual:** per docs/ASSISTANT.md the assistant can open panels, pick things in the scene and run Lua, and it
  answers in text. No tool draws a highlight or pointer over the editor's own UI, and it can't name a button by what
  it says. (grep of docs/ASSISTANT.md and docs/AGENT_TOOLS.md for highlight, point, spotlight: nothing.)
- **Needed:** an assistant tool `ui.point{target, label}` (find a control by its visible name or id, draw the
  highlight, clear on click), plus a "Show me" button in the chat. Needs C++ in the editor (khy/EditorUi.h helpers),
  so it is its own task, not part of the lessons.

## G8. The editor is not written for a first-time user [theory] (read, not clicked yet)

Kees: "think that I am an average person ... otherwise I get lost immediately."

- **Step:** open the editor on Projects for the first time.
- **Expected:** a first-run guide: one plain sentence, one big button ("Make my first game"), and the assistant
  offering "Ask me anything" in the corner.
- **Actual:** the Projects page lists every demo and game with a search box, and the shell shows the activity bar,
  side bar, inspector and bottom tabs at once.

## Confirmed by clicking (2026-11-24, driver-clicked, real GPU; pictures in docs/manual/lessons-media/)

Run with `tools/editor/lessons_shots.py` (uses the editor UI harness in tools/editor/uitest, build with ui_items).

## G9. A project must be built with a terminal command before the editor can open or export it [proven]

- **Step:** Projects page > click **Starter Game** > **Open in editor**; or File > **Export Game**; or New game > `my_first` > **Make**.
- **Expected:** the editor builds it (a Build button with progress), then opens it.
- **Actual:** **Open in editor** stays grey with the yellow line "Not built yet: ./khy build starter_game"
  (lesson0-02, lesson0-03). After **Make** the line says "Made games/my_first. Build it next: ./khy build my_first"
  (lesson1-04). **Export Game** opens a window that says "No project is built yet: build one (./khy build <name>),
  then export it." A beginner with no terminal is stuck at all three. Lessons 1 and 3 stop here.
- **Proof:** [../manual/lessons-media/lesson0-03-open-in-editor.jpg](../manual/lessons-media/lesson0-03-open-in-editor.jpg), [lesson1-04-game-made.jpg](../manual/lessons-media/lesson1-04-game-made.jpg). The Export Game text was read from the editor window in the first run (no picture kept): **[theory]** until re-run.

## G10. The Assets view has nothing to drag until a game with assets is open [proven]

- **Step:** click the cube icon (Assets) with the showcase running (lesson0-05).
- **Expected:** pictures of models to drag into the scene (docs/EDITOR.md "Import, and the asset browser's pictures").
- **Actual:** the left bar says "No game folder ... Open a game with scripts (File > Projects)"; the Asset tab says
  "No model picked". Fine once a game is open, but a first-time user reads it as broken.
- **Proof:** [../manual/lessons-media/lesson0-05-left-assets.jpg](../manual/lessons-media/lesson0-05-left-assets.jpg).

## G11. Windows opened by the first click are not named for a person [proven]

- **Step:** New game box: the name field has the placeholder `my_game` and a tooltip "Name"; the harness found no
  control called "Name" or a text kind it knew, so the click had to be at the field's place on screen.
- **Expected:** the field is a named control a person (and a test) can find: "Name".
- **Actual:** it has no label. G11 matters for the AI pointer (G7), which finds controls by name.
- **Proof:** [../manual/lessons-media/lesson1-03-name-typed.jpg](../manual/lessons-media/lesson1-03-name-typed.jpg).

## G12. Isometric 2D maps draw but do not collide [theory] (read, not clicked yet)

- **Step:** build the isometric view of Scribble Dungeon with a player that walks and stops at walls.
- **Expected:** walls stop the player in the isometric view like in the top-down one.
- **Actual:** docs/TWO_D.md "Isometric layers are only drawn: they do not collide (the grid is not turned)". A game
  would have to keep a second, top-down grid for collision and draw the isometric one. Not editable in the editor.

## G13. Projects is not in the File menu (read in source, replay confirmed) [proven] [build 44: SOLVED, the File menu has Projects (source and menu)]

- **Step:** File menu, look for Projects (docs/EDITOR.md says "File: Projects, Ctrl+Shift+O").
- **Expected:** File > Projects opens the Projects page.
- **Actual:** the File menu holds Save, Export Game, Settings and Close editor
  (engine/src/modules/EditorShellUi.cpp, "File" menu). Projects is only a command: Ctrl+Shift+O, or Ctrl+P and
  type Projects. The mouse-test replay found no control called "Projects" (MANUAL_REPLAY.md, lesson 1 step 1).
  A beginner reading "File > Projects" is lost. Needed: add the menu entry, or rename the doc.

## G14. The Export window has no Version, For or Include assets in some builds [theory]

- **Step:** File > Export Game on the mouse-test build.
- **Actual (their replay):** no Version, no For, no Include assets, no Export, no Show it. On the scratch repo of my own
  run the window says "No project is built yet". Both say the same thing: until a project is built the window stays
  empty (G9). Re-check when the Build button lands.

## G15. The View menu has no 2D entry [proven] [build 44: SOLVED, View > Panels > 2D (source; the Panels entry seen in the menu picture)]

- **Step:** View menu, look for 2D. **Actual:** the menu lists Show Files, Show Scene Tree, Show Search, Show Systems,
  Show Problems, Show Output, Show Lua Console, Toggle Module Panels and the layout items; the 2D panel opens only from the
  command box (Ctrl+Shift+P, type 2D). **Expected:** a 2D entry (the editor thread registers panels as View commands).
  **Proof:** [../manual/lessons-media/lesson2d-02-view-menu.jpg](../manual/lessons-media/lesson2d-02-view-menu.jpg).

## G1 and G2: built [proven]

The 2D panel starts from nothing now: **Tile picture** (cuts a picture under assets/ into tiles) and **New tilemap**
(docs/TWO_D.md "Project tilemaps"). A driver run clicked them (pictures lesson2d-05 to lesson2d-11 in
docs/manual/lessons-media/, 7 unit tests in tests/test_two_d_project.cpp). Still missing for a beginner: a way to bring a
new sheet into the project's assets without a file manager (Assets > Import takes models, textures and sounds, which
should include a tile sheet: it copies PNGs to assets/textures/, not assets/sprites/).

## G16. The editor cannot start a project blank: New game copies the 3D starter [proven]

- **Step:** Projects > New game > make, then open it (and every lesson run opened Starter Game).
- **Expected:** a blank project; 3D and 2D kits are opt-in.
- **Actual (what loads, from the pictures):** the scene tree lists the mannequin `UAL1_Standard.fbx #1` (the Universal animation
  library character), 25 physics bodies (floor, stairs, fence, crates), a sun and a second light, the mood "playful" and a
  "Starter game" help card over the game view; the program is the 3D starter host with its Player module. A 2D game on it
  is drawn over that 3D world; the dungeon's opaque paper background hides the 3D world in the game view only, the scene list still shows it.
  **Proof:** [../manual/lessons-media/lesson2d-12-dungeon-top-down.jpg](../manual/lessons-media/lesson2d-12-dungeon-top-down.jpg).
- **Owner:** the editor thread (New project > Blank / 3D base / 2D base, File > Import Starter Kit).

## G17. The 2D layer was drawn behind the editor's panels [proven, fixed]

- **Step:** make a dungeon with the 2D tab open. **Actual (before):** the 2D layer is drawn for the whole window, centred on the window's
  middle, so with the panels open only a strip of it showed, off-centre. **Fixed:** the editor tells the 2D layer where its scene view is
  (`ScriptTwoD::setViewRect`) and the layer centres and scales itself there; unit test `TheEditorsSceneViewIsWhereTheCameraLooks`.

## G18. No Lua character controller in 3D [theory]

- **Step:** a Lua script that walks the mannequin up stairs, jumps, and turns: the Lesson 1 movement script.
- **Expected:** a character controller call (a capsule that cannot tip over, steps up stairs, a grounded flag, jump).
- **Actual:** `khy::Locomotion` and the Player module (walk, vault, climb) are C++ only (docs/tutorials/01-walk-around.md). In Lua there
  are named actions (`input.*`), physics bodies (`physics.sphere`, `setVelocity`, `raycast`) and models (`models.move`, `models.play`), so
  the lesson steers an invisible ball and puts the mannequin on it (docs/manual/lessons-plan.md "Lesson 1: the movement script"). A ball
  rolls and cannot be told "stay upright", so stairs and slopes feel wrong. 2D does have one: `twod.body`.
- **Owner:** the engine owner (a `character.*` Lua binding over `Locomotion`). Not built here.

## G19. twod.remove and body numbers: a body's id can be the same number as a sprite's [proven by a picture, workaround in the kit]

- **Step:** in the 2D base kit, beat the red bean: `twod.remove(enemy)` then `twod.remove(enemyBody)`.
- **Expected:** the enemy and its body go.
- **Actual:** the docs say `twod.remove` removes "a sprite, map, light, body, joint or occluder", but the code removes sprites, maps, lights,
  occluders, rigid bodies and joints, never a `twod.body`. A body's number comes from the 2D world's own counter and a sprite's from
  another, so body 2 and sprite 2 are both "2": `twod.remove(body)` removed the green hero's sprite instead (the picture after an arrow hit
  showed the hero and the enemy gone, the bow left hanging). **Workaround in the kit:** remove the enemy sprite and park its body far away.
  **Needed:** one id space for bodies and sprites, or `twod.remove` told which kind (engine owner).

## Re-check, 2026-11-25 (editor thread, on base-6e0320dc; cloud build, pictures in the editor thread's folder)

- **Closed in the base:** G3/G14 (Export has "Include assets"), G4 and G5 (2D tab > Dungeon: View Top-down / Isometric /
  Side-scroller, Enemies per room, Coins), G9 (the launcher builds a game that is not built), G11 (New project's field is
  labelled Name), G13 (File > Projects), G15 (View > Panels > 2D), G16 (Blank / 3D base / 2D kits).
- **2D beginner walk-through, fixed** (2D base and 2D top-down kits, clicked with the mouse in the cloud): a 2D project
  runs no Jolt and no 3D character (the "Rigid bodies (Jolt)" tab is gone), shows no Mood or Lights in the scene tree
  (kits' mood "none"), the scene view's hint says where the level is edited instead of "fly the camera" and sits at the
  bottom right so the game's credits line shows, the 2D tab picks the project's only tile picture by itself, the tile
  palette is big enough to tell tiles by their picture, and the dungeon kit's start card says the exact steps (it logged
  "No font face defined" before). Clicked: Add tile picture, then Make dungeon: the game starts in the dungeon.
- **Still open:** G6 (weapons and jump as editor settings), G8 (a first-run guide), G12, G18, G19 (engine owner).

## G20: the node editor can not make the 2D games (found 2026-11-25, series 2 draft)

## G20: the node editor can make the 3D walk, but not the 2D games [partly solved 2026-11-25]

- **Solved (nodes bundle f574743c8, docs/NODES.md):** the event **Every frame**; **Key is held down**, **Key was just pressed**, **Walk direction (W A S D)**; **A new empty list**, **Add to a list**, **Item of a list**, **How many in a list** and **For each**; **Make a box**, **Make a ball**; the model, animation and camera nodes. [lesson-n1-3d-base-nodes.md](../manual/lesson-n1-3d-base-nodes.md) builds the 3D base from them, and `tools/lessons/check_node_lessons.py` runs that graph in a real Blank project.
- **Solved by nodes bundle 2:** **Action is held / was just pressed / Stick**, **Show text on screen**, the 2D nodes (**2D background colour**, **Load a sprite sheet**, **Show a sprite**, **Make a 2D body**, **Run with a body**, **Jump with a body**, **2D camera looks at**...), and the Node Graph inspector edits variables and block pins.
- **Still missing for the 2D dungeon games** (series 1 lessons 2 to 4, [plan](../manual/lessons-series2-nodes.md)): a node for the dungeon itself (`twod.dungeon`: its rooms, start, exit, coins and enemies as lists, and the tilemap it made); a 2D body that does not fall (**Make a 2D body** "falls and slides along the tiles": no gravity setting), so top-down (and isometric) can not be wired in 2D; nodes for tile pictures and the view modes. The side-scroller (lesson 4) is the closest: body, run, jump and ground nodes exist.
- **Needed:** those nodes (node thread).

## G21: no way to run a game at another window size in `tools/check_game` (found 2026-11-25)

- **Wanted:** check that a HUD label stays on its door at 1920x1080, 2560x1440 and a tall phone shape.
- **Actual:** `check_game` runs the game at 1280x720 whatever the Xvfb size (`KHY_XVFB_SIZE` now sets the virtual screen, but the game's
  window stays 1280x720), and the engine has no `--window WxH` option for a Lua-only game. The kits place the label in pixels from
  `twod.pixelsPerUnit`, which is right for any window size *if* the drawing also uses fixed pixels per unit; not checked. **Needed:**
  a window-size option on the starter program (engine owner) and one more argument on `check_game`.

## G22: nodes for boxes and models [solved 2026-11-25]

- **Solved:** **Make a box**, **Make a ball**, **Load a model**, **Show a model**, **Play animation**, **Where is the model**, **Move a model**, **Camera looks from / follows / back to the player** (docs/NODES.md). The floor, the five steps and the mannequin of Lesson 1 are made by them in series 2 lesson 1, proven in a real run.
- **Left:** a flat *plane* node (a box is used), tile and 2D pieces (see G20), and the node **Make a box** has no *name*, so a later chain can not find the box again except by remembering it.

## G23: a saved graph joins the running game [solved 2026-11-25, editor side not clicked]

- **Solved:** a graph saved as `graphs/<name>.graph.json` in the project is compiled and run with the scripts (`ScriptModule::scanGraphs`, docs/NODES.md); a graph file's `owner` names the model that owns it. Proven by running it in a Blank project (check_node_lessons.py).
- **Left (editor, [theory]):** whether the Node Graph tab's **Save** offers `graphs/` for a new graph, and whether an edited graph reloads in the running game; both are checked in the first click-through.

## G24: the `play.*` nodes need the sandbox's world, which a Blank project does not have [solved 2026-11-25, nodes bundle 3]

- **Was:** `play.say(...)` in a Blank project stopped with `attempt to index a nil value (global 'play')`: `bindPlayBlocks` was only called by `games/sandbox`.
- **Now:** every game has a basic play world (`ScriptPlay.cpp`): the score nodes work, **Say** shows a line of text on the screen, **Play sound** plays the sound. There are no people or props in it, so **Bring out** gives back nothing and the people nodes (**Knock over**, **Shove**...) have nothing to act on.
- **Solved (task 234, "say so on the node"):** the person and door nodes (Knock over, Shove, Stand up, Swing, Is down, Look at, Look away, Open, Close, Is open) now end their one-line help with "Needs people." or "Needs doors." Hiding them per game is still open.

## G25: a model moved by nodes has no body: no steps, no jump [steps and walls solved 2026-11-25, jump left]

- **Solved:** **Walk a model on the ground** stands the model on the floor, stops it at walls and lifts it up steps up to half a metre. Series 2 lesson 1: in a real Blank run the mannequin walks up all five steps (pictures in the lesson).
- **Left:** no node jumps a 3D model or gives it gravity you can steer beyond that; a ledge higher than half a metre can not be climbed.

## G26: no node removes, moves or recolours a ball or box after it is made [remove, find and push solved 2026-11-25, recolour left]

- **Solved:** **Remove a box or ball**, **Where is the box or ball**, **Set box or ball speed**. Series 2 lesson 2: touched coins vanish (the test counts five removals; the real run shows three of five gone).
- **Solved (task 234, U4b):** **Colour a box or ball** (`physics.setColor`), **Resize a box** (`physics.setSize`, the shape physics sees changes too), **Put a box or ball at**, **Give a box or ball a name** and **Box or ball named** (a later chain finds the box again), and **Make a flat floor** (a plane: its top at the height given). A ball can be recoloured but not resized.
- **G25 jump:** a **walker** (**Make a walker**, **Walk a walker** with its Jump choice) jumps and falls with real gravity; a 3D *model* moved by **Walk a model on the ground** still does not jump.

## G27: the Export Game window does not list games made with New project [found 2026-11-25, read from the code] [build 42: STILL THERE, seen with the mouse: 31 demos and games listed, the new project is not; the list code only reads the engine folder's demos and games] [build 43: SOLVED, seen with the mouse: the open project is picked and first in the list] [build 44: SOLVED, mouse run: the open project is listed first and already picked]

- **Repro (code):** `listProjects` in `engine/src/modules/EditorExportUi.cpp` keeps a project only when `!p.library && !p.target.empty() && p.scripts.empty()`. `ProjectList.cpp` gives a project that names a host (every Blank, 3D base and 2D kit project) `p.scripts = <project>/scripts`, so it is dropped.
- **Expected:** File > Export Game lists the project you are in, and exports its host program with the project's own scripts and files.
- **Needed:** list Lua-only projects; export them as the host plus the project (bake/export owner). Lesson 6 describes the window as if it did.

## G28: the export leaves out a 2D kit's art and dungeon [found 2026-11-25, read from the code] [build 42: no longer happens: an export from a source build holds assets/kenney and twod_project.json] [build 43: SOLVED in the download: twod_project.json and assets/kenney/tilesheet.png are in the export]

- **Repro (code):** `overlay_project_files` in `tools/packaging/export_game.py` copies only the project's *folders*, and not `assets`, `docs`, `src`, `animation`, `tools`, `build`, `tests`. A 2D kit keeps its tile sheet in `assets/kenney/` and its dungeon in the file `twod_project.json`: neither is copied. A free (CC0) picture in `assets/` is also left out although it could go in.
- **Needed:** copy the project's own `assets/` when its art is free (a licence check, like the paid-art check) and the project's data files such as `twod_project.json`; start the exported program on the project's scripts (bake/export owner).

## G29: the exported starter program crashed in a headless run [found 2026-11-25, not tried on a real screen] [build 42: did not happen: the exported game started, showed its menu and played in a virtual display] [build 43: SOLVED: the exported game runs in a virtual display]

- **Repro:** `python3 tools/packaging/export_game.py --game starter_game --build build-lessons --platform host --out <dir>`, then run `<dir>/this-pc/starter_game/starter_game` in a virtual display (`tools/runner/xdisplay.py` Xvfb, lavapipe) with `KHY_SKIP_INTRO=1 KHY_MAIN_MENU=0 KHY_FIXED_DT=60 KHY_QUIT_AT_FRAME=160`.
- **Actual:** exit code -11 (segfault) right after the log line `Player: first person: eyes at bone 'Head' of the mannequin`. The same game from the build folder (`tools/check_game starter_game`) runs clean.
- **Needed:** try it on a real screen; if it also stops there, find the crash (bake/export owner).

## G30 to G33: what the 2D nodes lack for a side game from nodes [found 2026-11-25, series 2 lesson 3]

- **G30, the dungeon:** no node gives `twod.dungeon` (start, exit, coins, enemies, the map's name and wall tile), so the bean's start, the coins and the red bean are typed places taken from a fixture's numbers. (A tile map node is announced.)
- **G31, bodies that stay put:** **Make a 2D body** takes `pos`, `size`, `solid` only; `twod.body` also takes `gravity` and `static`. A platform or floor made of bodies falls. **Needed:** `Stays put` and `Gravity` choices on the node (also needed for a top-down 2D game, whose body must not fall).
- **G32, smooth pictures:** **Load a sprite sheet** has no `smooth` choice, so hand-drawn art is drawn with the plain (jagged) filter. **Needed:** a `Smooth` choice (default on for art that is not pixel art).
- **G33, a picture that follows a body:** **Show a sprite** has no `body` choice (`twod.sprite{body = ...}`), so a **Move a sprite** is needed every frame.

## G34 to G36: what the nodes lacked for an isometric game [solved 2026-11-25, series 2 lesson 4]

- **G34, walls on the flat grid [solved, nodes-14]:** a bean that walks on the dungeon's flat grid is a **Make a 2D body** with **Gravity** 0, moved with **Move a body**; the engine stops it at the dungeon's walls and slides it along them. Proven over the real dungeon (a path-search tape through all five coins and to the door: the bean never crosses a wall). **Tile of a map** with **Map of a dungeon** / **Wall tile of a dungeon** also answer "is this cell a wall" when a graph needs to know.
- **G35, the diamond [solved, nodes-12]:** **Isometric screen place** (across = column + row, up = (row - column) / 2 - Lift). The lesson types the Lift (18, half the dungeon's height); a node that gives the Lift of a dungeon would remove it.
- **G36, turning a picture [solved, nodes-14]:** **Turn a sprite** turns by degrees (it took radians while labelled degrees in nodes-12: fixed). **G38 [solved, nodes-17]:** **Isometric angle of a direction** gives the angle a ground direction has on the diamond (0 right, 90 up); node lesson 4 turns a sword and an arrow with it.

## G39: a new Blank project does not open `main.lua` for you [found 2026-11-25, first real click-through of lesson 1; SOLVED: on build 41 the Code view opens main.lua by itself, seen in a picture]

- **Repro:** launcher > New project > Blank > Make and open > the `</>` Code view.
- **Expected:** a first-time user lands in the file they are told to write in (`scripts/main.lua`), or at least the `scripts` folder is open in the Files list.
- **Actual:** the Code view says "No file open"; the Files list shows `scripts` as a closed folder, so `main.lua` is not even visible. Typing goes nowhere and Play shows an empty grey sky; the Scripts console line `[main.lua] An empty game. Open scripts/main.lua to start.` is the only hint. (Picture: scratchpad out_L1 `lessonL1-04-code-view.png`.)
- **Needed (editor thread):** open `scripts/main.lua` by itself in a Blank project (or expand `scripts`).

## G40 to G45: what a beginner can not see or change about a cube [found 2026-11-25, lesson 0c]

Written from the code (`engine/src/modules/ScriptModule.cpp` physics.box, `engine/include/khy/RigidWorld.h` BodyDesc, `engine/src/backends/jolt/JoltWorld.cpp` layers, `engine/src/modules/EditorInspector.cpp` Body rows, `SceneFile.h`, `Prefab.h`, `docs/LEVEL.md`); none of it clicked.

- **G40, View source:** the Inspector of a script-made body (`Item::Kind::Body`) has no "Made by" row (a model has one: script and line from `spawnedBy`) and no button to open the script in the Code view. **Needed:** "Made by" for bodies (the script is in `Body.source`; the line needs recording) and a **View source** button on any selected object.
- **G41, the body's description:** the Inspector shows only Moves (static/kinematic/dynamic), Centre, Half size, Velocity, Spin, Mass, all read-only ("Editing its shape and mass comes with the physics tools"). **Needed:** shape kind, density or mass, friction, bounce, material and layer, editable.
- **G42, shapes from Lua:** `physics.*` has `box`, `sphere` and `ground`; `physics.box` takes `yaw` only (no pitch or roll). `RigidWorld::Shape` already has Capsule, ConvexHull, Mesh, HeightField and Compound. **Needed:** `physics.hull{points}` or `physics.wedge{size}`, `physics.capsule`, and a full rotation field. Today a ramp can only be made by tilting a static plane in the editor.
- **G43, collision layers and masks:** Jolt's object layers are fixed in `JoltWorld.cpp` (static, moving, cloth, cloth collider, query, debris, query debris) with a hard-coded pair table; `BodyDesc` has only the flags `clothOnly` and `debris`; Lua's `group` is multiplayer visibility. **Needed:** a user layer and a "collides with" mask in `BodyDesc`, `layer=` and `collidesWith=` in `physics.*`, the same in scene, prefab and level data, a layer picker in the Inspector and a layer matrix in the project settings.
- **G44, a file for a shape:** scene objects name pack models (`collision` mesh, box or none; no mass, motion, friction or layer), prefabs have only parts (light, effect, sound, model, socket, origin, prefab), level brushes have shape/pos/size/yaw/material. **Needed:** a shape file (or those fields on a scene object) and a "save as" from the Scene list.
- **G45, wedges collide as boxes:** Level panel wedges, cylinders and stairs collide as the box that holds them (`docs/LEVEL.md` "Not yet"), so a ramp built there can not be rolled down. **Needed:** exact collision (a convex hull) for wedges at least.

## G46: the dungeon map nodes fail at run time [found 2026-11-25, nodes-14 to nodes-18; SOLVED in nodes-19, commit dd3f8920f: lesson 4 uses the real nodes]

- **Repro:** a Blank project with an isometric dungeon made, and a graph using **Map of a dungeon**, **Wall tile of a dungeon** or **Floor tile of a dungeon** (series 2 lesson 4's arrow did): `tools/check_game` prints `khy_nodes:178: attempt to call a nil value (global 'dungeon')` every frame.
- **Cause:** `node.dungeonMap`, `node.dungeonWallTile` and `node.dungeonFloorTile` in `engine/src/GameNodes.cpp` are defined (about line 204) before `local function dungeon(name)` (about line 250), so `dungeon` is a nil global inside them.
- **Fix:** move them below the helper, or forward-declare `local dungeon`. Until then lesson 4 types map 1 and wall tile 7 (`Tile of a map` with `1`, `Is the same` with `7`).

## G48: a shape added with + Add is the same flat grey as everything else [found 2026-11-25, mouse run of lesson 0b, build 40; SOLVED, checked on build 41 with pictures: new shapes have their own colours and shadows, a Sun appears, Play frames the scene]

- **Repro:** Blank project > + Add > Plane > + Add > Cube > Play (F5).
- **Expected:** the cube can be seen on the floor.
- **Actual:** floor and cube are drawn in exactly the same flat grey with no shading in the game (a Blank project's mood is "none"), so a cube on the plane is invisible: the Play pictures show one even grey floor and no cube, while the physics reports it at y 0. In the editor only the cyan selection wireframe shows it.
- **Needed (editor thread):** a new shape gets its own colour or a lit default material, or a Blank project gets a light so faces differ. For now lesson 0b gives each shape a **Tint**.

## G49: replacing all the text in the Code view hides the code page and the side panels [found 2026-11-25, build 40, test driver, two runs; STILL THERE on build 41 (Ctrl+A, Delete); still on build 42] [build 43: not rechecked] [build 44: SOLVED, mouse run: Ctrl+A then Delete leaves an empty page, Ctrl+Z restores, typing over the selection works; Problems empty]

- **Repro:** Blank project > Code view > click in main.lua's text > Ctrl+A > Delete (also Backspace, also typing over the selection).
- **Expected:** the file is empty (or holds the new text) and the editor stays as it was.
- **Actual:** the Files panel, the main.lua page and the Assistant disappear; the game view fills the middle; the status bar still says main.lua, "not saved"; the file on disk keeps its old text (506 bytes). Typing one letter without a selection leaves the view in place. Not tried by a person at a keyboard.
- **Why it matters:** Lesson 1 step 6 says exactly "Ctrl+A, then Delete".

## G50: + Add > Sphere gets a Box collider [found 2026-11-25, build 40; still there on builds 41 and 42] [solved: build 61 gives a new sphere a Sphere collider, test pictures 2026-11-26]

- **Repro:** + Add > Sphere; Inspector > Collider > Shape says **Box**.
- **Expected:** a sphere's collider is a **Sphere** (a ball rolls and bounces as a ball); the same likely for Capsule.
- **Actual:** Box. (`EditorAddUi.cpp` sets `p.collider.on` and leaves the shape at its default.)
- **Needed:** set the collider shape from the shape's kind.

## G51: Vulkan validation errors in the editor on a new Blank project [found 2026-11-25, build 40; STILL THERE on build 41, and the count grows while playing and editing: 10 by the end of lesson 1; still on build 42] [build 43: SOLVED as far as seen: no errors or warnings in Problems after adding things and typing a script]

- **Repro:** open a new Blank project, use the Code view; the toast says "2 new errors. Click to see them in Problems".
- **Actual (from the editor's Problems, module VulkanDevice, twice):** `vkDestroyImageView(): can't be called on VkImageView ... that is currently in use by VkDescriptorSet ... which is in use by VkCommandBuffer ...` (VUID-vkDestroyImageView-imageView-01026). A zero-errors rule is broken, and a beginner sees a red count at once.
- **Needed:** destroy the image view only after the frames that use it have finished.

## G52: a packaged build has no engine/api/lua files, so the Code view cannot know the engine's functions [found 2026-11-25, build 41; build 42's folder has no physics.lua either]

- **Repro:** run the Code view of an editor whose repository folder has no `engine/api/lua` (build 41's folder has no `physics.lua`; the test's stand-in repository had none in the first run).
- **Actual:** the Problems tab fills with about 34 yellow "Undefined global `physics`/`Vec`/`models`/`hook`" warnings on lesson 1's correct code, which bury the one real error. With `engine/api/lua` present (second run) they are gone, and the typo is named: "physics.setVelocty is not an engine function; did you mean physics.setVelocity?".
- **Cause:** `EditorCodeUi.cpp` adds the Lua library only from `<repo>/engine/api/lua`.
- **Needed:** ship those files with the packaged editor and point the language server at them.

## G53: lesson 1's code gets two "Cannot assign `integer|nil` to parameter `integer`" warnings [found 2026-11-25, build 41]

- **Repro:** type lesson 1's four blocks; Problems tab, with the engine's API files present.
- **Actual:** two yellow warnings on the mannequin lines (the clip handles); the game runs without a problem.
- **Needed:** the API files' types allow what the engine accepts, or the lesson's code is changed with the engine thread.

## G54: after Play and F2 the Scripts (Lua) panel lies over the Problems table [seen 2026-11-25, builds 41 and 42, 1920x1080 test window] [build 44: the mouse-test replay saw it cover the whole Problems tab with the Files side bar open] [build 45: SOLVED, mouse run with the Files side bar open: after F2 Scripts (Lua) is docked again (Output says 'docked again'), the Problems tab is clear and a click on its row jumps to the line] [build 44, reproduced by mouse: the panel covers the whole tab when the Files list is open; one click on the </> icon (folds the Files list) uncovers the tab, and a click on the row then jumps to the line]

- **Where:** the Code view, after Play (F5) and back with F2. Before the first Play the bottom area is one dock with tabs Scripts (Lua) | Problems | Output; afterwards Scripts (Lua) is a window of its own.
- **Actual:** with Problems shown it lies over the right part of the table (about x 432 to 1463, y 748 to 1056): the rest of the Message column and Source, Module, Where and Times are hidden, and a click in the middle of a row hits the Scripts panel. The table shows faintly through it. Docked or floating is judged from pictures (own title bar, resize grip), not from the docking code. Picture: proof-lessons/g54-scripts-over-problems.png in the inbox.
- **Needed:** the two panels share the bottom area without overlapping.

## G55: no way to make an added thing the player without code [found 2026-11-25, writing lesson 0d, build 41] [build 45: SOLVED, mouse run: Add component > Player control makes the cube walk with W A S D and jump with Space]

- **Actual:** the Inspector's **Kind** list is Prop, Weapon, Tool, Interactable, Pickup; the Node Graph has key nodes and **Set box or ball speed**, but no node that takes a thing added with **+ Add**.
- **Needed:** a "player controls this" component or a node that gives the body of an added thing.

## G56: no camera that follows a thing without code [found 2026-11-25, lesson 0d] [build 45: SOLVED, mouse run: Add component > Follow camera follows the cube]

- **Actual:** **+** > **Camera** places a fixed camera (a "view" point); following needs `camera.hold` every frame in a script.
- **Needed:** a follow setting on the Camera (which thing, how far, how high).

## G57: a script can not push a prefab copy: physics.setVelocity refuses the body prefab.body gives [found 2026-11-25, lesson 0d, build 41, headless] [build 43: SOLVED (de1d5bec0): the Script component pushes its cube; tools/lessons/check_cube_player.py passes on build 43]

- **Repro:** a prefab with a Rigid body and a script `prefab.behaviour("cube", { update = function(copy) physics.setVelocity(prefab.body(copy), Vec(1, 0, 0)) end })`; run the game.
- **Expected:** the documented use: `prefab.body` says "The body physics.velocity, physics.impulse and the rest take", and **Add component > Script** makes exactly this kind of script.
- **Actual:** every frame `physics: 8388609 is not a body spawned by a script`.
- **Build 42:** the source of the check is unchanged.
- **Cause:** `ScriptModule.cpp`'s `owned` check (used by `physics.setVelocity` and `physics.impulse`) looks only in `m_bodies`, the bodies made by `physics.box` and friends; prefab bodies are kept apart (`ScriptPrefabBodies.cpp`).
- **Needed:** let `owned` accept the body of a prefab copy. Until then lesson 0d makes its player cube with `physics.box`.

## G58: the downloaded (packaged) editor can not export [found 2026-11-25, build 42] [build 43: SOLVED: the download exports by itself]

- **Repro:** run the packaged editor with the engine's source folder named by `KHY_REPO` (it has no `tools/packaging` of its own, so without it the window says the source folder was not found) > File > Export Game > any listed game > Export.
- **Actual:** `1 target stopped`. By command: with Build it first, `Error: not a CMake build directory (missing CMakeCache.txt)`; without, `... has no bin/ folder: build the game first`.
- **Needed:** export from a packaged build's own layout (games/, runtime/, no CMake tree), with the packaging tools shipped in it.

## G59: an exported New project game is titled "Starter Game" [found 2026-11-25, build 42, headless] [build 43: STILL THERE: the exported game's window is titled Starter Game] [build 44: SOLVED: the exported game's window and title menu show the project's name (friend_dungeon)]

- **Actual:** the exported 2D project's title menu says **Starter Game**, "Your game starts here" (the host program's title), not the project's name.
- **Needed:** the project's name (or a title in its game.json) on the menu and the window.

## G60: the dungeon kits' "No dungeon yet" note shows behind the exported game's title menu [found 2026-11-25, headless; the kits' own script] [build 43: SOLVED in the lessons kits (commit of 2026-11-25, in the next lessons bundle); build 43's own kits still have the old note] [build 44: still behind the title menu, its kits are older than the fix]

- **Actual:** the kit script opens the note at load and closes it on the first game frame; the title menu holds the game, so a friend reads editor instructions behind the menu although a dungeon exists.
- **Owner:** lessons kits (`kits/2d_*/scripts/dungeon_game.lua`): open the note only once a game frame has found no dungeon.

## G61: Export Game opens taller than a 1920x1080 screen shows [found 2026-11-25, build 42] [build 43: STILL THERE: Export is below the window's edge when it opens] [build 44: SOLVED, mouse run: Export stays at the bottom as the window opens]

- **Actual:** Options and the Export button are below the window's bottom edge; a beginner sees only Game and Build for.
- **Needed:** Export always visible (a footer), or the target list folded.

## G62: Include assets fails when the engine has no art packs folder [found 2026-11-25, by command] [build 43: SOLVED: Include assets with no art packs exports; README says the folder holds no paid art]

- **Actual:** `--assets: the packs folder <engine>/assets/synty does not exist`, also for a game that uses no pack art.
- **Needed:** with no packs, export the game's own files and say that nothing was cooked.


## G63: a key pressed and let go within one frame is not seen [found 2026-11-25, build 43; headless run and source]

- **Step:** lesson 0d, Play, tap **Space** so briefly that the press and the release arrive in the same frame (a test tool's single "key" action does this; a very quick tap during a slow frame could).
- **Actual:** nothing happens: `input.pressed("jump")` never turns true (headless: the cube at rest stays at 0.48; the same key held for one frame jumps to 1.65). `InputDevices.cpp` keeps only whether a key is down when the frame reads it; the live link's `ui_input {"key": ...}` (`LiveLinkModule.cpp`) sends down and up in one frame.
- **Needed:** remember "went down this frame" until the actions have been read, for keys, mouse and pad buttons. Until then a test presses, waits and lets go (`keydown`, `wait`, `keyup`).

## G64: no way without code to count pickups, hide a picked-up thing or show a message [found 2026-11-25, source; lesson 0e]

- **Step:** lesson 0e: five coins with **Trigger area** and **Kind** = **Pickup**, a goal, a counter and "You win!".
- **Actual:** **Pickup** is only a label (`prefab.role`); a trigger area only calls a script; the Inspector has nothing that happens when something enters it, and there is no on-screen counter without `ui.open`.
- **Needed:** components such as a "Collectable" (counts and disappears), a "Goal" (win when all are collected) and a counter that shows without code.

## G65: the Export Game window is see-through [found 2026-11-25, builds 43 and 44, mouse run pictures] [fixed after build 46: the window is solid; picture over a 2D game]

- **Actual:** the panels behind the Export window (the 2D tile pictures) show through its lower half, behind the target list and options; greyed entries become hard to read.
- **Needed:** a solid window background.

## G66: a project can not be saved as a starter kit [found 2026-11-25, source]

- **Step:** lessons 2 and 5 said **File > Export as starter kit**.
- **Actual:** no such entry: the File menu has Open Another Project, Projects, Import Starter Kit, Save, Export Game, Analyze Project, Editor Settings, Close Editor.
- **Needed:** "save this project as a starter kit", or nothing: the lessons now say to keep the project.

## G67: Player control says the arrow keys walk, only W A S D do [found 2026-11-25, build 45, headless check] [mouse run on build 45: Right and Up moved the cube 0.00] [solved in build 48, commit f283d28ac; headless on build 48: 45 frames of Right moved the cube 2.96; proven in the editor 2026-11-25, build 50 mouse run: Left and Down move the cube, picture looked at]

- **Actual:** the component's help ("The player walks it with WASD or the arrow keys") and docs/EDITOR.md; a new Blank project with the component: 45 frames of **Right** moved the cube 0.00; **D** walks it. The "move" action binds W, A, S, D and the left stick (`InputModule.cpp` defineCharacterActions).
- **Needed:** bind the arrow keys to "move" too, or change the help.

## G68: the editor can not make a new, empty script file [found 2026-11-25, source] [solved in build 48, commit f29cdb79d: New script; proven 2026-11-25: lesson 2 mouse run, picture looked at]

- **Step:** lessons 2 to 5 said "Code view, New script, call it dungeon_game.lua".
- **Actual:** no such button in the Code view or the Files list (the right-click menu offers Copy Path and Open). A script file appears only through **Add component > Script**, or in the computer's own file manager.
- **Needed:** "New script" in the Files list. The lessons now start from the kit and empty its script.

## G69: Import cannot put pictures where a script expects them [found 2026-11-25, source] [solved in build 48, commit c839adbcf: found by bare name in assets/textures; proven by the lesson 2 mouse run on build 48; headless, the lessons' typed scripts run on build 48; lesson 4 imports Kenney's own sheet (brick = tile 61) instead of the kit's two-brick tiles.png, a pixel copy of his tile_brick.png and tile_stone.png]

- **Step:** lessons 2 to 5 from a Blank project: **Assets > Import** the Kenney pictures, then the lesson's script loads `kenney/green_character.png`.
- **Actual:** Import copies a picture to `assets/textures/<name>` (no folder to pick); `twod.atlas` looks in the script folders, the project folder and `assets/`, so `kenney/...` is not found.
- **Needed:** a folder choice in the Import window. The lessons now start from the kit, which brings the pictures.

## G70: the Components count leaves out Player control and Follow camera [found 2026-11-25, build 45, mouse run picture] [solved in build 48, commit c839adbcf; proven 2026-11-25, build 50 mouse run: the heading says 4 components with Player control and Follow camera]

- **Actual:** a cube with Rigid body, Collider, Player control and Follow camera says "Components 2" (`EditorAddUi.cpp` counts body, collider, trigger, breakable and script only).
- **Needed:** count the two new ones.

## G71: Play from the Code view hides the game's on-screen words [found 2026-11-25, build 46, mouse run and diagnosis] [solved in build 48, commit 5b1c40397; proven 2026-11-25: lesson 2 mouse run, Play from the Code view shows the words]

- **Step:** lesson 2: type in the Code view, press **Play**.
- **Actual:** the game fills the window but the script's `ui.open` page (the coin counter line, Kenney's credit) is missing. From the **Scene** view the same game shows them (build 46 and 45).
- **Needed:** Play shows the game's UI from whatever view it was pressed in. The lessons now say to click the Scene view first.

## G72: a red Vulkan error on opening a 2D kit project [found 2026-11-25, build 46] [solved in build 48, commit 9179f0ec7; proven 2026-11-25: mouse run, New project > 2D top-down dungeon, 0 errors and 0 warnings after opening and with the 2D tab open, picture looked at]

- **Actual:** the Problems count shows 1 error right after New project > 2D top-down dungeon opens: `vkDestroyPipeline(): can't be called on VkPipeline ... that is currently in use by VkCommandBuffer`. Build 45 shows none in the same steps.
- **Needed:** destroy the pipeline after its command buffers finish (build 46's scene-target resize change is the suspect, not checked).

## G73: a node graph can not be given a name [found 2026-11-25, source] [solved in build 49; proven 2026-11-25: n1 mouse run, Name box, saved as graphs/walk.graph.json, pictures looked at]

- **Step:** the node lessons: "Press Ctrl+S, name the graph walk".
- **Actual:** no name is asked and there is no rename: a new graph is called "New graph" and saves as `graphs/new_graph.graph.json` (a second one `new_graph-2`).
- **Needed:** a name field for the graph. The lessons now say what the file is called.

## G74: searching "Remember" in the Node Graph offers Remembered first [found 2026-11-25, build 47, mouse run] [solved in build 49; proven 2026-11-25: mouse run, Remember listed first, picture looked at]

- **Actual:** Space, type `Remember`: the list is **Remembered** (highlighted), then **Remember**; Enter adds the wrong node.
- **Needed:** an exact title match first.

## G75: Load a model's file box covers its own Model pin [found 2026-11-25, build 47, mouse run] [solved in build 49; proven 2026-11-25: mouse run, the File box ends before the Model pin and the wire was drawn from it, picture looked at]

- **Actual:** the default file name in the **File** box is wider than the node and lies over the **Model** output pin; a press on the pin opens the **File (text)** box instead of pulling a wire. (`layoutNode` sizes a node by typed values only; a default is drawn wider.)
- **Needed:** size the node (or clip the box) by what is shown. The lessons drag the wire from the other end.

## G76: node graphs show Lua warnings "accessing undefined variable 'node'" [found 2026-11-25, build 47, mouse run picture] [solved in build 49; proven 2026-11-25: mouse run, graph panel says No problems on the finished graph]

- **Actual:** the graph panel lists L113 warnings on node steps (12 warnings on the finished walk graph) although the engine's own `node.*` helpers are what the graph calls.
- **Needed:** the checker knows `node`; zero warnings on a correct graph.

## G77: a camera that a script holds every frame barely moves [proven 2026-11-25: source read, headless run, mouse-run pictures] [solved in build 49, commit b91d87087; headless on build 49: lesson 1 as typed (no blend = 0) keeps the camera 0 across, 3 up, 5.07 back while walking; n1 walk pictures looked at; proven 2026-11-25: n1 mouse run on build 49, camera behind the mannequin in every Play picture]

- **Step:** node lesson n1 (**Camera follows**) and n2 (**Camera looks from**) in Play; lesson 1 as typed until now (`camera.hold` in a Tick hook).
- **Expected:** the camera stays behind and above the player.
- **Actual:** it trails far behind. In n1's click-through on build 47 the mannequin walked out of the picture. Headless, build 47, a shot 100 m away asked
  for again every frame at 60 frames a second: the camera had covered 19 m after 1 s and 86 m after 10 s; with `{ blend = 0 }` it was there at once.
  Cause (`engine/src/CameraDirector.cpp`): `CameraDirector::hold` calls `begin`, which restarts the half-second blend on every call, so each frame
  only the first sliver of the ease happens (about 0.33 % a frame at 60 fps, less at higher frame rates, so it also depends on the frame rate).
- **Needed:** `hold` called while already holding only changes the target (blend restarts only when taking over from another shot), or the
  **Camera follows** / **Camera looks from** nodes hold with `blend = 0`. Lesson 1 and 0d use `{ blend = 0 }`.

## G78: the 2D tab's picture list is made once per project [theory: source read, 2026-11-25, build 48] [fixed in build 50 (editor -11: the 2D picture list refreshes): not seen yet]

- **Step:** open the **2D** tab, then import a picture, then look for it in **Tile picture > Picture**.
- **Actual (read in `EditorTwoDTools.cpp`):** `scan` runs only when the project folder differs from the last one scanned, so a picture imported
  after the tab was first drawn is not listed until the project is opened again.
- **Needed:** rescan after an import (`m_projectFilesSerial`). Lessons 2, 3 and 5 import before they open the tab.

## G79: "Show text on screen" is white with no shadow or box [found 2026-11-25, build 48, headless pictures] [solved in build 50 (a dark edge and a Colour pin on Show text on screen); proven 2026-11-25: n3 mouse run on build 50, Coins and credit readable, picture looked at]

- **Actual:** node lesson n4's `Coins: 3` (`node.hudText`, `GameNodes.cpp`: `color: white`, 26 px, nothing behind it) is nearly invisible over the
  cream dungeon floor.
- **Needed:** a dark outline, shadow or box behind the line (or a colour pin), so it reads on any background.

## G83: the graph picker still says "New graph" after the graph is named and saved [proven 2026-11-25, build 49, mouse-run picture] [solved in build 51, commit 4012a3dce; proven 2026-11-25: mouse run, the picker says walk after Name and Ctrl+S, picture looked at]

- **Step:** node lesson n1: Name `walk`, Enter, build, **Ctrl+S**.
- **Actual:** the Inspector's heading says **walk** and the status line says it saved `graphs/walk.graph.json`, but the picker at the top left of the
  Node Graph tab still shows **New graph**.
- **Needed:** the picker shows the graph's name (or its file).

## G88 (provisional): hiding the side bar and the inspector does not make the node canvas wider [proven 2026-11-25, build 50, mouse-run picture] [solved: seen in build 54, mouse-run picture, 2026-11-25]

- **Step:** node lessons n2 to n4, **Make room** for a big graph: click **Side bar**, **Bottom panel** and **Inspector** at the top right.
- **Actual:** the canvas gets taller (the bottom panel goes), but the **Project** panel keeps the left column and the **Assistant** panel the right
  one, so the canvas stays as wide as before.
- **Needed:** one way to give the canvas the whole window, or the side bar and inspector buttons freeing their column.

## G89 (provisional): a project's own sound file did not play [found 2026-11-25, headless kit check, fixed on the lessons branch] [solved in batch 54]

- **Step:** any kit or lesson: `audio.play("assets/sounds/...ogg")` with the file in the project.
- **Actual:** "not found in the game's folder": `audio.play`, `audio.sound` and `music.*` looked only in the program's runtime folder (and mod packs).
- **Fixed:** they find files as models are found (pack, the game's folder, scripts, runtime), `ScriptBindings.cpp`; `tools/lessons/check_kit_sounds.py`
  runs all six kits with their sounds. In the build after batch 52.

## G90 (provisional): the Sound component is silent in a new project [theory: source read, 2026-11-25] [fixed in batch 55 (31ea8a675); not yet seen in the editor]

- **Step:** lesson 0b or 0e: **Add component > Sound** on a cube.
- **Actual (read in `ScriptPrefabs.cpp` / `EditorAddUi.cpp`):** it plays only an event of a sound library (default `fire.torch`); a new project has no
  library, so nothing is heard, and there is no way to pick an imported file. The lessons use one line of `audio.play` instead.
- **Needed:** let the part name a sound file of the project (and a picker).

## G95: below 50% zoom the Node Graph hides pin names and value boxes, with no hint [proven 2026-11-25, build 51, mouse-run picture; same code in batch 54]
- **Step:** lessons n2 and n4: add a big graph, zoom out with the wheel to make room, then type a node's values.
- **Actual:** at "50%" on screen (five wheel notches out, really 0.497) the nodes show only titles and pin dots: no pin names, no value boxes, no value, and no
  "zoom in to edit" message (the hint line under the canvas says "Wheel: zoom" and nothing else about it). Source: `EditorGraphUi.cpp`, `const bool small = z < 0.5f`
  then `if (small) continue;`. The **Inspector** can still show a picked node's inputs (`graphInspector`, source read; not tried with the mouse **[theory]**).
- **Needed:** say it on the canvas below the limit ("Zoom in to see and type values"), or keep the typed values visible.
- **Lessons:** the node pages say to keep 57% or more while typing and wiring.

## G96: nothing you can add makes a thing chase another [theory: source read, 2026-11-26]
- **Step:** lesson 0f: an enemy that comes after the player.
- **Actual (read in `EditorAddUi.cpp`):** **Add component** offers **Player control** and **Follow camera** for moving things, no **Chase**; the lesson needs
  a script in the enemy, plus a line in the cube's and changes to the coin's and goal's scripts (a trigger area notices every moving thing, not only the player).
- **Needed:** a **Chase** component (who, how fast) and a trigger area that can be told to notice the player only.
- **Partly fixed in build 59** **[theory]**, read in `EDITOR.md`: **Add component > Chase** (target: the player or another prefab) and **Only the player** on a trigger area. No lesson run has tried them.

## G97: saving a node graph while the game runs breaks a graph that writes text on the screen [proven 2026-11-26, batch 59 mouse run; reproduced without the editor on batch 57]
- **Step:** series 2, lesson 3, mistake 1: change the graph, **Ctrl+S**, **Play**.
- **Actual:** the reload stops at **Show text on screen** with `khy_nodes: ui.text: 1 is not a document this script opened`, so everything after it in **When the game starts** is not made: Play shows the level
  only (no hero, no coins). If the every-frame chain is wired, it then fails each frame (`twod.velocity: no body 0`). A later save keeps failing; closing the editor and opening the project again runs the saved graph cleanly.
- **Cause (read in `engine/src/GameNodes.cpp`):** `node.hudText` keeps its documents by name in a table that outlives the graph; the reload closes the old documents, and the next call writes to a closed one.
  A second graph using the same text name should hit the same message **[theory]**.
- **Needed:** the node library forgets a graph's documents (and its other kept things) when the graph is unloaded, with a test that saves a graph with text twice while it runs.
- **Fixed in build 61** (commit "G97: screen text and buttons survive a save while the game runs": new `ui.valid(doc)`, test in `tests/test_node_walk.cpp`) **[proven]** 2026-11-26, build 61 editor: a two-node graph with **Show text on screen** saved twice while the game ran showed each new text, 0 errors; the same run on build 59 showed the error and an empty screen.

## G98: a script made with Add component > Script does not show in the file list until something else refreshes it [proven 2026-11-26, batch 59 lesson run pictures; the cause read in source] [fixed in b62: editor test 2026-11-26, the new script is in the list at once]
- **Step:** lessons 0e and 0f: open a script you made with **Add component** > **Script** from the **Code** view's file list.
- **Actual:** the new file is missing from the list (it shows after another change, such as **+ Add**, or the refresh button); the script's tab at the top of the Code view is open. In `EditorAddUi.cpp` the **Script** component writes the file without
  `++m_projectFilesSerial`, which is what makes the list read the folder again.
- **Needed:** the list refreshes when the component writes the file.

## G99: removing the Script part does not stop the script from running [theory: source read, 2026-11-26] [fixed in b62: editor test 2026-11-26, the script no longer ran after the bin button]
- **Step:** lesson 0f without code: turn Lesson 0d's scripted cube into a cube with **Player control**.
- **Expected:** after the bin button beside **Script**, the cube no longer does what `scripts/cube.lua` says.
- **Read in `ScriptPrefabBodies.cpp`:** `prefab.behaviour(name, ...)` binds to the prefab's name, and every file in `scripts/` runs, so the file keeps working for every copy of that prefab with or without the part.
  The lesson therefore deletes the cube and adds a new one.
- **Needed:** a behaviour runs only while its prefab has the **Script** part, or removing the part says that the file keeps running and offers to stop it.

## G100: the Code view's file list has no Delete [theory: source read, 2026-11-26] [fixed in b62: editor test 2026-11-26, Delete... asks, moves the file to .khy/trash, Ctrl+Z brings it back]
- **Step:** lesson 0f without code: get rid of a script that is no longer wanted.
- **Read in `EditorFilesUi.cpp`:** a file's right-click menu has **Open Script**, **Copy Path**, **New Script...** and others, but no **Delete** (or move to trash); the file has to be removed in the computer's file manager.
- **Needed:** **Delete** (to the trash, with an undo or a question first) in the file's menu.

## G101: a model a script hid stays hidden in the editor after F2 [proven 2026-11-26, batch 59 lesson run pictures] [fixed in b62: editor test 2026-11-26, the collected coins show again after F2]
- **Step:** lessons 0e and 0f: play, collect coins (the coin's script calls `models.visible(copy, false)`), press **F2**.
- **Expected:** **F2** puts the scene back as it was, so every coin shows again.
- **Actual:** the collected coins stay hidden in the editor: their eye in the **Scene** list is crossed and **Shown** is unticked. Whether **Ctrl+S** then saves them hidden was not tried.
- **Needed:** **F2** restores what a script changed about what is shown, or the Scene tree says a script hid it and Save leaves it out.

## G102: the Follow camera does not follow a player cube that replaced a scripted one [proven 2026-11-26, batch 59 lesson run pictures; the cause is [theory]] [b63: fixed when the Script part is taken off; still stuck when the scripted cube is deleted instead (editor tests 2026-11-26)]
- **Step:** lesson 0f without code: after lesson 0e, delete the scripted **Cube**, add a new cube with **Player control** and **Follow camera**, save, **Play**.
- **Expected:** the camera follows the new cube.
- **Actual:** the camera stayed where the old cube's script had put it while the new cube walked and was pushed.
- **Likely cause [theory]:** the old script's `camera.hold` stays in force for the running game although its cube is gone. Closing the editor and opening the project again should clear it **[theory]**.
- **Needed:** a **Follow camera** takes the camera when no script is holding it for an existing thing.
- **Build 62 [proven 2026-11-26, editor test pictures; the cause read in source]:** **Player control** now adds **Follow camera**, but with the **Script** part taken off the camera still stays where `camera.hold` left it: a held shot is released only when its script file is unloaded or loaded again. **Scripts (Lua)** > **Reload all** lets go of it and the camera follows (lesson 0f step 2 says so). **Needed:** removing the **Script** part (or deleting the thing) releases the camera that script holds.
- **Build 63, delete route [proven 2026-11-26, editor test pictures and camera positions]:** cube with lesson 0d's script, played once; the cube picked and **Delete**d, a new cube with **Player control** added (**Follow camera** added by itself), saved, **Play**: the camera stays at the old script's last place while the new cube walks out of view. `prefabs/cube.prefab.json` stays in the project with its **Script**, so the release of 98ca38d0b does not run. **Scripts (Lua)** > **Reload all** frees it. **Needed:** also release a script's held camera when its last copy leaves the scene.

## G103: Tint multiplies a shape's own colour, so a picked colour often comes out as another [proven 2026-11-26, batch 61 lesson run pictures; the cause read in source]
- **Step:** lesson 0e step 2 (a yellow coin) and lesson 0f step 5 (a red enemy): **+** > **Sphere**, click the **Tint** box and pick the colour.
- **Expected:** the ball takes the colour picked.
- **Actual:** the picker and the Inspector's swatch show the picked colour (yellow 0.99, 0.86, 0.10; red 0.85, 0.17, 0.13), but the yellow coin is **dull green** and the red ball **almost black**: a new sphere is blue
  (`shapes::defaultColour` in `ShapeMesh.cpp`) and Tint multiplies it. The Inspector has no field for the shape's own colour; it is a `.mtl` file in the project.
- **Needed:** a **Colour** for a built-in shape in the Inspector (the shape's own colour), or a new shape starts white when a Tint is the way to colour it.

## G105: a Kinematic body moved by a script's velocity is not drawn where it is [proven 2026-11-26, batch 63 lesson run pictures; the cause read in source]
- **Step:** lesson 0g, first try: a lift cube with **Rigid body** **Kinematic** and a script calling `physics.setVelocity(prefab.body(copy), Vec(0, up, 0))`.
- **Expected:** the drawn lift moves with its body.
- **Actual:** the body moved (it carried the player up to 3.3 m and down to 0.3 m) but the drawn lift stayed at 1.5 m, so the player rode an invisible platform and passed through the drawn one.
- **Cause (read in `ScriptPrefabBodies.cpp`):** only a **Dynamic** body writes its place back to the model; a Kinematic body follows the model, never the other way.
- **Needed:** a Kinematic body that is given a velocity moves its model too (or the call says why it does nothing visible). The lesson moves the model with `models.move` instead.

## G106: no part moves a platform between two points without code [proven 2026-11-26, batch 63 lesson run pictures: the Add component menu]
- **Step:** lesson 0g and lesson 4's moving platform: make a lift or a sliding platform.
- **Actual:** **Add component** offers no mover (**Spin** only turns); both lessons type a short script.
- **Needed:** a no-code part such as **Move between two points** (from here to there and back, with a time), whose body carries what stands on it.

## G107: a model dropped on the window cannot get components: Make prefab and Add component leave it "not a prefab" [proven 2026-11-26, batch 63 lesson run pictures and status lines; the cause read in source]
- **Step:** lesson 0g, the free character as the player: drag `runtime/assets/animations/UAL1_Standard.fbx` onto the window (it is imported and placed), then **Make prefab**, or **Add component** > **Rigid body** / **Player control**.
- **Expected:** the model becomes a copy of its new prefab and takes the component.
- **Actual:** **Make prefab** says **Made prefab 'ual1_standard'** but the model still reads **Not a prefab yet**; **Add component** says **It could not be made a prefab, so it can't have components.** and each try leaves another file (`ual1_standard_2`, `_3`) in `prefabs/`.
- **Cause (read in `EditorPrefabUi.cpp`):** `makePrefabFrom` saves the prefab file but never makes the picked model its copy, so `prefabOf` stays empty.
- **Needed:** the picked model becomes a copy of the prefab just made.

## G108: Player control does not animate a character [proven 2026-11-26, batch 63 lesson run pictures]
- **Step:** lesson 0g, the free Quaternius character (`UAL1_Standard.fbx`, which holds idle, walk and jump clips) with **Rigid body** and **Player control**.
- **Actual:** it walks, turns and jumps in its starting pose (arms out); no part plays a clip. A script with `models.play` was not tried.
- **Needed:** Player control (or an **Animation** part) plays the model's idle, walk, run and jump clips by what it does.

