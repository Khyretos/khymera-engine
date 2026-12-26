# Motion matching: the clip picks itself

`khy::mm` (`engine/include/khy/MotionMatching.h`) plays a character without a graph of states and blends. Every frame
of a set of clips goes into a **database**, described by a few numbers. While the game runs, a few times a second it
looks for the frame that best fits **the pose the character is in now** plus **the path the player asks for**, and
jumps there. Inertialization ([khy/Inertialization.h](../engine/include/khy/Inertialization.h)) covers each jump, so it
does not pop. Add a clip and it is a new choice; nothing has to be wired by hand.

It is pure CPU and deterministic, like the [animation player](ANIMATION_PLAYER.md): no clocks, no randomness, so the
same input gives the same motion in replays and on a server.

## From a script

```lua
local man = models.load("assets/animations/UAL1_Standard.fbx")
local hero = models.spawn(man, { pos = Vec(0, 0, 0) })
anim.match(hero, { clips = { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" } })

hook.Add("Think", "hero", function(dt)
  local x, y = input.axis("move")
  local want = Vec(x, 0, -y) * 4                     -- metres per second, in the world
  anim.matchGoal(hero, want)                         -- where to go (and face: along it)
  pos = pos + anim.rootMotion(hero)                  -- the body moves as far as the picked clip walks
  models.move(hero, pos, yaw)
end)
```

| Call | What it does |
|---|---|
| `anim.match(inst, {clips, fade, searchEvery, blend, halfLife, weights})` | Builds the database (once per model and clip list) and plays the model by it; returns how many frames it can pick from |
| `anim.matchGoal(inst, velocity [, facing])` | The velocity the player asks for, in the world, and the way to face (default: along the velocity) |
| `anim.matchInfo(inst)` | `{clip, time, cost, jumps, searches, frames}`: what it plays now and how well it fits |

The recipe [motion_matching.lua](cookbook/recipes/motion_matching.lua) runs two mannequins side by side on the same
plan: the left one on a speed mixer, the right one matched. The clip viewer's **Matching** tab shows the matched one
from above.

## How it works

**The features.** Every frame (30 a second) of every clip gets 27 numbers, all in the character's own space (x to its
right, z ahead):

| Group | Numbers | Default weight |
|---|---|---|
| Foot positions | left and right foot, from the hips (6) | 0.75 |
| Foot velocities | how fast each foot moves over the ground (6) | 1 |
| Hip velocity | how fast the body moves (3) | 1 |
| Path ahead | where it will be a third, two thirds and one second later, on the ground (6) | 2 |
| Facing ahead | which way it will face at those times (6) | 1.5 |

Each group is normalised by how much it varies over the whole database, then multiplied by its weight, so metres and
metres per second count alike and the weights say what matters more (`weights = {feet, footSpeed, hipSpeed, path,
facing}`).

**Where the path comes from.** A clip's travel is its root motion (`anim.extractRootMotion`), or the hips' drift, or,
for a clip played in place (most UAL and Mixamo loops), the pace its planted foot slides back at, taken as a steady
velocity. The body moves by the same travel while the clip plays, so feet that are planted stay planted. "Planted" is
the lower foot while its contact point (the lower of the ankle and the ball, so a sprint's toe strike counts) is within
5 cm of the lowest it gets; the pace is that point's mean velocity then. For the UAL mannequin that is walk 0.9, jog
5.9 and sprint 8.9 m/s (task 46d-c: an average over every frame, feet in the air included, gave 2.7 and 3.9, and the
planted feet slid at the difference).

Those paces are faster than a person: a jog is about 2.5 to 3.5 m/s, a sprint about 7. They are still the right
numbers to play these clips at (task 46d-d checked them). The mannequin is human-sized (hips 0.83 to 0.95 m over the
floor), and the clips' timing is right (a jog step of 0.47 s, a sprint step of 0.33 s). The UAL jog is a bouncy, stylised
run: its planted ball of the foot sweeps 0.79 m back in 0.13 s, and then it flies for a third of a second. Played at
3 m/s, that foot would skate at about 3 m/s. A slower, believable jog needs a clip that is animated slower, not a
different number.

**The query.** The pose part is the features of the frame playing now; the path part is predicted from what the game
asks for: the velocity closes half the gap to the goal every `halfLife` seconds (0.25 by default) and the facing turns
the same way. That is the orange path in the Matching tab. The velocity never runs past the fastest any clip travels:
asked for 10 m/s with a sprint that goes 8.9, it stays at 8.9, so when the ask drops to a jog it falls from the sprint's
own speed and the jog takes over within about 0.4 s, as quickly as speeding up picks the sprint (task 46d-b; before,
it fell from 6 and the sprint kept the whole jog step). The path counts twice as much as the pose for the same reason:
a gait change has to beat the jump in foot speeds.

**The search.** Every `searchEvery` seconds (0.1) it compares the query with every frame and keeps the nearest, leaving
out frames within 0.2 s of where it already is. It only jumps when the best frame is cheaper than staying by
`jumpMargin`, so it does not twitch between near-equal frames. A database of a few thousand frames takes well under a
tenth of a millisecond to search; the sum stops early on frames that are already worse than the best.

**The jump.** The clip and time change at once; a `PoseInertializer` with half-life `blend` (0.1 s) adds the old pose's
offset back and lets it die out.

**No foot through the floor.** That blend can bend a leg for a moment so the toes go under the ground: from a jog into
a sprint, the UAL mannequin's toes went 15 cm under it. Every animated character is kept out of the floor (task 46d-e,
`khy/FootFloor.h`, the body rule "no clipping"): after its player poses it, the hips are raised just enough that
neither foot's ankle nor ball is lower than the model's clips ever put it. `anim.matchInfo(...).lift` says how much
(at most about 10 cm, for a frame or two after a jump); `anim.feetAboveFloor(inst, false)` turns it off for one
character. A matcher used on its own in C++ has `mm::keepFeetAboveFloor(model, db, pose)` (task 46d-d).

## In C++

```cpp
khy::mm::Database db;
std::string error;
db.build(set, model, khy::mm::DatabaseOptions{}, error); // all clips; or options.clips = {...}
khy::mm::Matcher matcher;
matcher.start(set, db);
// every frame
matcher.setGoal(velocityInCharacterSpace, facingInCharacterSpace);
matcher.update(dt, pose);         // the pose to show; matcher.travel() is how far to move
khy::mm::keepFeetAboveFloor(model, db, pose); // no toes under the floor after a jump
```

`AnimPlayer::customState(key, source, length, travel)` plays it on a player, with its travel as the player's root
motion (that is what `anim.match` does). `khy::watch::add(name, matcher, instance)` shows a matcher of your own in the
Matching tab.

## Limits

- Clips are used as they are: no mirroring, and the root turns only with the hips (root motion here is travel, not
  rotation), so turning clips count by their path and facing but the game turns the body itself.
- The database is searched in full every time. It is fast for a character's locomotion set (thousands of frames); a
  library of tens of thousands would want a tree or the learned compression of Holden et al.
- A clip that ends (not a loop) loses its last few frames, so the matcher never parks on its end.

## Sources

Ideas only; no code was copied.

- Simon Clavet, *Motion Matching and The Road to Next-Gen Animation*, GDC 2016 (Ubisoft Montreal, For Honor): the idea,
  the pose plus future trajectory features, searching every few frames and not jumping to where it already is.
- Daniel Holden, Oussama Kanoun, Maksym Perepichka, Tiberiu Popa, *Learned Motion Matching*, ACM Transactions on
  Graphics 39(4), SIGGRAPH 2020, and Holden's articles on theorangeduck.com (*Code vs Data Driven Displacement*, 2020;
  *Spring-It-On: The Game Developer's Spring-Roll-Call*, 2021): this feature layout, normalising each group by its
  spread, and predicting the asked-for path with a spring. The learned (neural network) part is not used.
- David Bollo, *Inertialization: High-Performance Animation Transitions in Gears of War*, GDC 2018: the jump, through
  `khy/Inertialization.h`.
