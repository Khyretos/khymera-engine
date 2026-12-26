# khy/ScriptDormancy.h

ScriptDormancy: the dormancy.* Lua API over khy::Dormancy (G430): a game's buildings are dormant (one static mesh and box) or awake (their pieces in the world); the engine decides which each frame from where the players are and what was hit, and tells the game's functions to build the pieces (wake) or put the building back to its static mesh (sleep).

- `class ScriptDormancy`: The dormancy.* Lua functions and the buildings the scripts made.
- `void bind(ScriptVM& vm)`: Adds the dormancy.* functions to a script.
- `void update(float dt, ScriptVM& vm, std::span<const glm::vec3> viewers)`: One frame: where every player is. Calls the wake and sleep functions of the buildings that changed.
- `void release(const std::string& source)`: Takes away the buildings `source` made.
- `size_t size() const`: How many buildings scripts made.
- `const Dormancy& logic() const`: The logic underneath, read only.
