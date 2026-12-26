# Interaction: using things in the world

One system for every 3D game and demo (task 208, `khy::InteractionModule`,
`khy/Interactables.h`). Walk up to something you can use and:

1. it gets a **white outline** (the screen outline of its box, a soft halo,
   breathing a little);
2. low in the middle of the screen, the **prompt** says the button and what
   it does: `E Pick up the lantern`, `E Light the brazier`, `F Drive the
   red hatchback`. The button picture follows the device you use (keyboard,
   Xbox, PlayStation, Switch, touch: [INPUT.md](INPUT.md#button-prompts));
3. a thing with **several actions** (a chair: Sit, Pick up) shows them as a
   short list under its name. The mouse wheel or the d-pad up / down moves
   the choice, the button does the chosen one. While the list shows, the
   wheel and the d-pad don't zoom the camera;
4. the press is an **event**: the thing's owner is called back with the
   action's id (`"sit"`, `"pickup"`, `"light"`).

Nothing is prompted for something out of reach, and nothing while a menu,
the bag or a vehicle is open.

## Which thing has the focus

khy_demo's pickup rule, for everything: the thing must be within `reach`
(1.8 m) of the feet **sideways to its box** (a long car counts from its
side), its box at most `above` (1.6 m) above or `below` (1.4 m) below the
feet, and in front of you rather than behind (anything closer than 0.45 m
counts in any direction). Of those, the nearest wins, with being faced worth
up to 0.6 m. A higher `priority` wins over any nearer lower one (a script's
start button over the crates round it). The focus stays on what has it until
another is 0.25 m better, so two things side by side don't flicker. All of it
is `Interactables::Tuning`.

## In C++

```cpp
auto& inter = app.addModule<khy::InteractionModule>();
inter.setPlayerSource([&](khy::Interactables::Player& p) { p.feet = feet(); p.facing = facing(); return true; });
inter.addBlocker([&] { return bagOpen; });

khy::Interactable chair;
chair.name = "chair";
chair.world = transform;                 // the box's space
chair.center = { 0, 0.45f, 0 };
chair.half = { 0.3f, 0.45f, 0.3f };
chair.actions = khy::actionsForTags({ "sittable", "pickup" }); // Sit, Pick up
chair.onAction = [](const khy::Interactable&, const khy::InteractAction& a) { /* a.id == "sit" ... */ };
int id = inter.things().add(chair);
```

Things that move or that the game finds itself each frame are **offered**:
`inter.things().offer("item", thing)` every frame it is there (same key =
same thing; it goes a frame after the last offer). khy_demo offers its
items, cars, the plane and flowers this way (`ShowcaseModule::offerInteractions`),
with `inReach = true` because its own reach tests already chose them. Each
action names the input that does it (`input = "pickup"` is F / X there;
the default is `interact`, E / Y). `events()` lists this frame's presses
and `focused()` / `promptPlain()` say what shows. The starter player
(`games/template`) gives the module its feet by itself.

## In Lua

```lua
local lantern = interact.add { inst = lanternModel, name = "lantern", actions = { "Pick up" },
                               on = function(id, action) takeLantern() end }
interact.set(lantern, { enabled = false })        -- held: nothing to pick up
local brazier = interact.add { pos = bowl, size = Vec(0.9, 0.6, 0.9), name = "brazier",
                               actions = { { id = "light", label = "Light the brazier" } }, on = lightIt }
local id, action, name = interact.focus()         -- what the player would use now
interact.look { width = 3, glow = 0, debug = true } -- the look, tuned
```

`interact.add{}` fields: `inst` (a model: its box follows it) or `pos`,
`size` (the box, m), `center`, `grow` (m round a model's box), `name`,
`actions` (labels, or `{id, label, input, enabled}`; left out with an
`inst`, the model's tags in `interactions.json` give them), `reach`,
`above`, `below`, `priority`, `enabled`, `outline`, `on`. Every
`button.add` button goes through the same system.

## The look, tunable

`InteractionModule::Settings` / `interact.look{}`: `color` + `alpha`
(white, 0.95), `width` (2.2 px at 1080p), `glow` (7 px) and `glowAlpha`
(0.22), `pulse` (0.18) and `pulseSpeed` (0.8 Hz), `pad` (3 px),
`bottom` (the prompt at 0.30 of the screen from the bottom), `rows` (5),
`outline`, `prompt` (off: the game draws its own from `focused()`).
It is UI drawing: no extra 3D pass, nothing to cost frames.

## The debug view

`KHY_INTERACT_DEBUG=1` (or `interact.look{debug = true}`) outlines every
interactable within 12 m in grey with its name and whether it is in reach;
the focused one stays white. The log says each focus change
(`interact: focus 'lantern' (1 action)`) and each press.

## The mouse back on screen

`F6` (the `cursor.free` action, every game, rebindable under Controls >
Menus) lets go of a grabbed mouse so menus and panels are reachable; the
mouse then neither turns the camera nor shoots. `F6` again, a click in the
game view (not on a menu), any controller button or the game grabbing the
mouse itself takes it back, and that click is not a shot
([INPUT.md](INPUT.md#free-the-mouse)).

## Not yet

- Shipping builds (`KHY_SHIPPING`) hide ImGui, which draws the outline:
  there it needs a 3D outline pass of the mesh.
- The outline follows the thing's box, not the mesh's silhouette.
