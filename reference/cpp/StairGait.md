# khy/StairGait.h

Stair gait (task 122i): on stairs the feet are stepped tread by tread, not where a flat-ground walk clip happens to put them.

- `class StairGait`: The walk clip's own steps (0.8 m at a walk, a fixed cadence) land anywhere on 0.4 m treads: the 122h trace had feet side by side, steps back down, and toes 20 cm inside a riser. Here, after Johansen 2009 ("Automated Semi-Procedural Animation for Character Locomotion", ch. 5: footsteps are planned when the foot lifts, the swing follows a flight path to them) and the leg cycles of runevision's LocomotionSystem (learnt from, nothing copied; MPL-2.0): - the ground along the walk is cut into treads at every riser; - only one foot is in the air at a time, the one behind; it goes to the tread `n` past the standing foot: 1 at a walk (the legs pass each other), 2 when the pace takes more than a tread a step at `cadence` steps a second (a tread skipped, running), and below stepToSpeed the feet meet on each tread (the lead foot one up, the other beside it); - a landing must be within maxReach of the leg from where the hip will be; a tread out of reach is not taken: one nearer is; - the swing's flight path rises first and travels after, its peak clearing every edge between the two treads by `clearance` (the toe, ball and heel are looked at all along the path), and in flight the toe probe keeps the sole over the ground under it: a foot that would touch a riser is lifted over it, never put into it; - a step is taken when, at the swing's speed, it lands with the body half a step behind it: the swing lasts swingShare of the time the body takes to cover that step. World space, no skeleton: CharacterIk turns its feet into the legs (and the hips over them). Pure CPU; tests/test_stair_gait.cpp.
- `struct Settings`: 
- `struct Foot`: One foot: where the ankle is and how it moves.
- `struct Stats`: Counts of steps and skipped treads.
- `Settings& settings()`: The settings, to change.
- `const Settings& settings() const`: The settings.
- `void update(const glm::vec3& body, const glm::vec3& velocity, const glm::vec3& facing, const glm::vec3 ankles[2], bool grounded, const Ground& ground, float dt)`: Once a frame on the ground. `body`: the character's feet point (world, the capsule's bottom), `velocity` its velocity, `facing` which way it faces; `ankles`: where the ankles are drawn now (world, left then right): the stair gait starts from them. `grounded` false (a jump, a fall, a climb) hands the feet back at once.
- `void reset()`: 
- `void setIntent(const glm::vec3& velocity)`: Where the player means to go this frame (world velocity: the stick's direction times the pace asked for), before update(). The steps are planned for it (the legs lead, the body follows); zero = from the body's own velocity.
- `void setCentreOfMass(const glm::vec3& com)`: Where the drawn body's centre of mass is (world), when the game knows it (PlayerBody::measureBalance): standing, a body whose centre of mass is not between its feet along the walk steps the foot furthest from it to the other side of it. Not given, the body point (the capsule) stands for it.
- `float weight() const`: 0 = the walk clip's feet, 1 = the stair gait's (eased in and out).
- `bool lagging() const`: The quickest body speed (m/s) the legs can follow on these stairs (steps a second x the treads a step x the tread's depth); 0 when not known. A game's controller keeps the body under it: faster than the feet can step, the legs stretch past their range. the feet more than catchUpLag behind the body (speedLimit is catchUpSpeed at most)
- `float speedLimit() const`: The walk's speed limit on the stairs: lower while the feet catch up.
- `int treadsUp(float riser) const`: Treads a step going up a flight with risers this high: 2 where two risers stay within maxStepRise, else 1.
- `bool jogging() const`: True while a jog down has the stair gait stand aside (the clip's legs and the foot probes carry it).
- `bool holdingDown() const`: Down a flight stepped by the gait at its own pace (Settings::downHold): the controller holds the body to speedLimit.
- `float downHold() const`: Settings::downHold, or KHY_STAIR_DOWN_HOLD when set.
- `static bool turnLetGoOn()`: G172 r2: a let-go after a turn about mid-flight fades fast (false with KHY_STAIR_TURN_LETGO=0: blendOut, as before).
- `bool active() const`: 
- `bool fadingOut() const`: Handing the feet back to the clip (off the stairs, a jump, switched off).
- `void holdWeight(float w)`: The share of the feet still the gait's (CharacterIk, per foot): fading out never goes under it while the body moves on, so no standing foot is mixed with the clip's moving one.
- `bool goingDown() const`: The stairs go down ahead (the next riser along the walk is a drop).
- `const Foot& foot(int i) const`: foot 0 or 1 (other numbers wrap)
- `float leadFloor() const`: The floor (world y) under the foot that landed last, both planted or not.
- `float bodyFloor() const`: The floor the body is drawn over: up stairs the lead foot's (it rises after the foot lands); down them eased from the standing foot's to the lower landing through the swing.
- `int swinging() const`: 0..1: how far the foot in the air is through its swing; -1 = both down.
- `const Stats& stats() const`: 
- `struct Plan`: The last step taken: which foot, onto which tread (index in treads()), where along the walk (m from the body), the standing foot's place, the swing's length (s). For traces and tests.
- `const Plan& lastPlan() const`: The last plan for the steps.
- `struct Tread`: The ground along the walk cut into treads (exposed for tests and the trace).
- `const std::vector<Tread>& treads() const`: The treads found.
- `bool coarseProfile() const`: The last profile saw flat ground from its coarse samples alone (Settings::coarseEvery).
