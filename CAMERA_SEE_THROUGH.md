# Camera see-through

When the third-person camera ends up behind a wall, the wall is hidden round the player instead of the camera
moving. This was Kees's call on 2026-11-25: the camera never moves on its own.

## What is hidden

A game turns it on with `khy::CameraRig::Settings::seeThrough` or Lua `player.seeThrough(true [, share])`.
It is **off by default**. Chaos Buddies turns it on.

When it is on, a pixel is hidden only if all of these hold:

- it is world geometry: a wall, a roof or a heap of rubble;
- it is nearer the camera than the player, by more than 0.5 m along the view;
- it is above the player's shins, so the ground under the camera stays;
- it is inside a circle round the player on the screen that covers `share` of the screen.

In split screen each view cuts away the walls in front of its own player (G614): `Application::View::cutout` names
the view's player (its `Lighting::cutouts` index, `PlayerModule::inputPlayer`; the template's `LocalPlayersModule`
sets it). A view that names nobody, such as a picture-in-picture, uses the player nearest its camera. Before, every
view took the nearest player's circle, so a friend standing near your camera got the hole in your view.
`KHY_VIEW_CUTOUT=nearest` brings that old choice back for before/after films;
`tools/split_cutout/record_g614.sh` films four players behind a walled square both ways.

`share` is 0.8 by default (Kees 2026-11-26: "if the wall suddenly occupies 100% of the screen, you need to
restore 80% of the visibility"). The circle's rim fades smoothly, so its edge is soft.

Outside the circle, the rest of the wall in the way is half see-through (Kees 2026-11-26 12:24: "the center is
completely transparent ... the rest that is still visible to be 50% transparent"): `CameraRig::Settings::cutoutOutside`
0.5, Lua `player.seeThrough(on, share, layers, outside)`. It is still the wall, so it shows the player that the camera
is in a wall.

## How it is drawn: real alpha blending (Kees 2026-11-26 14:11)

A dithered wall (a 4x4 screen-door pattern, then MSAA sample masks) showed squares: FSR upscales the pattern into
blocks, and without MSAA there is nothing to smooth it. Now a script body on a see-through layer is drawn twice:

- the opaque pass leaves out every pixel the see-through touches at all (`cameraCutoutCover < kCutoutOpaque`);
- the translucent pass (`DynamicMeshRenderer::drawSeeThroughFade`, `see_through_fade.frag`) draws only those pixels,
  lit as usual, with alpha = how much of the wall stays (0 in the circle, 0.5 outside, a smooth ramp between). It
  blends after the opaque scene, does not write depth and keeps the target's alpha.

So it is a true blend: it looks the same with FSR on or off and with MSAA on or off. Model copies (`model_main.glsl`)
still use the sample-mask path.
Only what is on the layers and nearer the camera than the player is affected; walls beside or behind the player stay
solid.

## What is never hidden

- **Characters.** Every skinned model and every crowd member.
- **What a character holds.** Use `ModelModule::setSeeThrough(instance, false)`; Chaos Buddies does this for held items.
- **Anything at or behind the player.**

The draw carries a mark in its LOD keep range (`khy::lodKeepNoCutout`, keep.y + 4), and `model_main.glsl` skips
the test for it.

## Why it changed (2026-11-26)

The first version hid everything in a cone round the player's middle, characters included, and it was on in
every game that uses the shared player module. In the dungeon, a fighter's arm vanished where it crossed the torso.

## Sources

- The usual third-person occluder fade: hide what lies between the camera and the character, in a screen circle
  round it. See for example
  https://forums.unrealengine.com/t/properly-hide-parts-of-objects-between-camera-and-character/501612.
  Written here from that idea; no code taken.
- The sample-mask path for model copies is screen-door transparency: Mulder, Groen and van Wijk, "Pixel masks for
  screen-door transparency", IEEE Visualization 1998, https://ir.cwi.nl/pub/4637.
- The blended pass is ordinary "over" compositing: Porter and Duff, "Compositing Digital Images", SIGGRAPH 1984,
  https://doi.org/10.1145/800031.808606.

## Layers (Kees 2026-11-26)

"The wall is on layer 5, so everything that is in between the camera and the character and is layer 5 could have the
mask applied." Only things on the see-through's collision layers may be hidden; everything else never is, so floors,
props and characters are left out by construction.

- The layers are the project's collision layers (game.json "collisionLayers", the editor's "on layer / collides with"
  picker). `player.seeThrough(true, 0.8, physics.layer("Walls"))` names them, or `physics.seeThroughLayers()` takes the layers ticked on the editor's Camera page (See through, game.json "seeThroughLayers"; none ticked: 0, nothing cut); `CameraRig::Settings::seeThroughLayers`.
- What carries a layer: a script body (`physics.box{layers = ...}`, `physics.setLayer`), a breakable
  (`breakable.structure{layers = ...}`, `breakable.setLayers`) and a prefab copy (its prefab's layers;
  `ModelModule::setLayers`). A model spawned without a layer is on none: never hidden.
- Whether a thing may be hidden is one check per draw on the CPU (its layers and the see-through's). The marked draws
  still test each pixel for "between the camera and the player, inside the circle", or a wall far behind you would
  vanish too.
- Chaos Buddies: game.json has the layers "Default" and "Walls"; arena.lua puts its tall blocks and its bases on
  "Walls" and turns the see-through on for that layer.
