# khy/CombatTargeting.h

Credit: idea only (the freeflow combat of the Batman: Arkham games, where the stick picks the next enemy and the hero steps to them; the lock-on of the Souls games). Our own rule, written from the description, nothing taken from either game (task 184).

- `struct Config`: The numbers of targeting; a fighter keeps its own.
- `struct Candidate`: An enemy that may be chosen.
- `[[nodiscard]] CombatantId pick(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& aim, const std::vector<Candidate>& enemies, CombatantId current, const Config& config = {}, float* chosenScore = nullptr)`: The soft lock: the id chosen, 0 for none. `aim` is the direction the stick points in world space (its y is ignored; zero = no direction); `current` is the enemy chosen before (0 for none). `chosenScore`, when given, gets its score (higher is better).
- `struct Lock`: The hard lock of one fighter.
- `bool toggle(const glm::vec3& self, const glm::vec3& facing, const std::vector<Candidate>& enemies, const Config& config = {})`: Locks on (the soft pick, else the nearest in front) when it is off, lets go when it is on. Returns whether it is on now.
- `bool update(const glm::vec3& self, const std::vector<Candidate>& enemies, const Config& config = {})`: Each step: lets go of an enemy that is gone (not in `enemies`) or beyond maxLockRange. True while still locked.
- `CombatantId flick(const glm::vec3& aim, const std::vector<Candidate>& enemies, const Config& config = {})`: Moves a hard lock to the next enemy in the direction the stick flicks, seen from the locked enemy (so the lock walks along a line of enemies). Returns the new target, or the old one when nobody is that way.
- `struct Approach`: What the body does this step to face and reach `target`.
- `[[nodiscard]] Approach approach(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& target, float dt, const Config& config = {})`: The turn and step of one frame from `self` (facing `facing`) toward `target`, within the body's limits (config.turnRate, config.stepSpeed).
