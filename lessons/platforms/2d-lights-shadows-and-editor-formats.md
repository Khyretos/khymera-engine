---
id: platforms/2d-lights-shadows-and-editor-formats
title: 2D lights, shadows, and reading level and sprite editors' files
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [F19]
tags: [2d, normal maps, lights, tiled, aseprite]
what: Per-pixel 2D lights with normal maps and soft shadows, and loading level and sprite editor formats.
why: 2D games need lighting and their artists' tools to work out of the box.
how: "See the body: light per pixel with normal maps, cast shadows from occluders, read the editors' own file formats."
source: thread lesson file lessons/2d-lights-shadows-and-editor-formats.md
---

## The lesson as written by its thread

### 1. Per-pixel 2D lights with normal maps
- Move the light sum from the CPU (per quad corner) to the fragment shader. Lights go in a uniform block (`vec4 ambient`, w = count, then three vec4 per light), up to 64; when there are more, keep the 64 nearest the view.
- A normal map is tangent space with green up. The shader needs the image's right and up in the world for each quad, because sprites turn and flip. Work them out from the quad's corners and their (a, b) in the cell (`ScriptTwoD::textureAxes`), and pass them as one vec4 per vertex.
- Make a flat normal light a pixel exactly as a sprite without a normal map: `w *= max(dot(n, L), 0) / max(L.z, 0.25)`. Then games can add normal maps to some atlases and not others.
- Keep a CPU mirror of the shader (`Light2D::lightAt(at, normal)`) and test it: flat, facing the light, facing away.

### 2. 2D shadows the way Godot does them
- For each shadowed light, store a table of 512 distances, one per direction, to the first occluder edge (or the radius). A pixel is lit when it is no farther than that.
- Build the table from line segments: the merged solid-tile boxes (cache them by map version), rigid-body outlines, and script occluders. For each segment, loop only over the directions it covers, the short way round.
- Blend between the two nearest directions for a soft edge. Let light reach `shadowDepth` (0.4) into the occluder, or the lit face of a wall turns black.
- Upload the tables as a storage buffer next to the light block, and test the angle wrap at pi.

### 3. Colours from editors are sRGB
Tiled's background and tints, and LDtk's level colour, are sRGB. If you hand them to a linear pipeline unchanged, the background draws as light grey. Convert them with `srgbToLinear`, and say in the docs that every `twod` colour is linear.

### 4. Reading someone else's file format safely
- LDtk: use the documented JSON (`nlohmann::json`, parsed with exceptions off). List layers bottom first, because LDtk lists the top one first. IntGrid values collide, their names say how, and the drawn tile maps must NOT collide. A missing `collides = false` made the hero land on decor.
- Aseprite: cute_aseprite asserts on bad input, so a broken mod file would crash the game. Write your own reader on a `Reader` whose every read checks the bounds and reports failure.
  - Test it by cutting a good file at every length, and by flipping random bytes 3000 times.
  - Check it against the editor's own sample files locally, but don't commit those files: they are not FOSS.
- `std::vector<T> v(size_t(n));` inside a function is a function declaration (the most vexing parse). Write `static_cast<size_t>(n)`.

### 5. A "stuck" hero on lavapipe
On the software GPU, 250 frames is only about 3 game seconds. Log the position from Lua every quarter second (`print` goes to the engine log) before you chase a physics bug. Here there was no bug.

Tested: `khy_tests --gtest_filter='TwoD*:ScriptTwoD*:*Tiled*:*Ldtk*:Aseprite*:Rigid*'` passes 68 of 68. The cave demo renders in starter_game under Xvfb and lavapipe.

From the thread lesson file lessons/2d-lights-shadows-and-editor-formats.md.
