# callout

The pickup callout - a dot on a thing, a line to a label beside the crosshair with its name, condition and key.

What you can grab shows a dot on its middle, a thin straight line from the dot to a small label beside the
crosshair, and in the label its name, how good a shape it is in and the key with its action ("F GRAB";
khy/modules/CalloutModule.h, docs/CALLOUT.md). Call callout.show every frame the thing is in reach; it fades
a moment after you stop. Games with the shared interaction system get it for any thing with one action when the
CalloutModule is added in main.cpp.


## callout.hide(key)

Takes a callout away at once.

Without it a callout goes by itself a moment after the last show.
- `key` (string): The key given to show

## callout.look(settings?) -> enabled

Tunes the callout's look; every field is optional.

accent (Vec, the label's edge and the dot's core), line (Vec, the line and the dot's ring), lineWidth and dot
(px at 1080p), gap (px between the crosshair and the label), hold (seconds it stays after the last show),
upper (name in capitals), enabled.

- `settings` (table, optional): {accent = Vec(1, 0.55, 0.12), dot = 12}
- returns `enabled` (boolean): The callout is on

## callout.show(key, opts) -> ok, why

Shows the callout for a thing in reach; call it every frame.

The label sits right and below the crosshair (left when there is no room); the line runs from the dot to
its near edge. cross, viewMin and viewMax (x, y as 0..1 of the window) move the crosshair and the view for
a split screen's half. nil and why when the game has no CalloutModule.

- `key` (string): Which callout (one per thing; the nearest to the crosshair show, at most three)
- `opts` (table): The callout
- returns `ok` (boolean|nil): Shown; nil when the game has no CalloutModule
- returns `why` (string): Why not, when ok is nil

```lua
callout.show("crate", { pos = crate.pos, name = "Supply crate", condition = 0.26, label = "Grab" })
```
