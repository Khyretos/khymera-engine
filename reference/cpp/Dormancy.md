# khy/Dormancy.h

Dormancy (G430, Kees 2026-12-08: "a house stays one cheap static mesh until a player is close or hits it ... when players leave, the changed state goes back to sleep"): which buildings are awake (their pieces and joints live in the physics world) and which are dormant (one static mesh and a simple collider). Pure logic, no world: the game builds or removes the pieces when told, so a house far from everyone costs one draw and one body, whatever it is made of.

- `class Dormancy`: Which buildings are awake and which dormant, from where the players are (see above).
- `struct Config`: The distances (m, from a building's edge: its centre's distance less its radius) and the rest time.
- `enum class State : unsigned char`: Whether a building's pieces exist (Awake) or it is the one static mesh (Dormant).
- `enum class Change : unsigned char`: What update() tells: the building must be woken (made into pieces) or put to sleep (back to its static mesh).
- `struct Event`: 
- `int add(const glm::vec3& centre, float radius, bool awake = false)`: A building at `centre` with a `radius` that has to be kept clear of near viewers; returns its id. Dormant unless `awake`.
- `void remove(int id)`: Forgets a building.
- `void touch(int id)`: A blow or a blast on it: it wakes at the next update, whoever is near, and counts as changed.
- `void markChanged(int id)`: Its pieces moved or broke by themselves (a fire, a collapse): it will need a new static mesh when it sleeps.
- `void setAtRest(int id, bool atRest)`: Whether all its pieces are at rest (default true); it does not go to sleep while they are not.
- `std::vector<Event> update(std::span<const glm::vec3> viewers, float dt)`: One step of `dt` seconds with the viewers' positions (every player); returns the buildings to wake or sleep.
- `State state(int id) const`: A building's state.
- `size_t awakeCount() const`: How many buildings are awake now.
- `size_t dormantCount() const`: How many buildings are dormant now.
- `bool near(int id, const glm::vec3& point, float reach) const`: Whether a point is within `reach` of the building's edge (a blast's reach).
- `const Config& config() const`: The settings.
- `void setConfig(Config config)`: Changes the settings (the sleep distance is kept above the wake distance).
