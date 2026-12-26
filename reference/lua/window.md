# window

The game's window - which monitor it is on, and fullscreen.

The game window (khy::Window). The player's own choices live in the Settings menu; a game rarely needs these.

## window.close(id)

Closes a window window.open gave (before the next frame); not the main one.

The game goes on in the main window. Hook WindowClosed runs only when the player closes one.
- `id` (integer): The window's id

```lua
for _, id in ipairs(window.list()) do window.close(id) end
```

## window.display(n?) -> n

Which monitor the game is on (1 = first); give n to move it there.

The number of the monitor the window is on, counting from 1. With n, moves the window to that monitor first.
- `n` (integer, optional): Monitor to move to, 1..#window.displays()
- returns `n` (integer): The monitor it is on now

## window.displays() -> monitors

Every monitor - {name, width, height, refresh, scale, primary} each.

A list of the connected monitors, in the order window.display counts them.
- returns `monitors` (table[]): Each {name = string, width = integer, height = integer (pixels), refresh = number (Hz), scale = number (desktop scaling, 1 = 100%), primary = boolean}

```lua
for i, d in ipairs(window.displays()) do
  print(i, d.name, d.width .. "x" .. d.height, d.refresh .. " Hz", d.primary and "(primary)" or "")
end
```

## window.fullscreen(on?) -> on

Whether the game is fullscreen; pass true or false to switch.

With a boolean, switches fullscreen on or off. Returns whether it is fullscreen now.
- `on` (boolean, optional): true = fullscreen, false = a window
- returns `on` (boolean): Fullscreen now

## window.list() -> ids

The extra windows open now, oldest first (not the main one).

Their ids, as window.open and players.window give them.
- returns `ids` (table): {id, ...}

```lua
print(#window.list() .. " extra windows")
```

## window.open(title, w, h, monitor?) -> id, why

Opens another window of this game (a local player's own); its id, or nil, why.

G640: an OS window beside the main one, with a swapchain of its own; every window is drawn in the same frame.
`monitor` puts it on that screen (default: the screen after the main window's). Local players get theirs from
players.windows; the UI is drawn over it from window.place(id). nil on the OpenGL tier or a VR headset.

- `title` (string): Its title bar
- `w` (integer): Width in points, 64..16384
- `h` (integer): Height in points, 64..16384
- `monitor` (integer, optional): 1..#window.displays()
- returns `id` (integer): The window's id (1 and up), or nil
- returns `why` (string): Why it did not open

```lua
local id, why = window.open("Map", 800, 600)
```

## window.place(id) -> x, y, w, h

Where a window sits beside the main one, in its fractions (x from 1), for the UI.

The windows sit side by side (the main one at 0, 0, 1, 1); the UI is drawn over every window from there, so an
element placed at this rect (ui.property left/top/width/height in %) shows in that window. 0, 0, 0, 0 for a
window that is not open or is minimised.

- `id` (integer): The window's id
- returns `x` (number): Left
- returns `y` (number): Top
- returns `w` (number): Width
- returns `h` (number): Height

```lua
local x, y, w, h = window.place(players.window(2))
```

## window.size(id?) -> w, h

A window's size in pixels (none or 0 = the main one); 0, 0 when it is not open.

The drawing area, as its swapchain has it.
- `id` (integer, optional): The window's id (default 0, the main window)
- returns `w` (integer): Width in pixels
- returns `h` (integer): Height in pixels

```lua
local w, h = window.size()
```
