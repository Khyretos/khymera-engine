# ragdoll

Powered ragdolls - hits land on the struck part, the balance decides, limp bodies keep muscle tone, fallen ones get up.

A powered ragdoll for a person-shaped model (khy/PoweredRagdoll.h, docs/COMBAT.md "Hit reactions",
task 196). It is built on the first hit from the pose the body has then. A light hit moves only the
struck part (a thigh hit moves the thigh); a harder one makes the legs step toward the capture
point; one past what balance and bracing take drops the body loose, with muscle tone (knees and
elbows a little bent, fingers curled, after "Improving ragdolls forever", youtu.be/yY6vck8SuCY);
a braced block leans in and slides back. A fallen body lies still a moment and gets up by itself,
procedurally, then hands back to its clip. Tuning comes from <game>/ragdoll/<name>.ragdoll.json or
assets/ragdoll/<name>.ragdoll.json (the editor's Ragdolls view writes the game's). Bodies belong
to the script that added them.


## ragdoll.add(body, opts?) -> ok, why

Gives a model instance (a skinned person) a powered ragdoll for hits.

The body stays animated until it is hit. mass is the whole body in kg; tuning names the
.ragdoll.json file (default "humanoid").

- `body` (integer): The model instance
- `opts` (table, optional): How
- returns `ok` (boolean|nil): true, or nil when the model has no humanoid skeleton
- returns `why` (string|nil): Why not

```lua
ragdoll.add(foe, {mass = 80})
```

## ragdoll.hit(body, point, push, opts?) -> result

A hit on the body at a point with a push (m/s); returns what it did.

The push lands on the body part nearest point. brace 0..1 is how braced the guard is (blocking);
fall = true knocks it down whatever the push (the combat says knocked down or killed); from is
where the blow came from (the braced lean faces it).

- `body` (integer): The model instance
- `point` (Vec): Where it hit (world)
- `push` (Vec): Velocity change at the struck part, m/s
- `opts` (table, optional): How
- returns `result` (table): {reaction = "flinch"|"stagger"|"fall"|"braced", part = body name, push = m/s}

```lua
local r = ragdoll.hit(foe, Vec(0, 1, 0), Vec(0, 0, -2), {brace = 1})
print(r.reaction)
```

## ragdoll.info(body) -> info

What the body is doing - state, where its feet are, which way it faces.

state is animated, reacting, limp, rising or settling. While physical is true the body's root is
the ragdoll's: put the character (and its combat feet) at feet facing facing.
fallCause says why it last fell (none, hit, knocked down, leaned too far, legs gave, lost its
balance, went limp); falls counts every fall, so a game can log one it didn't cause. tilt is
how far the torso leans from the clip's now, in degrees (task 196b). pelvis is where the pelvis
is in the world while physical (how high and far a thrown body flies).

- `body` (integer): The model instance
- returns `info` (table): {state, physical, feet = Vec, facing = Vec, balance, rise, faceUp, falls, rises, steps, stepping, fallCause, tilt, pelvis = Vec}

```lua
local s = ragdoll.info(foe)
if s.physical then print(s.state, s.feet) end
```

## ragdoll.joints(body) -> joints

Every joint's tuning as the next fall builds it.

Degrees; hinges have rest, min and max from straight, ball joints swing, side and twist.
- `body` (integer): The model instance
- returns `joints` (table[]): {name, hinge, rest, tone, stiffness, min, max, swing, side, twist}

## ragdoll.limp(body)

Lets the whole body go limp now (a death, a fall from a height).

The body drops loose with muscle tone and later gets up by itself.
- `body` (integer): The model instance

## ragdoll.remove(body)

Takes the ragdoll off (the body is animated again).

The physics bodies go and the model shows its clip again.
- `body` (integer): The model instance

## ragdoll.setJoint(body, joint, values)

Tunes one joint - rest, tone, stiffness at once, limits from the next fall.

Values left out keep what the joint has.
- `body` (integer): The model instance
- `joint` (string): Its name (knee_l, elbow_r, spine...)
- `values` (table): {rest, tone, stiffness, min, max, swing, side, twist}

```lua
ragdoll.setJoint(foe, "knee_l", {rest = 14, tone = 0.1})
```
