# khy/ai/Perception.h

Learned from, written anew (nothing copied): Leonard 2003, "Building an AI Sensory System: Examining the Design of Thief: The Dark Project" (GDC 2003): awareness as a stimulus strength that rises and falls, not a trigger. Not traced yet: the Metal Gear, Splinter Cell and The Last of Us talks this model is also said to follow.

- `enum Sense : uint8_t`: The senses: sight, hearing, smell and touch, as bits.
- `struct Senses`: How well something senses: ranges and field of view of each sense.
- `struct Conspicuity`: How easy something is to notice. 1 = normal; crouching, standing still or being small lowers it, running raises it. AiWorld derives it from the target's speed unless the game sets it.
- `float sightStrength(const glm::vec3& eye, const glm::vec3& forward, const Senses& s, const glm::vec3& target, const Conspicuity& c = {})`: Sight strength in [0, 1] of a target at `target` for an observer at `eye` looking along `forward` (ground plane). 0 outside range or cone, fading towards the edge of both. Line of sight is the caller's (it needs the world): only call this when the ray is clear, or scale by it.
- `float touchStrength(const glm::vec3& self, const Senses& s, const glm::vec3& target)`: Touch: 1 inside half the range, fading to 0 at touchRange.
- `struct Noise`: A sound heard by anyone within `loudness * hearing` metres, fading with distance. A bark is ~25 m, footsteps ~4 m running and ~1.5 m walking.
- `float hearingStrength(const glm::vec3& ear, const Senses& s, const Noise& n)`: How strong a noise sounds at an ear.
- `class ScentField`: Scent: things that smell leave marks behind them as they move; marks drift with the wind and fade. An animal smells a mark within `smell * baseRange` metres, further downwind of it.
- `struct Mark`: One spot of scent a source left behind.
- `void emit(uint32_t source, const glm::vec3& position, float strength = 1.0f)`: Leaves a mark if `source` moved far enough since its last one.
- `void update(float dt)`: 
- `void forget(uint32_t source)`: drops all of a source's marks (and where it last left one)
- `struct Smelled`: The strongest mark per source that `nose` smells, as stimuli.
- `void smell(const glm::vec3& nose, const Senses& s, std::vector<Smelled>& out) const`: Finds the smells a nose picks up.
- `const std::vector<Mark>& marks() const`: The scent marks.
- `size_t size() const`: How many marks there are.
- `struct Awareness`: What an agent knows about one other thing.
- `struct AwarenessThresholds`: Awareness thresholds: rising through `spotted` fires Spotted; falling below `lost` (or being forgotten) fires Lost.
- `int updateAwareness(Awareness& a, float stimulus, float dt, float now, const Senses& s, const AwarenessThresholds& t = {})`: Adds `stimulus` (the strongest sense this tick, 0 = nothing) to `a` over `dt`: rises with the stimulus, decays without it. Returns +1 when it just got spotted, -1 when just lost, 0 otherwise.
