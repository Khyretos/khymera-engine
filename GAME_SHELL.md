# Menus, pause and settings (khy::GameShellModule)

Every Khymera game has the same menus in the same places, so a player who knows
one game knows them all (Kees, 2026-09-28). They look like the khy_demo
pause menu (a column of rows on the left over the dimmed game) and work the
same with a **controller**, the **keyboard** and the **mouse**.

| Page | What's on it | How you get there |
|---|---|---|
| Title | the game's name; Play, **Play online** and friends hosting this game ("Join Kees (2/8)") with a `NetModule` (NETWORKING.md "Finding games"), Settings, Controls, Quit | when the game starts (in the editor: when you press **Play**, not while editing) |
| Modes | the game's modes with a line each (only when the game has modes) | Play |
| Play online | row 83: **Internet servers** from the game's server list (`NetModule::directories`, `KHY_DIRECTORIES`): one Join row per server that can be joined, the others greyed with why (full, newer or older version, needs a password); **On this network**: the games hosted on the LAN; Refresh asks both again. The page is the same for every game: `setOnlinePage(false)` leaves it out (a game whose online play has its own lobby) | Play online |
| Pause | Resume, the game's own rows, Settings, Controls, Main menu, Quit | **Start** or **View/Back** on a controller, **Esc** on the keyboard, the on-screen pause button on a touch screen |
| Settings | tabs: **Display**, **Graphics**, **Effects**, **Sound**, **Controls**, **Accessibility** and the game's own **Game** tab. Every player setting of the engine, each row with a hint under the menu ("Settings" below) | Settings |
| Controls | every button of the game, for the keyboard and mouse or for a controller: pick a row, press the new key or button. **Touch controls** edits the on-screen sticks and buttons on the frozen game ([TOUCH.md](TOUCH.md)) | Controls |

- **The editor never shows the menus**: while it is open the menu is not drawn and hears no key or click
  (`GameShellModule::hidden`, set by `EditorModule`). A project opens in edit mode; the title shows when you press
  **Play** (F5) the first time, and **F2** brings the scene back. A pause or settings page left open is closed.
- **Local play freezes everyone** while the pause menu is open
  (`Application::setPaused`). **Online the game keeps running**: the menu
  says so at the top.
- A game with a lobby (`khy::LobbyModule`) goes from Play to its lobby:
  that is where the game type is picked and **every controller is set up
  before a match** (press A to join). In the lobby, Select (or its
  "Settings and quit" row) opens the pause menu.
- The monitor (ENG-F46) is saved by name (`graphics.display`; a second
  identical screen is "Name (2)"), so the game opens there next time when
  it is plugged in, full screen or not. Lua: `window.displays()` lists them
  (name, width, height, refresh, scale, primary), `window.display(n)`
  moves there, `window.fullscreen(on)`.
- **Frame rate on screen** (`graphics.fpsCounter`, khy/FpsCounter.h; on from the start in a phone
  test build, off in a release build: DEVICE_PROFILE.md): Off,
  Frames a second, or With frame time. One big number at the top left of
  every game and demo, over its menus too: green while the frame holds 60,
  amber from 30, red under. It is the average of the last half second,
  refreshed twice a second so it can be read; "With frame time" adds the
  frame in milliseconds and the slowest frame of the last two seconds
  ("low"). Off by default for players; a demo can turn it on
  (`app.debugUi().setFpsCounter(1)`; the crowd demo does), and
  `KHY_FPS=0/1/2` overrides both. A demo panel on the left moves down
  under it. While a video is recorded (`KHY_SHOTS`) the number leaves the
  cost of saving the pictures out and a line under it says so
  (docs/TEST_HARNESS.md "Frame rate in a recording").
- Settings are saved in `settings.json` next to the game, shared by every
  game (the same file `khy::SettingsModule` uses). Remapped buttons are
  saved in the game's input file; "Reset to defaults" puts them back.
- The advanced editor (several bindings per action, hold, double tap,
  chords, axes) is `khy::InputScreenModule`: add it after `GameShellModule` and the
  Controls page gets an "Advanced controls" button that opens it.
- Quit (and closing the window, or SUPER+Q on Hyprland) ends the game
  cleanly. If shutting down ever takes longer than 8 s, the engine logs
  which step was stuck ("quitting took longer than 8 s, stuck while ...")
  and ends the process, so a game never hangs on exit. Finishing a film
  being recorded (`KHY_VIDEO_RECORD`, `./khy record`) does not count against
  those 8 s (up to 5 minutes, `khy/QuitWatchdog.h`), so a long film is
  written whole instead of ending as a 0-byte file.

## Settings

One list describes every player setting of the engine once
(`khy/SettingsCatalog.h`): its key in `settings.json`, its tab and heading,
its words, a one-line hint, its range or choices. The Settings page is drawn
from it, Lua reads and changes any setting by that key, and
`tests/test_settings_catalog.cpp` checks that every saved setting is in it,
that every value round-trips through `settings.json` and that every word is in
Dutch and Spanish (`assets/locales/nl.json`, `es.json`).

| Tab | What is on it |
|---|---|
| Display | window mode (windowed, borderless or exclusive full screen), resolution (windowed size, or the monitor's mode in exclusive full screen), monitor, VSync, frame cap, background frame rate, frame rate on screen, render scale, upscaler (Automatic, FSR 3.1, FSR 2, FSR 1, bilinear) and its sharpening, frame generation, field of view, brightness, menu and HUD size, menu layout, renderer; **Edit HUD layout** and **Reset HUD layout** when the game lets players move its HUD ([Players move the HUD](HUD_LAYOUT.md)) |
| Graphics | **Quality** preset (Low, Medium, High, Ultra; Custom once a row below changes), multisampling, SMAA, TAA, shadows and their detail, contact shadows, ray-traced shadows, bounced light, reflections, light probes, glow light, variable-rate shading, far-model detail, picture cards, hidden-object culling, texture streaming, detail and memory, virtual textures, use the whole computer, worker threads |
| Effects | bloom, depth of field, motion blur, light in the air (volumetric fog), the weather, water and sky amounts (0 = off) |
| Sound | volume, music, effects, voices, menus and alerts, quiet in the background |
| Controls | mouse look speed; stick look speed, stick dead zone, trigger press point, vibration; invert up and down, invert left and right; the **crosshair** (cross, dot or off, its width and line thickness in pixels; shown in games that call `ui.crosshair(true)`); **Change buttons** opens the Controls page; touch screen: **Edit touch layout**, touch controls opacity, touch look speed |
| Accessibility | language, subtitles, their size and background, colour-blind mode, high contrast, reduce motion, screen reader, crash reports |
| Game | the game's own: `settings(title)` sections and `addGameSetting` / Lua `settings.add` |

- **Two layouts.** On a big landscape screen (at least 1100dp wide, not a
  phone) Settings and Controls fill the screen: tabs on top, rows on the
  left and a pane on the right that explains the focused row, lists every
  choice (click one), shows a slider's range, maps what each controller
  button does (controller rows, Change buttons, every binding in the controller column), maps the keyboard and mouse the same way (mouse look speed, the inverts, every binding in the keyboard column) or previews
  the touch controls on a phone (touch rows). The Controls page (Change
  buttons) is a table under a drawn keyboard and mouse (or controller) that
  stays on top: action, key, second key and press type (press, while held,
  release, hold, tap, double tap, toggle; `GameShellModule::pressTypes`).
  Left / Right or a click picks the box, Enter rebinds it or steps the press
  type, Delete empties a key; Page Up / Page Down or LB / RB switch keyboard
  and controller; typing searches the actions by name or group
  (`KHY_MENU_SEARCH=jump` with `KHY_MAIN_MENU=controls` for screenshots). Phones, upright and narrow windows keep the side panel
  with the hint line under it. **Menu layout** (Display, `graphics.menuLayout`:
  `auto`, `side`, `full`) picks one for good; `GameShellModule::wideMenu`
  is the rule.
- **Switch tabs** with LB / RB, Q / E or Page Up / Page Down, or click a tab.
- **The hint line** under the menu says what the focused row (or the one
  under the mouse) does and what it costs. A greyed-out row says why
  ("Vulkan only"); a row that needs a restart says so.
- **Display changes ask to be kept.** After a new window mode, resolution or
  monitor, "Keep these display settings?" counts down 15 s; Enter / A keeps
  them, Esc / B or the end of the count puts the old ones back, so a mode
  the monitor can't show never leaves the player with a black screen.
- **Quality presets** set the costly settings together (shadows,
  anti-aliasing, light, detail, textures, clouds, render scale). High is the
  engine's default (the best look that holds 60 fps, Kees's rule); Ultra
  adds bounced light, Khymera reflections, light in the air and Khymera ray-traced
  shadows. Taste settings (depth of field, motion blur, brightness, the
  weather and sky amounts) stay as the player set them.
- **The player's feel reaches every game.** Stick dead zone and trigger
  press point apply to every controller binding (at least the dead zone the
  game gave; 0 keeps the game's own). Look speed and invert apply to the
  `look` (mouse) and `look.rate` (stick, gyro, touch drag) actions, so a game
  that reads those needs nothing more (`khy::InputMap::PlayerFeel`).
- **Every visual effect has a player setting** to lower or turn it off
  (Kees's rule). A new engine setting is one field in `EngineSettings`, what
  applies it in `SettingsModule::apply`, and one entry in
  `SettingsCatalog.cpp`; the menu, Lua and the checks follow.

### The game's own settings

From C++, a section of rows on the Game tab or on one of the engine's tabs:

```cpp
shell->settings("Driving", khy::SettingsTab::Controls)
    .toggle("Automatic gears", &m_autoGears).hint("The car changes gear by itself.");
```

Or a setting by key, saved in `settings.json` with the player's others (its
"custom" section), the same from Lua:

```lua
settings.add { key = "race.laps", kind = "slider", min = 1, max = 10, step = 1, default = 3,
               label = "Laps", hint = "Laps in a race." }
local laps = settings.get("race.laps")                 -- 3, or what the player chose
hook.Add("Settings", "race", function(key) ... end)     -- every change in the menu
settings.set("graphics.quality", "medium")             -- the engine's, by key
for _, s in ipairs(settings.keys("Effects")) do ... end -- every setting, with its range and words
settings.open("Game")                                  -- the menu, on a tab
```

The recipe `docs/cookbook/recipes/settings_menu.lua` is a lamp that follows
three settings of its own ([docs/api/lua/settings.yaml](api/lua/settings.yaml)
has every call).

### The menu template: which rows your game shows

Every engine setting is on the Settings page of every game, so a player can try any of them (G149). A game
that has no use for a row takes it off its own page; the setting keeps working from Lua and C++, only the row
is gone, and a tab whose rows are all hidden goes too. Give a key, or a prefix ending in `*`
([SETTINGS_REFERENCE.md](SETTINGS_REFERENCE.md) lists every key with what it costs and what it needs):

```lua
-- a 2D game: no clouds, no ray-traced shadows, no field of view
settings.hide("graphics.cloud*", "graphics.shadowRays", "graphics.fieldOfView")
settings.show("graphics.cloud*")                       -- back again
```

```cpp
shell->hideSetting("graphics.cloud*");                 // false (and why) for a key that names no setting
shell->settingShown("graphics.cloudDetail");           // false
```

A name that is no setting is an error, so a typo never hides nothing quietly. What the machine can't run
is greyed out with why on its own (Vulkan only, no ray tracing, too few threads): don't hide a row for that.
Unity's Player Settings, Godot's project settings and Unreal's scalability groups do the same split: the
engine offers every switch, the game picks which the player sees.

## Load screen

From the first second every game shows a window (task 217): the intro's
finished logo stays up with a progress bar under the name while the
modules start, redrawn between them and whenever a slow `init()` calls
`app.reportLoading(fraction, "what it is doing")`, at most 60 times a
second, with the window's events answered (a close ends the game once it
has loaded). Each module's share of the bar is how long it took last
time (`khymera-engine/load-times/<title>.txt` in the user cache folder), so the bar runs
evenly from the second start on. `KHY_LOAD_SCREEN=0` turns it off;
benchmarks and the GL tier never show it.
`KHY_LOAD_SCREEN_HOLD=<seconds>` (up to 120) keeps it up that long before
the game starts, for a picture of it (G324).

Under the bar, one tip at a time: the game's own from its game.json
(`"loading": {"tips": [...], "tipSeconds": 4}`, the editor's Game settings >
Loading screen), else the engine's. A tip that starts with a tag shows only on
those screens (G417): `"[desktop] Tip: F2 opens the editor"`, `"[phone] Tip:
hold to aim"`, `"[desktop, console] ..."` (the names of `khy::UiProfile`;
`KHY_UI_PROFILE=phone` tries a phone's on a PC). Untagged tips show everywhere,
the tag never shows, and a game with no tip for the screen gets the engine's.

Work after the start belongs on a worker thread with its results handed
over a little each frame; `khy::LoadingBarModule` shows a bar over the
menus meanwhile (the crowd demo's town: `bar->show("Building the town",
0.4f)` each frame, `bar->hide()` at the end). Size each frame's slice from
the last frame, not a fixed number of milliseconds (task 217b: the town
takes what a 60 fps frame has left, `demos/crowd_demo/src/TownStream.h`).

Work in the middle of a game that can't be split up (the crowd demo's
island, raised again on Tab) goes behind the same load screen:
`app.showLoadScreen("Raising the island")`, the work with its
`reportLoading` calls, then `app.hideLoadScreen()` (C++, task 217b).

The start logs one line with each step's share, so a slow start shows
where its time went: `window shows its first picture N ms after the
program started (SDL and the window opened .., GPU device and renderer
.., engine set-up .., the game's modules made .., logo made .., first
picture ..)`.

## Keys

| | Controller | Keyboard | Mouse |
|---|---|---|---|
| Move | d-pad or left stick (any player) | arrows | point |
| Tabs (Settings) | LB, RB | Q, E, Page Up, Page Down | click a tab |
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
app.addModule<khy::GameShellModule>("Racing", "Three laps, four friends");

// the game's init(), all optional
auto* shell = app.getModule<khy::GameShellModule>();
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
- `selectIsTheGames`: the same for View/Back (khy_demo's bag): only Start
  and Esc open the pause menu.
- `blockPause`: while it's true, nothing opens the menu (the Flying demo
  keeps its own per-player pause menu in the air, with a Settings row that
  calls `openPause()`).
- `online`: unset, the shell asks `NetModule` (connected or hosting).
- `pauseRows()` and `settings(title)` take the same rows as the demo
  panel: `heading`, `text`, `button`, `toggle`, `choice`, `slider`,
  `showIf`, and `hint` (the line under the menu while the row has the
  focus).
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
- With a `khy::DemoPanelModule` the pause menu has a "Demo settings" row
  that opens the panel; the panel's View/Back and Esc go to the pause
  menu, F3 still toggles it ([DEMO_PANEL.md](DEMO_PANEL.md)).
- While a menu is open the `game` input context is off for every player
  and a click is never the game's (`Application::uiCapturesMouse`).

## Testing headless

| Variable | What it does |
|---|---|
| `KHY_MAIN_MENU=0` | No title: straight into the game (`tools/check_game` and the recipe runner set it; a benchmark run never shows the title) |
| `KHY_MAIN_MENU=pause` | Opens the pause menu 1.5 s in (screenshots) |
| `KHY_MAIN_MENU=settings` / `controls` | Opens that page 1.5 s in |
| `KHY_MAIN_MENU=settings:graphics` | The Settings page on that tab (display, graphics, effects, sound, controls, accessibility, game) |
| `KHY_MAIN_MENU=settings:controls:3` | That tab with its fourth row that does something focused (screenshots of the right-hand pane) |
| `KHY_MAIN_MENU=hud` | The HUD layout editor 1.5 s in (`hud:8`: 8 s in, once the HUD has something in it), for a game whose HUD players may move |
| `KHY_MAIN_MENU=online` | The Play online page on the first frame (screenshots; with `KHY_DIRECTORIES=host:port` the server list) |
| `KHY_MAIN_MENU=touch` | The touch layout editor 1.5 s in (with `KHY_PROMPT_STYLE=touch KHY_UI_PROFILE=phone KHY_WINDOW=2400x1080` a phone on a PC) |

The pure parts (simple remapping, frame caps, typed join addresses) are
unit-tested in `tests/test_game_shell.cpp`; the settings list, presets,
words, player feel and the game's own settings in
`tests/test_settings_catalog.cpp`.
