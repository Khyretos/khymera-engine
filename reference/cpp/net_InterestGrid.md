# khy/net/InterestGrid.h

Who is near whom, for big servers (row 81, network scale-up): a flat grid of square cells on the ground (x, z), rebuilt each snapshot round from where every player (or body) is. A query looks only in the cells a circle touches, so finding a player's neighbours costs about the neighbours, not the whole server: with NetConfig::interestRadius set, each client is sent the players and bodies near one of its screen's players and no one else.

- `class InterestGrid`: A uniform grid of things (players or bodies) by where they stand, for "who is within r of here".
- `struct Hit`: One thing a query found: its id and how far it is (metres, 3D).
- `void clear()`: Forgets everything (keeps the memory for the next round).
- `void add(uint16_t id, const glm::vec3& position)`: Puts thing `id` at `position` (an id added twice is in twice: add each once a round).
- `void within(const glm::vec3& at, float radius, std::vector<Hit>& out) const`: Appends every thing within `radius` of `at` (3D distance) to `out`, in no particular order.
- `size_t size() const`: Things added since clear().
- `float cellSize() const`: The cell size in metres.
