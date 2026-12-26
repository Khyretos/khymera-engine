# khy/ScriptStore.h

Lua scripts keeping what outlives a session (docs/SCRIPTING.md "Saving"): a high score, what a player unlocked, the blocks someone built.

- `class ScriptStore`: Keeps what scripts want to outlive a session: scores, settings and so on.
- `void bind(ScriptVM& vm)`: Adds store.* and saves.* to `vm`. The ScriptStore must outlive the vm's use of it.
- `const std::string& collection() const`: The name of the collection.
- `const std::string& url() const`: Where it is kept.
- `storage::Store* store()`: Null until first used, or when it couldn't be opened (error() says why).
- `const std::string& error() const`: why the store couldn't be opened
- `SaveSlots* saveSlots()`: The save slots (saves.*), made on first use; null when the store can't be opened.
- `static std::string collectionFor(const std::string& game)`: "lua." + `game`, made a valid collection name.
