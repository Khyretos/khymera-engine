# camera

What the player sees - read the view, run cutscene paths, hold shots, shake.

The camera (docs/cookbook/cameras.md). position/target/forward/fov read what the player saw last
frame, during a cutscene the cutscene's shot. path, hold and release direct the camera in any game;
CameraDone runs when a path ends.


## camera.clear(from, to, opts?) -> eye

A camera spot from `from` toward `to` that stays off walls, poles and loose pieces.

The chase camera's own wall test, for shots a script holds: walks from `from` (the head) toward
`to` (the wanted eye) and returns the farthest point that stays `radius` off anything solid, using
one ray down the middle and `rays` more round it, so thin poles and cracks between loose pieces
stop it too. Feed the result to camera.hold.

- `from` (Vec): Where the view starts, usually the head
- `to` (Vec): Where the camera wants to be
- `opts` (table, optional): How
- returns `eye` (Vec): The safe camera spot on the line from `from` to `to`

```lua
camera.hold(camera.clear(Vec(0, 1.6, 0), Vec(0, 3, 4)), Vec(0, 1.6, 0), {blend = 0})
```

## camera.directing() -> directing

True while a path or a held shot has the camera.

Whether a cutscene (camera.path or camera.hold) is showing instead of the gameplay camera.
- returns `directing` (boolean): A cutscene has the camera

## camera.forward() -> dir

The way the camera looks, one metre long.

The unit vector from the camera toward its target (Vec(0, 0, -1) if they coincide).
- returns `dir` (Vec): Unit vector

## camera.fov() -> degrees

The camera's vertical field of view, in degrees.

The vertical field of view of what is shown.
- returns `degrees` (number): Vertical FOV

## camera.hold(pos, look?, opts?)

Holds one shot (pos looking at look) until camera.release.

Blends to a fixed shot and stays there until camera.release.
- `pos` (Vec): Where the camera is
- `look` (Vec, optional): What it looks at (default 1 m ahead along -z)
- `opts` (table, optional): How

```lua
camera.hold(Vec(0, 3, 6), Vec(0, 1, 0), {fov = 40, blend = 1})
```

## camera.path(shots, opts?) -> seconds

Flies the camera along shots ({pos, look, fov, t}); returns its length in seconds.

Plays a cutscene path through up to 256 shots, blending between them. Give every shot a t
(seconds from the start) or none, then they are spread evenly over seconds. Ends with the
CameraDone hook and a blend back to gameplay, unless loop or hold.

- `shots` (table[]): Each {pos = Vec, look = Vec, fov = degrees (0 = gameplay's), t = seconds}
- `opts` (table, optional): How it plays
- returns `seconds` (number): How long the path is

```lua
camera.path({
  {pos = Vec(-10, 6, 10), look = Vec(0, 0, 0)},
  {pos = Vec(10, 4, 10), look = Vec(0, 1, 0), fov = 35},
}, {seconds = 6})
```

## camera.position() -> pos

Where the camera was last frame.

The camera position the player saw last frame.
- returns `pos` (Vec): World position

## camera.range(metres?) -> metres

How far the camera draws, metres (10..20000, default 100); give one to set it.

The far plane. Streamed terrain and impostor forests need more; the depth buffer gets coarser the further it reaches.
- `metres` (number, optional): 10..20000
- returns `metres` (number): The range now

## camera.release(blend?)

Gives the camera back to gameplay, blending over seconds (default 0.5).

Ends a held shot or a path and blends back to the gameplay camera.
- `blend` (number, optional): Seconds

## camera.shake(strength, seconds?)

Shakes the camera; strength 0..1 (1 = a big explosion next to you).

Adds camera shake. Shakes stack up to 1. With reduced motion on (accessibility.reduceMotion) there is no shake.
- `strength` (number): 0..1
- `seconds` (number, optional): How long

```lua
camera.shake(0.6, 0.5)
```

## camera.target() -> pos

The point the camera looked at last frame.

The camera's target point the player saw last frame.
- returns `pos` (Vec): World position

## camera.toScreen(pos, view?) -> x, y

Where a world point shows on screen (0..1 across and down), nil when behind the camera.

Projects a world position through the camera the player saw last frame: x from the left edge,
y from the top, both 0..1 (outside that range is off screen). For health bars and markers over
things (the dungeon demo's sparring bars). In split screen the point goes through one view's
camera (the first, player 1's, unless `view` says) and lands inside that view's part of the
window, so a marker drawn for a player stays in their part. A view in a window of its own
(players.windows, G640) answers from x 1 up: beside the main window, where the HUD draws over it.

- `pos` (Vec): The world point
- `view` (integer, optional): Split screen: which view (1 = the first drawn, player 1's; the default). nil comes back for a view that isn't there
- returns `x` (number|nil): 0 left .. 1 right; nil when the point is behind the camera
- returns `y` (number|nil): 0 top .. 1 bottom

```lua
local x, y = camera.toScreen(Vec(0, 2, 0))
if x then print(x, y) end
```

## camera.use(inst?)

The game looks from a placed model (a scene camera) until camera.use(nil).

A camera made with + Add, or any placed model (its "view" part when it has one); the editor's
"The game looks from here" does the same. A cutscene (camera.path, camera.hold) still wins while it plays.

- `inst` (InstanceId|string|nil, optional): The model, its name, or nil for the game's own camera

```lua
camera.use("Door camera")
```

## camera.using() -> inst

The model the game looks from (a scene camera), or nil.

Set by camera.use or the editor's "The game looks from here".
- returns `inst` (InstanceId|nil): The model, nil for the game's own camera
