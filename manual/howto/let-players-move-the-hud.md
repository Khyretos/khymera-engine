# Let players move the HUD

Players can move, size and hide parts of your game's HUD from the menu, with one layout for upright phones and one for
every other screen. You decide which parts can change. This guide takes a HUD page and makes two of its parts movable.

**You need:** a game with a HUD page (an `.rml` file the game opens with `ui.open`, or one in `ui/`) and the shared menus
(the game shell; every starter kit has them).

## 1. Mark the parts players may change

Open the page in the **Code** tab and give the outer box of each part two attributes:

```html
<div id="board" data-hud="score" data-hud-label="Score">
    <span class="name">{{t0.name}}</span> <span class="points">{{t0.points}}</span>
</div>
<div id="hint" data-hud="hint" data-hud-label="Hint">{{hint}}</div>
```

- `data-hud` is the part's name in the saved layout. Keep it the same from version to version.
- `data-hud-label` is what players read on the outline. Without it they read the name.
- Leave parts unmarked that must stay put (a timer the rules depend on seeing, a tutorial arrow).
- A marked part must not have a `transform` of its own in RCSS: the layout uses it. Put a spin or a pulse on an
  element inside the part instead.

## 2. Switch it on for the game

Pick one:

- **The game's settings file.** In `game.json` add:

  ```json
  "hud": { "editable": true, "portraitView": [0.25, 0.75] }
  ```

  `portraitView` is the band of an upright screen's height that the game's own view takes (here the middle half). The
  HUD is kept above and below it there.
- **Lua**, any time (for example only after the tutorial):

  ```lua
  ui.hudEditable(true)
  ```

## 3. Try it

1. Run the game and open the menu (Esc, Start, or the pause button on a phone).
2. Go to **Settings > Display**. A **HUD** section shows **Edit HUD layout** and **Reset HUD layout**.
3. Press **Edit HUD layout**. The game stays frozen with an outline round each marked part.
4. Drag **Score** to another corner. Turn the mouse wheel over it to size it, or press **Smaller** and **Bigger**.
5. Pick **Hint** and press **Hide**: it shows faded while you edit and is gone once you press **Done**.
6. Press **Done**. The layout is saved (`hud_layout.json`) and comes back the next time the game starts.

To see the upright layout on a PC, run with a tall window: `KHY_WINDOW=720x1600 KHY_UI_PROFILE=phone`. The game's view
band is shaded while editing; drop a part on it and it moves to the nearer edge.

## 4. Optional: your own settings page

A game with its own menu can open the same editor and list the parts:

```lua
ui.editHud()                       -- opens the editor over the game
for _, p in ipairs(ui.hudParts()) do
  print(p.id, p.label)             -- "score  Score", "hint  Hint"
end
```

## What happens under it

The engine moves a part with a CSS transform and hides it with `visibility: hidden`, so the page's own layout, its data
bindings and the game's code are untouched: a hidden score board still counts. More in
[Players move the HUD](../../HUD_LAYOUT.md).
