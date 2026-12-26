# khy/FootLockTrace.h

Where a planted foot slides (G731, after CB's G608: 5.0 cm a plant against a 3 cm limit, and 10 cm on the standing foot, with no way to say in which part of the foot lock it happened). Each frame a foot is down it is told where the foot's ground point is and which part of the lock the foot is in; it adds the move over the ground to that part, for the whole run and for the plant, and keeps the plants that slid furthest: when each began, how long it lasted, its slide in each part and its biggest single-frame jump (a twitch of the planted foot).

- `class FootLockTrace`: CharacterIk feeds it while it measures (Settings::measure, KHY_ANIM_STATS=1 in the player); the player's "foot lock phases" log line is report(). Pure CPU, no rig: the tests drive it with made-up feet.
- `enum Phase`: The part of the foot lock a planted foot is in (CharacterIk's Lock: weight easing in, held, easing out, none).
- `struct Plant`: One plant, from the frame the foot came down to the frame it lifted.
- `void step(int foot, bool planted, const glm::vec2& ground, Phase phase, double now)`: One frame of one foot: `planted` true while it is down; `ground` its ground point (x, z in metres); `phase` the part of the lock it is in; `now` the clock in seconds. A plant ends on the first frame it is not down.
- `int plants() const`: Plants that ended since the start (or clear()).
- `double phaseCm(Phase phase) const`: Centimetres slid in one part of the lock, over every ended plant.
- `double phaseCmPerPlant(Phase phase) const`: The same divided by the plants: centimetres a plant (0 without plants).
- `Phase worstPhase() const`: The part of the lock with the most slide (NoHold without plants).
- `double jumpWorstCm() const`: The biggest single-frame jump of any planted foot, cm.
- `const std::vector<Plant>& worst() const`: The worst plants, furthest slide first.
- `std::string report() const`: "N plants; cm a plant: taking hold a, held b, letting go c, no hold d (most: held); biggest one-frame jump j cm; worst plants: left at 12.40 s (0.52 s, 31 frames) 9.8 cm = taking hold 0.4, held 8.9, letting go 0.5, no hold 0.0, jump 2.1 cm at 12.71 s (held); ..." (tools/anim_weight/check_log.py reads it).
- `static const char* phaseName(Phase phase)`: Its log name: "taking hold", "held", "letting go", "no hold".
- `void clear()`: Starts counting again (the worst list too).
