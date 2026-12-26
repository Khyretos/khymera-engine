# portal

Light portals - windows that let the sky's light into a room (ENG-F17).

Light portals (khy/LightPortals.h). A portal is a rectangle in a window or skylight; inside
its room box the sky's ambient light comes only through portals (plus a little leak), so a
room is dim except where a window sees the sky. At most 8 portals in all.


## portal.add(opts) -> id, reason

Adds a window that lets the sky into a room box; returns its id, or nil and why.

Places a portal. Its height runs along the world's up (a window) unless the normal points up or down (a skylight), then along z.
- `opts` (table): The portal
- returns `id` (integer|nil): For portal.remove
- returns `reason` (string|nil): When every portal is in use

```lua
portal.add{pos = Vec(0, 1.5, -4), normal = Vec(0, 0, 1), width = 1.2, height = 1.4,
           room = {min = Vec(-4, 0, -4), max = Vec(4, 3, 4)}}
```

## portal.leak(share?) -> share

The share of the open sky's light left inside portal rooms, 0..1 (default 0.15).

How much of the open sky's ambient light is left inside a portal room anyway (the light bouncing about it). Reads it without an argument.
- `share` (number, optional): 0..1
- returns `share` (number): The value now

## portal.remove(id)

Removes a portal this script placed.

Takes a portal away. Only the script that placed it can remove it.
- `id` (integer): From portal.add
