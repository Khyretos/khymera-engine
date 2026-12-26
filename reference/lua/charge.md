# charge

A hold-to-charge strike - the wind-up, the sweet spot, and a force and reach that grow with the charge.

The engine's charged strike (khy/ChargedStrike.h, Kees 2026-11-28): hold a button to charge, let go to strike.
The longer it is held (up to max_s) the further the arm or tool winds back (windBack, for player.windup) and the
harder the hit: force and radius grow from their min to their max. Letting go inside the sweet spot (a band near
the top of the charge, until sweet_over_s past full) multiplies the damage by sweet_bonus. Shared by Chaos
Buddies' slap and Kreative Destruction's hammers; the numbers are each item's "charge" block in its data. One
charge per key (a player's slap: "p1:slap"). The meter is the game's own UI; this is only the numbers.


## charge.cancel(key)

Drops a charge without striking (knocked out, the item changed).

The next held frame starts a new charge.
- `key` (string): Which charge

```lua
charge.cancel("p1:slap")
```

## charge.state(key) -> state

The charge's state without a step; nil for a key never updated.

The same table as charge.update, for a meter.
- `key` (string): Which charge
- returns `state` (table): As charge.update's, or nil

```lua
local cs = charge.state("p1:slap")
```

## charge.update(key, dt, held, settings?) -> state

One frame of a charge; returns its state (released is true on the frame it is let go).

Call it every frame with whether the button is held. settings (an item's "charge" block) is read when given;
fields left out keep their value. The state's released, tap, sweet, force, radius and damage on the release
frame are the strike's numbers: force, radius and damage are shares of the item's own (multiply them in).

- `key` (string): Which charge ("p1:slap")
- `dt` (number): Seconds since the last frame
- `held` (boolean): The button is held
- `settings` (table, optional): The charge block
- returns `state` (table): {charging, held (s), charge 0..1, sweet, windBack 0..1, released, tap, force, radius, damage}

```lua
local cs = charge.update("p1:slap", dt, input.held("cb_slap"), items.slap.charge)
if cs.released then push = 11 * cs.force end
```
