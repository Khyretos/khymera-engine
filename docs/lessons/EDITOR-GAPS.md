# Editor gaps found while writing the beginner lessons

Each entry is one step a beginner needs and the editor can't do yet. Format: the exact step, what should
happen, what happens. Found by reading `docs/EDITOR.md`, `docs/manual/editor.md` and the editor source on
2026-11-24; each is to be **re-confirmed by hand with the mouse** when the screenshot run is done (marked
`read, not clicked yet`). Lessons 0 to 3: `docs/manual/lesson-0-*.md` ... `lesson-3-*.md`.

## G1. No "new tilemap" in the 2D panel (read, not clicked yet)

- **Step:** Scene view > bottom tab **2D**, in a brand new game made with Projects > New game.
- **Expected:** a **New tilemap** button: pick a size, pick a Kenney sheet as the atlas, start painting.
- **Actual:** the 2D panel only lists tilemaps that Lua scripts made with `twod.tilemap` / `twod.tiled`
  (docs/EDITOR.md "The 2D panel"). A new game has none, so the panel is empty and a beginner cannot start.

## G2. No "use this picture as an atlas" (read, not clicked yet)

- **Step:** Assets view > **Import** with a Kenney PNG sheet (e.g. `assets/sprites/kenney_scribble/kenney_scribble-dungeons/Tilesheet`).
- **Expected:** the import window offers "this is a tile sheet: tile size ___" and it then shows as a palette.
- **Actual:** Import accepts models, textures and sounds only and copies them to `assets/textures/`. The tile size and
  atlas are set in Lua.

## G3. Export has no "Include the game's assets" checkbox (read, not clicked yet)

- **Step:** File > **Export Game**.
- **Expected:** a checkbox **Include assets** (default on for free/CC0 art, refused for paid art) and the licence
  files copied beside it.
- **Actual:** on this branch the window has Game, Version, Into, For, Build it first. (The build thread's commit 9e5d0a08e,
  "Export window 'include art and sounds'", adds this box on another branch: re-check G3 once that is merged.)
  Before it: The art that goes in is decided by
  `tools/packaging/export_game.py` (docs/EDITOR.md "Export"). No checkbox. Lesson 3 describes what happens today.

## G4. No view switch for one game in top-down, isometric and side view (read, not clicked yet)

- **Step:** try to turn one dungeon into the three views from the editor.
- **Expected:** a "View" setting on the game.
- **Actual:** the view is whatever the game's Lua draws. Needs scripts.

## G5. The procedural dungeon generator has no "enemies per room" or "coins" settings (read, not clicked yet)

- **Step:** Procedural view > Wave Function Collapse: ask for 2 enemies per room and 5 coins.
- **Expected:** two number boxes.
- **Actual:** WFC makes tiles; things placed in rooms come from a script.

## G6. Controls (sword, bow, jump) are not editable in the editor (read, not clicked yet)

- **Step:** give the player a sword, a bow and "jump on an enemy kills it".
- **Expected:** tick boxes on a character.
- **Actual:** Lua only (`docs/skills/lua-scripting`).

## G7. The AI assistant can't point at a part of the editor (read, not clicked yet)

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
  highlight, clear on click), plus a "Show me" button in the chat. Needs C++ in the editor (kke/EditorUi.h helpers),
  so it is its own task, not part of the lessons.

## G8. The editor is not written for a first-time user (read, not clicked yet)

Kees: "think that I am an average person ... otherwise I get lost immediately."

- **Step:** open the editor on Projects for the first time.
- **Expected:** a first-run guide: one plain sentence, one big button ("Make my first game"), and the assistant
  offering "Ask me anything" in the corner.
- **Actual:** the Projects page lists every demo and game with a search box, and the shell shows the activity bar,
  side bar, inspector and bottom tabs at once.
