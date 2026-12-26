# order

Orders for units and companions - move, follow, attack, fetch, sit, with formations.

Orders (khy/Orders.h, docs/COMMANDS.md): what a player tells squad mates, units or pets to do.
Each order goes to one unit, a list, or whoever is selected; a group moves in formation. The
hooks Ordered and OrderDone follow every order, from the player, a script or a node graph. Up
to 256 units in one order.


## order.attack(units?, target) -> ok

Units go for a target.

They pick their own way to fight it.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `target` (Thing): The target
- returns `ok` (boolean): The order was valid and given

## order.current(unit) -> order

What a unit was told to do ("move", "sit"...), or nil with no order.

Its order now, not the queued ones.
- `unit` (Thing): Who
- returns `order` (string|nil): The order's name

## order.done(unit, ok?) -> had

Ends a unit's order (for units a script moves); the next queued one starts.

The OrderDone hook gets ok. Returns false if it had no order.
- `unit` (Thing): Who
- `ok` (boolean, optional): It worked (default true)
- returns `had` (boolean): It had an order

## order.drop(units?) -> ok

Units let go of what they carry.

Where they stand.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- returns `ok` (boolean): The order was valid and given

## order.fetch(units?, thing) -> ok

Units bring a thing back to the player.

The thing must be something they can carry.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `thing` (Thing): What to bring
- returns `ok` (boolean): The order was valid and given

```lua
order.fetch(dog, ball)
```

## order.focus(units?, target) -> ok

Everyone on one target and nothing else until it is down.

Unlike attack, they ignore other threats meanwhile.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `target` (Thing): The target
- returns `ok` (boolean): The order was valid and given

## order.follow(units?, leader?) -> ok

Units stay with someone (the player if nobody is given), never in their way.

They keep a little distance and spread around the leader.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `leader` (Thing, optional): Default the player
- returns `ok` (boolean): The order was valid and given

```lua
order.follow(dog)
```

## order.free(units?) -> ok

No more orders - units do what they like.

Their queued orders go too.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- returns `ok` (boolean): The order was valid and given

## order.give(units?, name, target?, pos?) -> ok, why

Gives any order by name, the game's own too ("defend"); its brain reads order.current.

A name in the game's data/orders.json is the game's own order, even one spelled like a
built-in ("fetch"): the engine only keeps it on the board and fires Ordered and OrderDone.
Any other built-in name ("attack", "move") gives that order with its own needs; any other
name is the game's own too. Names: letters, digits, _ - . with a letter first. Returns
false and why when the order can't be given.

- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `name` (string): The order's name
- `target` (Thing, optional): Who or what it is about
- `pos` (Vec, optional): Where
- returns `ok` (boolean): The order was valid and given
- returns `why` (string|nil): Why not

```lua
order.give(buddy, "defend", nil, Vec(4, 0, 9))
```

## order.info(name) -> info

One order's word, status, icon and picture from data/orders.json, or nil.

The same fields as a menu entry, from "orders" only (no menu's own words).
- `name` (string): The order's name
- returns `info` (table|nil): {order, word, status, icon, picture, soon}

```lua
local o = order.info("defend"); print(o and o.word)
```

## order.menu(name) -> entries

A menu's orders from data/orders.json, with their words and icons, in order.

Each entry: order, word, status, icon, picture (left out when not set) and soon (greyed
out, not given). An entry's own fields win over its order's. Empty for a menu that isn't
there. The game's data/orders.json is read again within a second of a save, so call it
when the menu opens rather than once.

- `name` (string): The menu's name in data/orders.json
- returns `entries` (table): { {order, word, status, icon, picture, soon}, ... }

```lua
for _, e in ipairs(order.menu("buddy")) do print(e.order, e.word) end
```

## order.move(units?, pos, formation?) -> ok

Sends units to a place; a group spreads out there in a formation.

Formations: "wedge" (default), "line", "column", "circle".
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `pos` (Vec): Where
- `formation` (string, optional): Default "wedge"
- returns `ok` (boolean): The order was valid and given

```lua
order.move(order.selected(), Vec(10, 0, 4), "line")
```

## order.pet(units?) -> ok

The player pets them - they stand still and enjoy it.

For pets and companions.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- returns `ok` (boolean): The order was valid and given

## order.player() -> player

The player, who gives the orders.

Orders a script gives count as the player's.
- returns `player` (Thing|nil): The player

## order.regroup(units?, pos?) -> ok

Units gather round the player (or a place).

Then they stay there.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `pos` (Vec, optional): Where (default the player)
- returns `ok` (boolean): The order was valid and given

## order.selected() -> units

Everyone the player has selected now.

The default for every order's units.
- returns `units` (Thing[]): The selected things

## order.sit(units?) -> ok

Units sit down.

Until they get another order.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- returns `ok` (boolean): The order was valid and given

## order.stay(units?, pos?) -> ok

Units hold where they are (or go to a place and stay), and defend it.

Without a place, where each one stands now.
- `units` (Thing|Thing[], optional): One unit or a list (default: whoever is selected)
- `pos` (Vec, optional): Where to hold
- returns `ok` (boolean): The order was valid and given

## order.target(unit) -> target

Who or what a unit's order is about, or nil.

The leader, target or thing of its order now.
- `unit` (Thing): Who
- returns `target` (Thing|nil): The target
