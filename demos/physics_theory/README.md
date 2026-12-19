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

## Run it

```sh
cd build/bin
./khy demo physics_theory
KHY_THEORY_SCENE=pile KHY_THEORY_COUNT=300 ./khy demo physics_theory   # the pile scene with 300 bodies (films)
KHY_THEORY_BENCH=1 ./khy demo physics_theory                           # start the benchmark at once
```

It needs no art: every thing is made in code.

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

"Show the touch points (real faces)" tints the faces of every dented thing of the right pane by what its surface
points did in the touch test (`RigidWorld::touchView`): orange where they count as a touch, turning red where they
are deeper than the allowed overlap, yellow where they are near but do not count. Nothing is drawn over the things:
the rest of each one looks as it always does, and a touching patch fades out over a triangle. "Show the way each touch
pushes" (or `KHY_THEORY_TOUCH_PUSH=1`) adds one thin line per touching thing. The panel counts the points that touch,
are near, were read and were never asked. "Look closer at the real faces" moves the camera to the
rings on the pole (or to the foot of the pile). From a script: `physics_theory --touch-points`, or
`KHY_THEORY_TOUCH_POINTS=1`, and `KHY_THEORY_CLOSE=1` for the close camera.

## The benchmark

`physics_theory --bench` runs without a window and without a graphics card, on one processor core, and prints the
usual way against ours for a pile of 100 things, balls into a cup, a cloth sheet over a tub and jelly on a ring. It
writes the same lines to `kontact-bench.txt` in the folder it was started from. The panel's "Run the benchmark" does
the same inside the demo (for a phone) and shows the lines; the panes pause meanwhile. About 15 seconds on a desktop.

`KHY_THEORY_BENCH=1` starts the benchmark by itself when the demo opens (for a phone driven over adb, where the
button cannot be pressed). Every line then goes to the engine's log too (on Android: `adb logcat`, lines with
`Kontact`), and all of them to `kontact-bench.txt` in the user's data folder for the demo, or to the file named by
`KHY_THEORY_BENCH_FILE`.

## The raid

`physics_theory --raid` answers "does it hold in a real fight": eight players in a pillared hall against 64 enemies
for 20 s, without a window, on all cores. Every player wears a shirt (1,440 points) and long hair (160 guide
strands); 32 pots, hoops, pipes and crates stand about, one is knocked away every third of a second, and each blow
throws a dozen pieces of rubble. It prints one line for each of four ways (no shirts and no hair; the usual ball and
capsules with one wrap a prop; real faces; real faces with early rest): ms a physics step, how many shirt and hair
points are inside a player's body at once, and how low a collar got (a shirt that fell off shows there). The lines go
to `kontact-raid.txt` too. `KHY_RAID_ONCE=1` runs each way once instead of taking the better of two. `KHY_RAID_WAY=<0..3>` runs one way; `KHY_RAID_SEED=<n>` fights another fight by the same rules (judge a change over several seeds: one fight can go either way); "each player's most added" adds up each player's own worst moment, as cloth_demo's raid sign does; `KHY_PROFILE=<file.json>` records the raid as a capture (Jolt's own phases in a `-DKHY_JOLT_PROFILE=ON` build, docs/PROFILING.md).

Under each way a second line says whether the two runs ended the same to the last bit, with two numbers that name the
end of the fight (fighters, props and stones; shirts and hair). The same numbers on another machine mean the same
fight there: what a game needs to send only the players' moves over the network. The last two lines time a strike
(`RigidWorld::raycast`) on a body of hit boxes and on its real faces.

## On screen

A sign hangs over each pane: what it is, what a step costs there now, and in the Pile scene why the real faces cost
more.

## Not in it yet

A character walking through the pile, and real models from a pack (the shapes here are made in code so the demo needs
no art).
