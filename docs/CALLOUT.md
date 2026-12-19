# The pickup callout

What you can grab shows a **dot** on its middle, a thin **straight line** from the dot to a small
**label beside the crosshair**, and in the label its **name**, its **condition** ("26%" with a bar)
and the **key with what it does** ("F  GRAB"). It is the same in every game, drawn with RmlUi (every
build, both renderers), in Khymera's own look: a dark panel with an orange edge, the key as a cap.
The label never covers the thing it names: when the dot would be under it, the label moves off the
shortest way, staying in the view and off the crosshair.

```
   o                       dot on the thing's middle
    \
     \___ SUPPLY CRATE 26%
          [F] GRAB         label right of and below the crosshair (left when no room)
```

## Games with the shared interaction system

Add the module in `main.cpp` next to `InteractionModule` (before it):

```cpp
app.addModule<khy::CalloutModule>();
app.addModule<khy::InteractionModule>();
```

Every thing with **one** action then shows as a callout instead of the white outline and the prompt
(`InteractionModule::Settings::callout = false` brings the old look back). A thing with several actions
keeps the list. `Interactable::condition` (0..1) and `Interactable::detail` ("x30", "12 kg") fill the label.
khy_demo (games/showcase) does this for items on the ground (the shooting range), cars, the plane and flowers.

## Any game, from Lua

```lua
-- every frame the thing is in reach (it fades 0.18 s after the last call)
callout.show("crate", { pos = crate.pos, name = "Supply crate", condition = 0.26, label = "Grab", input = "interact" })
callout.hide("crate")                      -- away at once
callout.look{ accent = Vec(1, 0.55, 0.12), dot = 12, gap = 50 }
```

Split screen: `cross`, `viewMin`, `viewMax` (0..1 of the window) say which half this is for, so the dot is
projected into that half and the label sits by that half's crosshair (Chaos Buddies' outline.lua does this).

## Where it is used

| Game | What shows it |
|---|---|
| khy_demo | items, cars, plane, flowers (`ShowcaseModule::offerInteractions`) |
| Kreative Destruction | the piece you can pick up (`scripts/carry.lua`): name = material, detail = kg |
| Chaos Buddies | crates (condition = how built), items on the pad, the door, the computer (`scripts/outline.lua`) |
| Dungeon by Torchlight | the torch to take, wall torches and the brazier to light, barred doors (`scripts/dungeon.lua` prompts, task 207) |

## Files

`khy/Callout.h` (pure layout, `tests/test_callout.cpp`), `khy/modules/CalloutModule.h`,
`docs/api/lua/callout.yaml`.
