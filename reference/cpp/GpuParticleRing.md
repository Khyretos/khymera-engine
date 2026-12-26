# khy/GpuParticleRing.h

The slots of one kind's GPU particles (ENG-G18 part 4): a particle is written into a slot once, when it is born, and drawn from it until it dies. Slots are handed out in turn round the ring; when the next one still holds a living particle the ring doubles (up to `max`), and at `max` the living one is overwritten (the oldest goes, as on the CPU).

- `class GpuParticleRing`: The slots of one kind's GPU particles (ENG-G18 part 4): a particle is written into a slot once, when it is born, and drawn from it until it dies. Slots are handed out in turn round the ring; when the next one still holds a living particle the ring doubles (up to `max`), and at `max` the living one is overwritten (the oldest goes, as on the CPU).
- `uint32_t allocate(float now, float diesAt)`: A slot for a particle that dies at `diesAt` (seconds on the sim's clock); `now` is the clock.
- `size_t capacity() const`: slots now
- `size_t used() const`: One past the highest slot ever handed out: what a draw covers.
- `size_t alive(float now) const`: How many slots hold a living particle at `now`.
- `void clear()`: Every slot free again (nothing alive).
