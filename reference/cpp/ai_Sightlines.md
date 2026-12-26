# khy/ai/Sightlines.h

Sightlines (G597): what the player's own character can see, for a camera that sees more than it does. A camera behind the character, with the walls between them faded (see-through), shows foes the character itself cannot see: free information. Sightlines hides a watched thing (a foe) while it is out of the character's sight and fades it in when it comes into view, the way top-down and third-person games with line-of-sight reveal do it (fog of war by eye rays).

- `class Sightlines`: Line-of-sight reveal of watched things for one viewer (the player's character).
- `struct Settings`: The tunables (sight.setup in Lua; a game's Inspector > Game settings).
- `struct Viewer`: Who sees: the viewer's feet, where its body faces and where the camera looks (either may be zero: not used).
- `struct Watched`: One watched thing.
- `const Settings& settings() const`: The tunables.
- `void setSettings(const Settings& s)`: Sets the tunables (clamped to sane ranges).
- `void setViewer(const Viewer& v)`: The viewer this frame. clearViewer(): nobody (split screen, a menu, dead): everything shown.
- `void clearViewer()`: Nobody sees: everything is shown.
- `bool hasViewer() const`: Whether a viewer is set.
- `void watch(const std::string& key, const glm::vec3& feet, uint32_t instance, double now)`: Watches `key` this frame at `feet` (call each frame it should be hidden when out of sight); `instance`: its copy.
- `void watch(const std::string& key, const glm::vec3& feet, const uint32_t* instances, size_t count, double now)`: The same with every copy that goes with it (G620): its body and what it carries fade together. A copy left out since the last call (put down, thrown) is shown again.
- `void forget(const std::string& key)`: Stops watching `key`; its copy goes in the list of changes, shown.
- `void forgetPrefix(const std::string& prefix)`: Stops watching every key that starts with `prefix` (a script's keys when it stops).
- `void update(float dt, double now, const Ray& ray)`: Checks what is due within the ray budget and eases every opacity. Fills changes() with the copies whose opacity moved this step (to draw).
- `bool hidden(const std::string& key) const`: Whether `key` is out of sight now (false when not watched).
- `float opacity(const std::string& key) const`: How much of `key` shows now (1 when not watched).
- `struct Change`: Copies whose opacity changed in the last update (or were forgotten: opacity 1).
- `const std::vector<Change>& changes() const`: The copies whose opacity changed in the last update (or were forgotten: opacity 1).
- `void clearChanges()`: Empties the list of changes (after drawing them).
- `size_t watched() const`: How many things are watched.
- `bool contains(const std::string& key) const`: Whether `key` is watched.
- `uint64_t rays() const`: Rays cast since this was made.
- `uint64_t checks() const`: Checks (cone and range tests, rays or not) since this was made.
- `static bool sees(const Settings& s, const Viewer& v, const glm::vec3& target, const Ray& ray, int& raysUsed)`: Whether a thing at `target` (its feet) is seen by `v`, using `ray` for the eye rays; `raysUsed` counts them. The check one watched thing gets; public for tests and tools.
- `static int withoutRays(const Settings& s, const Viewer& v, const glm::vec3& target)`: Whether `target` is in the cone or the near/range bands decide it without rays: 1 seen, 0 hidden, -1 rays needed.
