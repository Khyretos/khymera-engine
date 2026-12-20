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

The **Road** section of the panel: **Kind** (road: dark asphalt; street: the road with a 2 m pavement and a kerb each
side; path: a narrow dirt track; pavement: light slabs a kerb's height up), **Colour**, **Picture** (a .png in the game's folder laid along it, repeating every **Repeat every**
metres), **Above the ground** (no flicker with the ground under it), **Edge depth** (its sides reach down this far, so
it meets sloping ground with no gap), **Lie on the ground** (each bit of the road on what stands still under it, looked
for from just above the curve, so a roof or a tree above is not taken for the ground).

**Bake road** writes `paths/<scene>_<path>.obj` (and its .mtl) in the game's folder and places it in the scene as a
model named `Road <path>`, solid with its exact shape (an Exact body in interactions.json). Baking again swaps the
scene's road for the new one. One undo step. Save (Ctrl+S) keeps the road with the scene.

**Pavement each side** (0: none) gives the road a raised pavement along both sides, this wide, with an upright
**Kerb height** face where it meets the road and its own **Pavement colour** (a second material in the baked model).

## Streams and retaining walls

Kind **stream** makes no mesh: the path becomes the engine's flowing water (the same water as a script's
`water.river`), as wide as the path, its surface **Water below the points** under the points' heights (0.25 m by
default), flowing from the first point to the last. The water follows the path while you draw: drag a point and the
stream moves with it; undo works the same. **Dig the bed** is a terrain edit: the land under the stream is dug **Bed
depth** (0.8 m) below the points, as wide as the water, so banks rise round it. Draw a stream down a valley's floor,
point by point, then Dig the bed. Opening the scene (in the editor or the game) fills its streams again from the paths
file. At most 16 lakes and rivers in all (scripts' and streams' together).

Kind **wall** bakes a stone retaining wall: as thick as the path is wide (choosing wall makes a road's 4 m a 0.5 m
wall), its top **Height** above the curve (above the ground with Lie on the ground), its **Footing** under the ground, a
top, two faces and closed ends. **Bake wall** places it like a road: a scene model with an exact collider. Draw it
along the edge of a levelled road on a slope to hold the high side back.

## Tags for scripts

**Tags** (words with commas between them) mark a path for scripts: `spline.paths("ai_road")` gives the names of the
paths tagged ai_road, `spline.path(name).tags` a path's tags and `.kind` its kind (road, street, path, pavement, stream,
wall). Cars that keep to the roads, guards that walk a patrol, a race line: the game's own Lua decides what a tag means.

## Where roads meet

**Bake all roads** bakes every path's road at once, each knowing the others. Where two roads meet or cross, the
narrower one gives way (of two as wide, the one later in the list): it stops at the wider road's edge and lies 1.5 cm
lower, so the two never overlap in one plane (no z-fight), and its pavement stops at the wider road's pavement. The
wider road's pavement opens where the narrower road comes in. A T-junction, a crossroads and a road crossing a path all
work the same way. Bake road alone also leaves room for the paths it meets, but bakes only the picked one: after
changing a junction, Bake all roads. One undo step for all of them.

## Props along a path

The **Along it** section places rows of any model from the Assets panel along the path: street lamps, fence posts,
bollards, trees. **+ Add a row of props** starts a row with the asset picked in Assets (**Use the picked asset** takes
another). Per row: **Every** (metres between copies), **Out from the edge** (past the road's edge and its pavement;
negative: in over the road), **First after** (metres along before the first), **Side** (both, left or right; left is on
your left walking from the first point), **Turn** (degrees from facing along the path; 90 faces the road) and **Random
turn** (up to that many degrees either way, the same every time). Each copy stands with its bottom on the ground.

**Place** puts the row in the scene as ordinary scene models named `<model> N (<path>)`: each one is picked, moved,
hidden and deleted on its own, and Save keeps them like anything placed by hand. **Place again** swaps the row's
earlier copies for new ones (a copy deleted by hand stays deleted); **Remove** takes the row's copies away. One undo
step each. The path keeps which copies its rows placed (`placed` in the paths file).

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
      "props": [ { "asset": "POLYGON_Town/SM_Prop_LightPole_01", "spacing": 14, "offset": 0.5, "startAt": 0, "side": "both",
                   "turn": 90, "randomTurn": 0, "seed": 1, "placed": ["editor#13", "editor#14"] } ],
      "baked": "editor#12" }
  ]
}
```

A street's look also has `pavement` (metres each side), `kerb` and `pavementColour`; a wall's `height`, a stream's
`depth`; a path with tags has `"tags": ["ai_road"]`. A point with `handle` has its own curve handle (out of the point; the handle in is its mirror); one without is smooth.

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
local road = spline.path("Main street", 1) -- {name, closed, tags, kind, length, points, widths, line, along, distances} or nil
for _, name in ipairs(spline.paths("ai_road")) do print("cars may drive", name) end
```

## Proof runs

`KHY_EDITOR_PATHS_STEP=show,new,add:<x> <y> <z>,...,width:<m>,loop,look:<kind>,tags:<words>,bake,bakeall,props:<asset> <every> <side>,level,save,pick:<n>`:
one step every 60 frames once the game's scripts are up. `add` puts the point on what stands under x z; `look:street`
gives the picked path the street kind; `props:` adds a row to the picked path and places it. Only on a scratch copy of a game:
`save` saves the scene as Ctrl+S does.

## Not yet

Roads join cleanly where they meet,
but a junction has no rounded kerb corner: the pavements end square at the other road's pavement edge. A road follows the ground but does not cut into it: Level the ground does that as a
terrain edit. The road's undo after baking over an earlier one brings the earlier copy back with the new mesh (the file
was written over), as the Level panel's Bake into scene does.
