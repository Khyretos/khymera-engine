# bullet

Bullets that go through what they hit by what it is made of.

A shot flown through everything in its way at once (khy::Projectiles with the shared materials): a sheet stops
what is slower than its limit speed and slows the rest by the Recht-Ipson rule, so a pistol round goes through a
2 mm steel container wall slower each time and a BB stops. Tune it per material with materials.define
(bullet_limit, bullet_resistance, ricochet).


## bullet.fire(from, velocity, opts?) -> hits

Flies one shot and returns every wall it met, in order.

What it hits is pushed by its momentum and a breakable.plate dents. Each hit says what it is made of and how fast
the shot came in and went out.

- `from` (Vec): Where it starts
- `velocity` (Vec): m/s: its way and speed
- `opts` (table, optional): The round
- returns `hits` (table): { {pos, normal, body, material, speed, out, exit, through, ricochet, stopped, energy, depth (m in, when it stuck), dir (its way arriving)}, ... }

```lua
local hits = bullet.fire(camera.position(), camera.forward() * 360)
-- an arrow: where the last hit stuck, it stands in the target along dir, depth m deep
local shot = bullet.fire(camera.position(), camera.forward() * 60, {kind = "arrow"})
```

## bullet.made(body, id?) -> id

Says what a body is made of for bullets (a materials id), or reads it.

Breakable pieces know their own material; a body with none of its own goes by its sound material (metal is steel
plate). nil as the id forgets it.

- `body` (integer): A physics body
- `id` (string|nil, optional): A materials id such as "steel"
- returns `id` (string|nil): With one argument: its id, or nil

```lua
bullet.made(crate, "cardboard")
```
