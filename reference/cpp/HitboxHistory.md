# khy/HitboxHistory.h

Where every fighter's hurt boxes were over the last few ticks, so a host can judge a swing where the attacker saw its target (lag compensation, docs/HITBOXES.md "Online play"):

- `class HitboxHistory`: Plain data: no clocks or threads, so it replays the same everywhere.
- `void record(uint32_t tick, const CombatWorld& world)`: This tick's feet, facing and hurt boxes of every fighter. Ticks count up; one older than the newest kept is ignored.
- `bool rewind(float tick, CombatWorld& world, CombatantId except = 0)`: Puts every fighter recorded at `tick` where it was then: between two recorded ticks the capsules are blended (same boxes in both) and so is a skin's pose (khy::blendPoseMatrix, same bone count), so a client's interpolated view can be matched. Fighters `except` (the attacker: it swung from where it is) stay. Keeps the present for restore(). False (nothing moved) if the tick is no longer kept or not yet recorded.
- `void restore(CombatWorld& world)`: Everyone back to before rewind().
- `size_t capacity() const`: How many ticks it keeps.
- `bool has(float tick) const`: True when the tick is kept.
- `uint32_t newest() const`: The newest tick.
- `uint32_t oldest() const`: The oldest tick.
- `struct Pose`: One fighter's place at a tick.
