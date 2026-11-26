# Camera see-through

When the third-person camera ends up behind a wall, the wall is hidden round the player instead of the camera
moving. This was Kees's call on 2026-11-25: the camera never moves on its own.

## What is hidden

A game turns it on with `kke::CameraRig::Settings::seeThrough` or Lua `player.seeThrough(true [, share])`.
It is **off by default**. Chaos Buddies turns it on.

When it is on, a pixel is hidden only if all of these hold:

- it is world geometry: a wall, a roof or a heap of rubble;
- it is nearer the camera than the player, by more than 0.5 m along the view;
- it is above the player's shins, so the ground under the camera stays;
- it is inside a circle round the player on the screen that covers `share` of the screen.

`share` is 0.8 by default (Kees 2026-11-26: "if the wall suddenly occupies 100% of the screen, you need to
restore 80% of the visibility"). The circle's rim is dithered, so its edge is soft. The wall left at the
screen's corners shows the player that the camera is in a wall.

## What is never hidden

- **Characters.** Every skinned model and every crowd member.
- **What a character holds.** Use `ModelModule::setSeeThrough(instance, false)`; Chaos Buddies does this for held items.
- **Anything at or behind the player.**

The draw carries a mark in its LOD keep range (`kke::lodKeepNoCutout`, keep.y + 4), and `model_main.glsl` skips
the test for it.

## Why it changed (2026-11-26)

The first version hid everything in a cone round the player's middle, characters included, and it was on in
every game that uses the shared player module. In the dungeon, a fighter's arm vanished where it crossed the torso.

## Sources

- The usual third-person occluder fade: hide what lies between the camera and the character, in a screen circle
  round it. See for example
  https://forums.unrealengine.com/t/properly-hide-parts-of-objects-between-camera-and-character/501612.
  Written here from that idea; no code taken.
- The dithered edge is screen-door transparency: Mulder, Groen and van Wijk, "Pixel masks for screen-door
  transparency", IEEE Visualization 1998, https://ir.cwi.nl/pub/4637.

## Next

The see-through will be driven by collision layers (Kees 2026-11-26). The setting takes a list of layers
(for example "Walls"), and only things on those layers may be hidden.
