# khy/ScriptWfc.h

Credit: see khy/Wfc.h. ScriptWfc: Wave Function Collapse for Lua scripts, wfc.* (docs/WFC.md, task 162).

- `class ScriptWfc`: Wave Function Collapse for Lua scripts (wfc.*).
- `void bind(ScriptVM& vm)`: Adds the wfc.* functions to a script.
- `void update(ScriptVM& vm)`: Hands finished jobs to their callbacks (on the main thread).
- `void release(const std::string& source)`: `source` was unloaded: its jobs are cancelled, its recipes forgotten.
- `struct Kept`: A recipe kept by a script and the result of its last run.
- `const std::vector<Kept>& recipes() const`: The recipes kept.
- `size_t running() const`: How many runs are going.
- `static wfc::Recipe readRecipe(lua_State* L, int index, const char* what)`: Reads a wfc.solve{} table at `index` into a recipe (raises a Lua error on a mistake).
- `static void pushResult(lua_State* L, const wfc::Built& built, const wfc::Outcome& out)`: Pushes the result table scripts get.
