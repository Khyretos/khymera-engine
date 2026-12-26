# settings

Every player setting by key, and your game's own rows in the shared Settings menu.

The player's settings (settings.json): the engine's, by the key settings.json uses ("graphics.bloom", "audio.music", "controls.stickDeadzone"; settings.keys() lists them all, khy/SettingsCatalog.h describes them), and the game's own, added with settings.add. The shared Settings menu (docs/GAME_SHELL.md) shows them in tabs, each row with a hint. Hook "Settings" hears every change the player makes there.

## settings.add(setting)

Your game's own setting - a row in the Settings menu, saved with the rest.

Adds a setting of the game's own to the shared Settings menu: on the Game tab, or any tab named in tab. It is saved in settings.json ("custom") and read with settings.get. Adding the same key again replaces it.
- `setting` (table): What it is

```lua
settings.add { key = "race.laps", kind = "slider", min = 1, max = 10, step = 1, default = 3, label = "Laps", hint = "Laps in a race." }
```

## settings.get(key) -> value

A setting's value - true/false, a number, or a choice's value.

The setting's value now: a boolean for on/off settings, a number for sliders and number choices ("graphics.msaa" is 4), a string for other choices ("graphics.upscaler" is "fsr2", "graphics.resolution" is "1920x1080" or "auto", "graphics.quality" is "low" .. "ultra" or "custom").
- `key` (string): "graphics.bloom", or a key the game added
- returns `value` (boolean|number|string): Its value

```lua
if settings.get("accessibility.reduceMotion") then shake = 0 end
```

## settings.hide(...)

Takes rows this game has no use for off its Settings page (the menu template).

Every engine setting is on the Settings page unless the game hides it. Give keys ("graphics.shadowRays") or prefixes ending in * ("graphics.cloud*"); a tab whose rows are all hidden goes too. The settings keep working from scripts and C++; only their rows are gone. settings.show puts them back.
- `...` (string): Any number of keys or prefixes ending in *, as in docs/SETTINGS_REFERENCE.md

```lua
settings.hide("graphics.shadingRate*", "graphics.shadowRays", "graphics.fieldOfView", "graphics.cloud*") -- a 2D game: no 3D rows
```

## settings.keys(tab?) -> list

Every setting there is - key, tab, group, label, hint, kind, range or choices, and value.

A list of every setting, the engine's then the game's, in the menu's order. Each is {key, tab, group, label, hint, kind = "toggle"|"slider"|"choice", value}, plus min, max and step for a slider and options and values for a choice. With tab, only that tab's.
- `tab` (string, optional): Only this tab's ("Graphics")
- returns `list` (table[]): One table per setting

```lua
for _, s in ipairs(settings.keys("Effects")) do khy.log(s.key .. " = " .. tostring(s.value)) end
```

## settings.open(tab?)

Opens the Settings menu, on a tab.

Opens the pause menu's Settings page on that tab (default Display), as a "Settings" button in the game's own UI would.
- `tab` (string, optional): "Game", "Graphics", ...

## settings.set(key, value)

Changes a setting at once and keeps it.

Changes the setting, applies it to the running game and saves it (with the menu open: when it closes). Numbers are clamped into the setting's range. "graphics.quality" takes a preset: "low", "medium", "high" or "ultra". Hook "Settings" is not called for a script's own change.
- `key` (string): The setting's key
- `value` (boolean|number|string): Its new value

```lua
settings.set("graphics.quality", "medium")
settings.set("audio.music", 40)
```

## settings.show(...)

Puts rows settings.hide took off back on the Settings page.

Undoes settings.hide for exactly those keys or prefixes.
- `...` (string): Any number of keys, as given to settings.hide

## settings.tabs() -> tabs

The Settings menu's tab names.

The names settings.add and settings.open take, in the menu's order.
- returns `tabs` (string[]): "Display", "Graphics", "Effects", "Sound", "Controls", "Accessibility", "Game"
