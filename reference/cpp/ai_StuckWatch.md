# khy/ai/StuckWatch.h

StuckWatch (G543): tells when something that walks is stuck. It is trying to move, but over the last `seconds` it got less than `metres` from where it stood when the watch began (a door leaf, a slab of rubble the navmesh doesn't know, a corner it scrapes along). A game then asks for a new path, adds an obstacle, hops or gives up. One watch per walker; nav.stuck in Lua keeps one per key.

- `class StuckWatch`: One walker's stuck test: trying to move, and under `metres` in `seconds`.
- `struct Settings`: The window: how far in how long.
- `bool update(const glm::vec3& pos, bool trying, double now, const Settings& s)`: Each frame: where it is, whether it is trying to move (it has a path or a goal), the game time. True on the frame it counts as stuck; the watch then starts over from there, so a walker that stays stuck is told again `seconds` later, not every frame. A watch left alone for half a window starts over.
- `int times() const`: How many times it was stuck since it was made (or reset).
- `void reset()`: Forgets everything, as new.
