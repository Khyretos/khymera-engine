# khy/EnemyBrain.h

Credit: idea only (the "attack token" rule of crowd combat games, where only one or two enemies strike at once while the rest circle; the patrol / alert / chase / flee loop of stealth and action games). Our own state machine, written from the description (task 185).

- `struct Personality`: Every number that makes one enemy act unlike another.
- `enum class Mode : uint8_t`: What the enemy is doing. Crawl (task 186): a leg was cut off; it drags itself away from its target.
- `const char* modeName(Mode m)`: The mode's name ("patrol", "circle" ...).
- `struct Senses`: What the enemy senses this frame (the game or ScriptCombat fills it from the combat world).
- `struct Decision`: What the enemy wants to do this frame.
- `enum class Action : uint8_t`: What it does this frame: swing light or heavy, raise or lower the guard, dodge.
- `class AttackTokens`: Which enemies of a team may strike now.
- `void setMax(int maxAtOnce)`: Changes the most strikers at once (at least 1).
- `int max() const`: The most strikers at once.
- `bool request(CombatantId id)`: True when `id` holds a token now, or was just given one.
- `void release(CombatantId id)`: `id` is done (its swing is over, or it fled or died).
- `int out() const`: How many tokens are out.
- `bool holds(CombatantId id) const`: True when `id` holds one.
- `class Brain`: One enemy's mind.
- `Personality& personality()`: The numbers, to read or tune.
- `const Personality& personality() const`: The numbers (read only).
- `void setPatrol(std::vector<glm::vec3> points)`: Where it walks while nothing is wrong: the points in order, round and round. None: it stands.
- `Decision think(const Senses& s, float dt, AttackTokens* tokens = nullptr, CombatantId self = 0)`: What it does this frame. `tokens` (may be null) says who may strike; `self` is this fighter's id for it.
- `Mode mode() const`: What it is doing now.
- `float morale() const`: How much heart it has left, 0 to 1.
- `void frighten(float amount)`: Hurts its morale by `amount` (an ally died far away, a scare).
