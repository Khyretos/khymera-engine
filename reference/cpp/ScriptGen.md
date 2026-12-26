# khy/ScriptGen.h

ScriptGen: the world generators for Lua scripts, gen.* (khy/Gen.h, docs/WORLD_GENERATORS.md, task 170).

- `class ScriptGen`: The world generators for Lua scripts (gen.*).
- `void bind(ScriptVM& vm)`: Adds the gen.* functions to a script.
- `void update(ScriptVM& vm)`: Hands finished jobs to their callbacks (on the main thread).
- `void release(const std::string& source)`: `source` was unloaded: its jobs are cancelled, its runs forgotten.
- `struct Kept`: A generator a script made with the settings it used.
- `const std::vector<Kept>& recent() const`: The generators made lately.
- `size_t running() const`: How many runs are going.
- `static void pushResult(lua_State* L, const gen::Generator& g, const gen::Params& params, const gen::Result& r)`: The result table scripts get (see docs/api/lua/gen.yaml).
