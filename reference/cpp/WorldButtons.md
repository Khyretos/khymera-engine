# khy/WorldButtons.h

Buttons in the world: walk up to one and press interact (E, or Y on a controller) to use it. Kees 2026-11-15: a mini-game should start and stop "by pressing a button in the game, not triggering it with a keypress", and always have a way out. Every game with Lua has them (button.* in docs/SCRIPTING.md, ScriptModule); the prompt "E Start target practice" shows while one is in reach, like the prompts on the demos' controls bar.

- `class WorldButtons`: Buttons in the world that the player uses by walking up and pressing interact.
- `struct Button`: One button: its id, owner, place and what it does.
- `int add(const std::string& owner, const glm::vec3& position, float reach, std::string label, std::string action = "", int callback = 0)`: A new button; its id (never 0).
- `bool remove(int id)`: 
- `Button* find(int id)`: null when no button has that id
- `const Button* find(int id) const`: the same, read only
- `bool owns(int id, const std::string& owner) const`: the button exists and belongs to `owner`
- `std::vector<int> releaseAll(const std::string& owner)`: Every button of `owner` goes; their callbacks are returned (to let them go).
- `std::vector<int> clear()`: every button goes; their callbacks are returned
- `int focus(const glm::vec3& player) const`: The enabled button nearest `player` within its reach (sideways, and not more than reach + 1 m above or below), 0 when none is.
- `size_t count(const std::string& owner) const`: 
- `size_t size() const`: buttons of every owner
- `const std::vector<Button>& all() const`: every button
