# Menus, pause and settings (kke::GameShellModule)

Every KKE game has the same menus in the same places, so a player who knows
one game knows them all (Kees, 2026-09-28). They look like the kke_demo
pause menu (a column of rows on the left over the dimmed game) and work the
same with a **controller**, the **keyboard** and the **mouse**.

| Page | What's on it | How you get there |
|---|---|---|
| Title | the game's name; Play, friends hosting this game ("Join Kees (2/8)", with a `NetModule`: NETWORKING.md "Finding games"), Settings, Controls, Quit | when the game starts |
| Modes | the game's modes with a line each (only when the game has modes) | Play |
| Pause | Resume, the game's own rows, Settings, Controls, Main menu, Quit | **Start** or **View/Back** on a controller, **Esc** on the keyboard, the on-screen pause button on a touch screen |
| Settings | full screen, the monitor (with more than one), VSync, frame cap, frame rate on screen, menu and HUD size, the renderer (Automatic, Vulkan, OpenGL, OpenGL ES; after a restart), weather, textures and sky (greyed out "Vulkan only" where the OpenGL tier has none), volumes, quiet in the background, look speed, invert look, controller vibration, the game's own sections | Settings |
| Controls | every button of the game, for the keyboard and mouse or for a controller: pick a row, press the new key or button. **Touch controls** edits the on-screen sticks and buttons on the frozen game ([TOUCH.md](TOUCH.md)) | Controls |

- **Local play freezes everyone** while the pause menu is open
  (`Application::setPaused`). **Online the game keeps running**: the menu
  says so at the top.
- A game with a lobby (`kke::LobbyModule`) goes from Play to its lobby:
  that is where the game type is picked and **every controller is set up
  before a match** (press A to join). In the lobby, Select (or its
  "Settings and quit" row) opens the pause menu.
- The monitor (ENG-F46) is saved by name (`graphics.display`; a second
  identical screen is "Name (2)"), so the game opens there next time when
  it is plugged in, full screen or not. Lua: `window.displays()` lists them
  (name, width, height, refresh, scale, primary), `window.display(n)`
  moves there, `window.fullscreen(on)`.
- **Frame rate on screen** (`graphics.fpsCounter`, kke/FpsCounter.h): Off,
  Frames a second, or With frame time. One big number at the top left of
  every game and demo, over its menus too: green while the frame holds 60,
  amber from 30, red under. It is the average of the last half second,
  refreshed twice a second so it can be read; "With frame time" adds the
  frame in milliseconds and the slowest frame of the last two seconds
  ("low"). Off by default for players; a demo can turn it on
  (`app.debugUi().setFpsCounter(1)`; the crowd demo does), and
  `KKE_FPS=0/1/2` overrides both. A demo panel on the left moves down
  under it.
- Settings are saved in `settings.json` next to the game, shared by every
  game (the same file `kke::SettingsModule` uses). Remapped buttons are
  saved in the game's input file; "Reset to defaults" puts them back.
- The advanced editor (several bindings per action, hold, double tap,
  chords, axes) is the rmlui_demo's Input screen; a game can link it with
  `setAdvancedControls`.
- Quit (and closing the window, or SUPER+Q on Hyprland) ends the game
  cleanly. If shutting down ever takes longer than 8 s, the engine logs
  which step was stuck ("quitting took longer than 8 s, stuck while ...")
  and ends the process, so a game never hangs on exit.

## Keys

| | Controller | Keyboard | Mouse |
|---|---|---|---|
| Move | d-pad or left stick (any player) | arrows | point |
| Press / change | A, left and right | Enter or Space, left and right | click, drag a slider |
| Back | B | Esc or Backspace | |
| Close the pause menu | Start or View/Back | Esc | Resume |

The pause button shows in hints as `{shell.pause}` (Esc on the keyboard,
the Start glyph on a controller).

Controllers that aren't gamepads (a flight stick, a wheel) reach the
menus through the player's input map: bind their buttons and hat to
`ui.up` / `ui.down` / `ui.left` / `ui.right` / `ui.accept` / `ui.back`,
and define a `shell.open` action bound to the button that should open the
pause menu (the racing demo's `Controllers.cpp` does all of it).

## Using it in a game

```cpp
// main.cpp: after InputModule and UiModule
app.addModule<kke::GameShellModule>("Racing", "Three laps, four friends");

// the game's init(), all optional
auto* shell = app.getModule<kke::GameShellModule>();
shell->addMode({ "race", "Race", "Three laps against the CPU" });
shell->onPlay = [this](const std::string& mode) { start(mode); };
shell->onMainMenu = [this] { backToStart(); };          // "Main menu"
shell->addPauseItem("Restart", [this] { restart(); });
shell->settings("Gameplay").toggle("Damage numbers", &m_numbers);
shell->startIsTheGames = [this] { return m_phase == Phase::Results; }; // "Start: race again"
shell->blockPause = [this] { return m_cutscene; };
```

- `onPlay` gets the mode's id ("" without modes). Without `onPlay` Play
  just closes the title.
- `startIsTheGames`: while it's true, Start belongs to the game (a results
  screen's "Start: again") and only View/Back and Esc open the pause menu.
- `selectIsTheGames`: the same for View/Back (kke_demo's bag): only Start
  and Esc open the pause menu.
- `blockPause`: while it's true, nothing opens the menu (the Flying demo
  keeps its own per-player pause menu in the air, with a Settings row that
  calls `openPause()`).
- `online`: unset, the shell asks `NetModule` (connected or hosting).
- `pauseRows()` and `settings(title)` take the same rows as the demo
  panel: `heading`, `text`, `button`, `toggle`, `choice`, `slider`,
  `showIf`.
- `setStartOnTitle(false)` starts straight in the game (a tool, or a game
  with its own start screen).
- Rows fit their text. Every row is 380dp wide; when a label and its
  value don't fit side by side (a long monitor name, a long translation),
  all rows and the menu box widen together to the widest one, up to 86% of
  the window. A Choice row is sized for its widest option, so cycling
  through the options doesn't make the menu jump. Past the cap the value
  wraps inside its row, which grows taller; it never runs into the next
  row. `setMenuWidth({ 380.0f, false })` keeps the width fixed (the value
  wraps instead), `setMenuWidth({ 480.0f })` starts wider, and
  `maxScreen` changes the cap (`tests/test_menu_fit.cpp`).
- With a `kke::DemoPanelModule` the pause menu has a "Demo settings" row
  that opens the panel; the panel's View/Back and Esc go to the pause
  menu, F3 still toggles it ([DEMO_PANEL.md](DEMO_PANEL.md)).
- While a menu is open the `game` input context is off for every player
  and a click is never the game's (`Application::uiCapturesMouse`).

## Testing headless

| Variable | What it does |
|---|---|
| `KKE_MAIN_MENU=0` | No title: straight into the game (`tools/check_game` and the recipe runner set it; a benchmark run never shows the title) |
| `KKE_MAIN_MENU=pause` | Opens the pause menu 1.5 s in (screenshots) |
| `KKE_MAIN_MENU=settings` / `controls` | Opens that page 1.5 s in |

The pure parts (simple remapping, frame caps, typed join addresses) are
unit-tested in `tests/test_game_shell.cpp`.
