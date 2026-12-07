# Make a charge ring for an action

A ring that fills while the player holds a button (a swing's charge, a throw, a pull, a cooldown) reads at a glance
round the crosshair. The engine draws it as one smooth band with soft edges, at any size, so you never build it out
of dots or segments. This guide puts one on a HUD page and fills it from Lua.

**You need:** a game with a HUD page opened by a script (`ui.open` or `ui.load`).

## 1. Put a ring on the page

```html
<rml>
<head><style>
  #charge { position: absolute; left: 50%; top: 50%; width: 64dp; height: 64dp;
            margin-left: -32dp; margin-top: -32dp; display: none; color: #ffc840; }
</style></head>
<body>
  <ring id="charge" thickness="5" mark="0.7 0.85" track="#00000060" mark-color="#ffffffb0" mark-fill="#5ce05c"/>
</body>
</rml>
```

- Its size is the element's `width` and `height`; the band runs along its edge.
- `thickness` is the band's width in dp (left out: about a fifth of the radius).
- The fill is the element's RCSS `color`, or a `fill="#..."` attribute.
- `mark="from to"` marks a stretch, such as the sweet spot to let go in: `mark-color` is how it looks while empty,
  `mark-fill` once the fill reaches it. Leave `mark` out for a plain ring.
- `track` is the empty part.

## 2. Fill it from Lua

```lua
local hud = assert(ui.load("hud.rml"))     -- the page above, saved next to the script
local held = 0
input.define("charge", "Charge", "Space") -- hold Space (players can rebind it)

hook.Add("Think", "charge_ring", function(dt)
  if input.held("charge") then
    held = held + dt
    ui.property(hud, "charge", "display", "block")
    ui.ring(hud, "charge", math.min(held / 1.2, 1))
  elseif held > 0 then
    held = 0
    ui.property(hud, "charge", "display", "none")
  end
end)
```

`ui.ring(doc, id, value, look)` takes 0 to 1. The optional `look` table changes the colours, the mark or the
thickness while the game runs, for example a dull red once the player held on too long:

```lua
ui.ring(hud, "charge", 1, { fill = "#b04030", mark = false })
```

## 3. Check it

Run the game and hold the button: the ring fills clockwise from the top with no gaps between parts, and turns the
mark's colour where it passes the sweet spot. On a phone it stays as smooth: the band is drawn in pixels, not dots.

## Good to know

- Only set the value when it changed: each change makes the ring's triangles again (cheap, but not free every frame
  for dozens of rings).
- To show and hide it with the rest of the HUD, put it inside the HUD's own box.
- C++ draws the same ring with `khy::ui::ringMesh` (khy/ui/Ring.h) into an element's `onDraw`.
