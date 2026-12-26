# sign

Signs in the world - a title and a line of text hanging at a point, facing the camera.

A sign (khy/WorldSigns.h, docs/MATERIALS.md "Signs") hangs a title and a line of text at a point in the
scene. It faces the camera, fades out past 70% of its reach and shows on the players' UI in every build,
under the menus; the 24 nearest show at once. A script can place 64; they go when the script reloads.


## sign.add(sign) -> id

Hangs a sign at a point; returns its id.

Only the script that placed a sign can change or remove it.
- `sign` (table): {pos, title, text, reach, icon, iconFont, style, overBody}
- returns `id` (integer): For the other sign functions

```lua
local m = materials.get("brick")
local id = sign.add{ pos = Vec(0, 2.6, -5), title = m.label, text = m.sign }
```

## sign.clearBody(pos?, height?, radius?)

Keeps signs off a body (the player), so a sign in front of the camera never hides them.

A body standing at pos, height tall and radius round: a sign whose box on the screen covers it fades by how much
of the sign lies over it, down to 15%. It is the same for every script. Call it as the body moves; left out, signs
go over anything again.

- `pos` (Vec, optional): Where the body stands (its feet)
- `height` (number, optional): How tall, m (1.8)
- `radius` (number, optional): How far round, m (0.35)

```lua
sign.clearBody(player.position(), 1.8, 0.35)
```

## sign.clearSides(left?, right?) -> left, right

Keeps signs out of bands at the left and right screen edges, for HUD columns there.

Shares of the screen's width (0 to 0.4 each): a sign by an edge is pushed in past the band, whole, so it still
shows which way its thing is. One too wide for the space between the bands keeps only to the screen. It is the
same for every script. 0, 0, the default, keeps signs only on the screen. Left out, it only answers.

- `left` (number, optional): The left band's width as a share of the screen's, 0 to 0.4
- `right` (number, optional): The right band's, 0 to 0.4
- returns `left` (number): The left band now
- returns `right` (number): The right band now

```lua
sign.clearSides(0.1, 0)
```

## sign.clearTop(share?) -> share

Keeps signs out of a band at the top of the screen, so the game's top HUD stays readable.

A share of the screen's height (0 to 0.5) no sign shows in: a sign that reaches into it fades out, all of it gone
once it is wholly inside. It is the same for every script. 0, the default, lets signs go anywhere. Left out, it
only answers.

- `share` (number, optional): The band's height as a share of the screen's, 0 to 0.5
- returns `share` (number): The band now

```lua
sign.clearTop(0.2)
```

## sign.count() -> n

How many signs this script has placed.

Signs placed by other scripts are not counted.
- returns `n` (integer): Signs of this script

```lua
print(sign.count())
```

## sign.move(id, pos)

Moves a sign to another point.

It keeps what it says and its reach.
- `id` (integer): From sign.add
- `pos` (Vec): Where it hangs now

```lua
sign.move(id, Vec(0, 3, -5))
```

## sign.remove(id)

Takes a sign away.

The id is no use after this.
- `id` (integer): From sign.add

```lua
sign.remove(id)
```

## sign.set(id, fields)

Changes some of a sign's fields.

Only the fields given change; the others stay. Same fields as sign.add, without pos (sign.move moves it).
- `id` (integer): From sign.add
- `fields` (table): {title, text, icon, iconFont, style, reach, overBody}

```lua
sign.set(id, { icon = "\239\138\146", style = "bare" })
```

## sign.text(id, title, text?)

Changes what a sign says.

Leave out the text to show the title alone.
- `id` (integer): From sign.add
- `title` (string): The big line
- `text` (string, optional): The line under it

```lua
sign.text(id, "Brick", "Cracked")
```
