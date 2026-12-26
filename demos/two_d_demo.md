# The cave: a 2D night scene in Lua

A small scene that shows the 2D toolkit (docs/TWO_D.md) working together,
written only in Lua with no C++:

- a level drawn in Tiled (`scripts/cave.tmj`), with 45-degree ramps, a
  one-way plank and objects that place the hero, the lamps and a crate
  stack;
- a hero (`twod.body`) who walks up and down the ramps by himself, or by
  you;
- crates and a ball on Box2D (`twod.rigid`), a seesaw on a hinge and a
  lamp swinging on a rope;
- lamps that light every pixel through normal maps, and cast shadows from
  the walls, the crates and the ball;
- a way out: climb the crates, cross the pit and press E at the lit door
  on the far right for the win screen (E again starts over);
- a camera kept inside the cave (`twod.bounds`), whatever the window's
  shape.

## Run it

```sh
cd build/bin
KHY_SCRIPTS_DIR=<repo>/demos/two_d_demo/scripts KHY_SKIP_INTRO=1 ./games/starter_game
```

| Action | Keyboard | Controller |
|---|---|---|
| Walk | A / D | d-pad left / right |
| Jump | Space | A |
| Go through the door | E | X |

Leave the controls for a second and he walks by himself again.

## The art

`make_art.py` draws every image here (bricks, ramps, plank, crate, ball,
the hero's two frames) and their normal maps from height maps, so the art
is original (CC0) and can be remade or changed: `python3 make_art.py`.
