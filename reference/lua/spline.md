# spline

Smooth curves through points, and the paths the editor drew in the scene.

Curves for scripts (khy/Spline.h, G781). spline.sample and spline.length make a smooth curve of your own through
points (centripetal Catmull-Rom, the racing game's track maths). spline.paths and spline.path read the paths drawn
in the editor's Paths panel for the open scene (paths/<scene>.paths.json, the game's own world in
paths/_world.paths.json): a car that follows a road, a camera on a rail, lamps along a street. The file is read again
on each call, so a path saved in the editor is seen at once.


## spline.length(points, opts?) -> metres

How long the smooth curve through the points is, in metres.

The same curve spline.sample makes, measured finely (a loop includes the way back to the first point).
- `points` (table): Two or more Vec
- `opts` (table, optional): The curve's shape
- returns `metres` (number): Its length

## spline.path(name, spacing?) -> path

One path the editor drew - its points, widths and the curve sampled along it.

The editor's curve (points with handles and widths, as drawn), sampled about spacing apart: line holds the Vecs,
along the way the path runs at each (unit Vecs), distances the metres from the start to each. nil when the open
scene has no path of that name.

- `name` (string): The path's name in the Paths panel
- `spacing` (number, optional): Metres between samples, 0.01 to 1000
- returns `path` (table|nil): {name, closed = boolean, tags = {string}, kind = road|street|path|pavement|stream|wall, length = metres, points = {Vec}, widths = {number}, line = {Vec}, along = {Vec}, distances = {number}}

## spline.paths(tag?) -> names

The names of the paths the editor drew in the open scene, or only those with a tag.

In the order the Paths panel lists them. An empty list when the scene has none. With a tag, only the paths given
that tag in the Paths panel (Tags field), e.g. spline.paths("ai_road") for the roads cars may drive.

- `tag` (string, optional): Only paths with this tag
- returns `names` (table): Path names

## spline.sample(points, opts?) -> line

A smooth curve through the points, as Vecs about spacing apart.

The curve passes through every point. Open, its ends run straight on and the last point is the last Vec; closed, it
comes back round to the first point (which is not repeated). At least four Vecs between two points.

- `points` (table): Two or more Vec
- `opts` (table, optional): The curve's shape
- returns `line` (table): The Vecs along the curve
