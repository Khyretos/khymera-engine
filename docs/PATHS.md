# Paths and roads drawn as curves (G781)

A road, a dirt track or a pavement is drawn in the editor as a curve over the scene, then baked into a road model that
lies on the ground with its own collider. The road is scene content like anything placed by hand: it is selected,
moved, hidden and deleted in the Scene tree and kept by Save. Only terrain comes from scripts (Kees 19 Dec); a script
never makes a road. Scripts can read the paths the editor drew (a car that follows the road, a camera on a rail).

Code: `khy/Spline.h` (engine/src/Spline.cpp), the editor's Paths panel (engine/src/modules/EditorPathsUi.cpp), the Lua
table `spline` (engine/src/ScriptSpline.cpp, docs/api/lua/spline.yaml). Test: tests/test_spline.cpp.

## Drawing a path

- **View > Paths**, then **+ New path**, or right-click the ground (or the terrain) in the scene view > **Start a path
  here**.
- While **Add points** is on, every click on the ground adds a point: at the end of the path, or, near the line, in
  between two points (the curve keeps its shape). With the first point picked the path grows from that end. **Esc**
  stops adding.
- Click a point to pick it, and drag it: it follows the ground. The scene's move handle moves it too (also up and down).
- The picked point shows two cyan knobs, its curve handles: drag one to bend the curve (the point stops being
  **Smooth**; tick Smooth again to put the handles back). The yellow knob is its width: drag it out or in.
- **Del** deletes the picked point. Every change is one undo step (Ctrl+Z).
- The panel: the paths of the open scene with their points, length and whether they are baked; the picked path's
  name, **Loop** (back to its first point), **Width (every point)**; the picked point's place, width and Smooth.

## The road it makes

The **Road** section of the panel: **Kind** (road: dark asphalt; path: a narrow dirt track; pavement: light slabs a
kerb's height up), **Colour**, **Picture** (a .png in the game's folder laid along it, repeating every **Repeat every**
metres), **Above the ground** (no flicker with the ground under it), **Edge depth** (its sides reach down this far, so
it meets sloping ground with no gap), **Lie on the ground** (each bit of the road on what stands still under it, looked
for from just above the curve, so a roof or a tree above is not taken for the ground).

**Bake road** writes `paths/<scene>_<path>.obj` (and its .mtl) in the game's folder and places it in the scene as a
model named `Road <path>`, solid with its exact shape (an Exact body in interactions.json). Baking again swaps the
scene's road for the new one. One undo step. Save (Ctrl+S) keeps the road with the scene.

**Level the ground** (needs `terrain.create` land) flattens the land under the path, across its width and half a metre
more, to the heights of its points: a terrain edit, one undo step, kept by Save as any terrain brush stroke. Bake road
again after it so the road lies on the levelled land.

## Where the paths are kept

Beside the scene, not in it: `paths/<scene>.paths.json`, and for the game's own world (no scene open)
`paths/_world.paths.json` (a scene's `.kkb` twin is made by flatc, which the cloud threads cannot run; the lightmaps
are kept beside the scene for the same reason). Save (Ctrl+S) writes them with the scene; the panel's Save writes only
them. Opening another scene reads its paths; Save Scene As takes the paths along to the new scene. A file that does
not read is left alone (Save refuses to write over it) and the panel says why.

```json
{
  "format": "khy-paths-1",
  "paths": [
    { "name": "Main street", "closed": false,
      "look": { "preset": "road", "colour": [0.17, 0.17, 0.19], "thickness": 0.25, "lift": 0.04, "uvMetres": 4, "followGround": true },
      "points": [ { "at": [0, 0, 0], "width": 7 }, { "at": [30, 0.4, 2], "width": 7, "handle": [8, 0, 3] } ],
      "baked": "editor#12" }
  ]
}
```

A point with `handle` has its own curve handle (out of the point; the handle in is its mirror); one without is smooth.

## The curve

Points are joined by cubic curves. A smooth point's handles point from the point before it to the point after it, a
third of the way to each neighbour; an open path's ends run straight at the next point. Samples (`Spline::sample`) are
about the asked spacing apart, with the distance along the curve; widths blend smoothly between points.

The racing game's track maths (centripetal Catmull-Rom through points, games/racing/src/Track.cpp) is the engine's
`catmullRomThrough` now; the test checks it gives exactly the points Track made before.

## Lua

```lua
local line = spline.sample({ Vec(0, 0, 0), Vec(20, 0, 5), Vec(40, 0, 0) }, { spacing = 2 }) -- {Vec...}
local metres = spline.length({ Vec(0, 0, 0), Vec(20, 0, 5) })
for _, name in ipairs(spline.paths()) do print(name) end
local road = spline.path("Main street", 1) -- {name, closed, length, points, widths, line, along, distances} or nil
```

## Proof runs

`KHY_EDITOR_PATHS_STEP=show,new,add:<x> <y> <z>,...,width:<m>,loop,bake,level,save,pick:<n>`: one step every 60
frames once the game's scripts are up. `add` puts the point on what stands under x z. Only on a scratch copy of a game:
`save` saves the scene as Ctrl+S does.

## Not yet

Streams, retaining walls, lamps and fences spaced along a path, path tags for AI, and junctions where two roads meet
are later patches (G781 steps 3+). A road follows the ground but does not cut into it: Level the ground does that as a
terrain edit. The road's undo after baking over an earlier one brings the earlier copy back with the new mesh (the file
was written over), as the Level panel's Bake into scene does.
