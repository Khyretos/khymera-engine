# 2D games

The engine draws 2D over everything else: a whole 2D game, or a 2D layer
over a 3D one (a minimap, a card table, a side-scrolling bonus level).
Tilemaps, sprites from Aseprite, Tiled and LDtk levels, a platformer
character and Box2D's rigid bodies are all in `twod.*`
([2D games](../TWO_D.md)).

## Knock the tower down

A tower of crates on a hill and a cannon: **B** fires a stone. The crates
tumble, roll and settle, and every hard knock is counted.

![A tower of crates and a cannon](media/tower.jpg)

```lua title="tower.lua"
--8<-- "docs/cookbook/recipes/tower.lua"
```

[Download tower.lua](recipes/tower.lua){ .md-button }

- `twod.background` paints over the 3D view, and `twod.camera(x, y, height)`
  says what the screen shows: 13 units top to bottom here, the width
  following the window.
- `twod.rigid` bodies are moved by Box2D: `kind = "static"` for the ground
  and the hill, dynamic (the default) for the crates and the stone.
  `bullet = true` keeps a fast stone from passing through a crate between
  two steps.
- `twod.contacts()` lists the bodies that started touching this tick, with
  how hard they met: the place for a sound, a spark or damage.
- Flat colours are for trying a game out. For art, `twod.sprite{atlas =
  ..., rigid = id}` draws a picture that follows a body and turns with it;
  images go in the game's folder ([2D games](../TWO_D.md), "Art").
