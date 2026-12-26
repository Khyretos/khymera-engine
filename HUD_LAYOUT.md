# Players move the HUD

Players can move, size and hide the parts of your HUD: a score board they want in the other corner, a hint they read
once and hide, bigger stamina bars on a phone. You choose which parts can change and whether the game allows it at
all; the engine's menus do the rest. The same feature works on PCs, consoles and phones.

How to switch it on, step by step: [Let players move the HUD](manual/howto/let-players-move-the-hud.md).

## What the player sees

When the game allows it, **Settings > Display** in the shared menus ([Menus, pause and settings](GAME_SHELL.md)) has a
**HUD** section:

- **Edit HUD layout** hides the menu and opens the editor over the frozen game. Every part that can change has an
  outline with its name (above it, else under it or at its other corner, so no two names touch: G504). Drag one to move it: a part it lies on turns red, and when you let go it slides to the
  nearest spot clear of the other parts (G498); the mouse wheel, or **Smaller** and **Bigger** on the bar, sizes it
  (50% to 200%); **Hide** hides it (it shows faded while editing, so it can be shown again); **Next** picks the next
  part (a controller or a keyboard); **Reset** puts this screen shape back as the game made it; **Done** (or Esc, or
  B on a controller) saves and goes back to the menu.
- **Reset HUD layout** puts every part back, upright and sideways.

A part dropped half off the screen is pulled back on. Hidden means *not drawn*: the game still runs it (a hidden
score board still counts), so hiding never breaks a game.

## Phones: upright and sideways

A layout is kept for each **screen shape**: one for screens wider than tall (PCs, TVs, a phone held sideways) and one for
screens taller than wide (a phone held upright). Turning the phone switches between them, and editing changes only
the one for the shape the screen has now.

Held upright, a phone has little room, and the game's view must stay clear. The game names a band of the screen's height
as its own view (`portraitView`, the middle half by default); while editing, that band is shaded and labelled, and a
part dropped on it moves to the nearer edge band above or below it. Sideways is a normal screen: parts go anywhere.

## For the game: what to write

1. **Mark the parts** in your page (RML): `data-hud` gives the part a name that never changes (the layout is saved under
   it), `data-hud-label` the words players see. Mark the outer box of a part, not each line inside it.

   ```html
   <div id="board" data-hud="score" data-hud-label="Score"> ... </div>
   <div id="meters" data-hud="meters" data-hud-label="Stamina and power"> ... </div>
   ```

2. **Allow it**, in one of three ways:
   - `game.json`: `"hud": { "editable": true, "portraitView": [0.25, 0.75] }` (the editor's **The game > HUD** sets it);
   - Lua: `ui.hudEditable(true)` (and `false` to stop it, for example during a cut scene);
   - C++: `ui.setHudEditable(true)`, or `app.addModule<khy::UiModule>().useGameSettings("tennis")` to read game.json
     (Lua games read it by themselves).

3. That is all. The parts are moved with a CSS `transform` (`translate` and `scale` about the part's middle) and hidden
   with `visibility: hidden`, so your page's own layout, data bindings and animations keep working. Do not give a
   marked part a `transform` of its own: put it on an element inside it.

Lua can also open the editor (`ui.editHud()`) and list the marked parts (`ui.hudParts()`), for a game with its own
settings page.

## Where it is kept

The player's layout is saved in `hud_layout.json` next to `input.json` (the game's working folder), only for the parts
that changed:

```json
{ "landscape": { "score": { "x": 0.12, "y": 0.0, "scale": 1.2, "hidden": false } },
  "portrait":  { "hint":  { "x": 0.0,  "y": 0.0, "scale": 1.0, "hidden": true } } }
```

`x` and `y` are in **short sides of the screen** (0.1 is a tenth of the screen's height on a PC), so one layout fits any
screen of the same shape. A part the game later renames or removes is simply not found; its entry does nothing.

## Under the hood

- `khy/HudLayout.h`: the layout itself (placements per shape, sizes, keeping parts on screen and off an upright
  screen's view, saving), pure logic with tests in `tests/test_hud_layout.cpp`.
- `UiModule`: `setHudEditable`, `hudLayout`, `hudElements`, `editHud`, `setHudViewBand`, `saveHudLayout`. It applies the
  layout every frame before the pages are laid out, restyling a part only when its placement changed.
- `engine/src/backends/rmlui/HudOverlay.cpp`: finds the marked parts (again once a second, and whenever a page opens),
  applies the placements and draws the editor.
- `GameShellModule`: the HUD rows in Settings > Display. `KHY_MAIN_MENU=hud` opens the editor 1.5 s in, for pictures.
