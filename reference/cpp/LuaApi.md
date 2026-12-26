# khy/LuaApi.h

What a Lua binding takes, gives back and does, written next to the binding itself (ScriptVM::registerFunction(ApiFunction, fn)), so tools built on the bindings can't fall behind them. The node graph builds its whole library from these (khy/NodeGraph.h, docs/PLAY_TO_MAKE.md): a new documented binding is a new node, with no second list to update.

- `struct ApiParam`: One parameter of a Lua function: its name, type and what it means.
- `struct ApiFunction`: One Lua function: its table, name, parameters and results.
- `std::string qualifiedName() const`: The full name, such as play.spawn.
- `struct ApiEvent`: An event scripts hook with hook.Add(name, id, function(e) ... end). Every engine event passes one table; `fields` are its keys.
