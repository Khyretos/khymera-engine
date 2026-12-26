# khy/ApiDocs.h

The engine's Lua API as documentation: every table, function and hook with its signature, parameters, sources and the cookbook recipes that use it, and the recipes themselves. Read from the index built into the engine (engine/api/khy_lua_api.json and khy_examples.json, made by tools/api_index/), so the editor's Docs panel and F1 need no files. Empty when the engine is built without Lua.

- `struct Param`: One parameter or return value of a function: its name, type, what it is, and whether it can be left out.
- `struct Where`: A place in the source: "engine/src/ScriptVM.cpp", 106. Recipe paths are relative to the repository.
- `struct Entry`: One table, function or hook of the Lua API, as the Docs panel and F1 show it.
- `enum class Kind`: What the entry documents.
- `struct Recipe`: One cookbook recipe: its file, title, summary, where it sits in the cookbook, its picture and the calls it uses.
- `const std::vector<Entry>& entries()`: Every entry of the index, tables first, in the index's order.
- `const std::vector<Recipe>& recipes()`: Every cookbook recipe the index knows.
- `const Entry* find(std::string_view name)`: "timer.Create", "Vec", "Think" or a table name: its entry, or null. A bare word the index doesn't know is tried as the end of a qualified name when only one entry ends that way ("Create" alone is ambiguous: null).
- `std::vector<const Entry*> search(std::string_view words, size_t most = 200)`: Entries whose name, tip or doc hold every word of `words` (any case), best matches first: a name that starts with the words, then one that contains them, then the tip, then the doc.
- `const Recipe* recipeFor(std::string_view path)`: The recipe for a path from Where::path ("docs/cookbook/recipes/astar.lua"), or null.
