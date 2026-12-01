# Physics theory

The contact theory of `research/contact-theory.md`, to look at. The same things are dropped three times side by side.
Each pane is its own physics world; only the collision shape of the dented things differs.

| Pane | A moving thing's collision shape | Engine call |
|---|---|---|
| Left | One wrap (convex hull): the usual default. A ring's hole and a cup's inside are closed | `RigidWorld::Shape::ConvexHull` |
| Middle | Automatic convex pieces: what the engine does today for hollow things | `khy::convexPieces` + `Shape::Compound` |
| Right | Automatic: "physics on" and the engine picks per model. Real faces (a distance map, every touch with its own direction, the gap rule) for a thing with dents or holes, its own wrap for a thing without | `Shape::Automatic` |

Balls are true balls and crates are their own wrap in every pane: a thing without dents fills its wrap, and the wrap is
then both exact and cheapest (the rule: a thing that fills less than 90% of its wrap is dented and gets real faces).

## Scenes

- **Through the hole**: rings are thrown over a pole, balls are dropped into a cup and a pipe. The cup and the pipe are
  moving bodies (heavy, so they stand), because a thing that never moves may use its exact faces in any engine. The
  panel counts the rings over the pole and the balls inside.
- **Pile**: 10 to 600 rings, pipes, cups, dumbbells, balls and crates fall into a pen at once. Nothing starts inside
  anything else.

## Numbers (the panel, per pane)

- **step**: that pane's physics step in ms, averaged, and the worst one.
- **awake**: bodies still moving, and since when the pane is at rest.
- **inside each other**: measured the same way in every pane, on the real faces: every thing's corners against its
  neighbour's distance map, both ways. Deepest in mm, and how many touching pairs are deeper than 2 mm and 5 mm.
  In the left pane a ring lying round a ball is "touching" on its wrap and is not a fault.

## Controls

Scene (Tab or LB/RB), drop again (R), show what the physics sees (the wrap or the pieces as a pale see-through shell over each thing in the left and middle pane; the right pane has none because there the physics uses the thing itself),
pause (Space; not the mouse, a click on the panel is a click too). The panel sets the bodies in the pile, steps per frame, the overlap allowed (20 mm is Jolt's own, 1 mm, 0.5 mm),
one core or all, and for real faces: one plane per pair (off by default: it lets thin walls hook), the gap rule, loose touch memory. Every change drops again.

For a scripted film: `KHY_THEORY_SCENE=pile`, `KHY_THEORY_COUNT=300`, `KHY_THEORY_SEEN=1`.

## The touch points

"Show the touch points (real faces)" draws, on every dented thing of the right pane, what each of its surface points
did in the touch test (`RigidWorld::touchView`): orange counts as a touch (the short line is the way it is pushed),
yellow is near but does not count, white was read and is too far, grey was never asked. The panel counts them. In a
pile of more than 40 things the grey ones are left out. "Look closer at the real faces" moves the camera to the
rings on the pole (or to the foot of the pile). From a script: `physics_theory --touch-points`, or
`KHY_THEORY_TOUCH_POINTS=1`, and `KHY_THEORY_CLOSE=1` for the close camera.

## The benchmark

`physics_theory --bench` runs without a window and without a graphics card, on one processor core, and prints the
usual way against ours for a pile of 100 things, balls into a cup, a cloth sheet over a tub and jelly on a ring. It
writes the same lines to `kontact-bench.txt` in the folder it was started from. The panel's "Run the benchmark" does
the same inside the demo (for a phone) and shows the lines; the panes pause meanwhile. About 15 seconds on a desktop.

## Not in it yet

A character walking through the pile, and real models from a pack (the shapes here are made in code so the demo needs
no art).
