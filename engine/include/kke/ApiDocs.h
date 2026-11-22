#pragma once
// The engine's Lua API as documentation: every table, function and hook with its signature, parameters, sources and
// the cookbook recipes that use it, and the recipes themselves. Read from the index built into the engine
// (engine/api/kke_lua_api.json and kke_examples.json, made by tools/api_index/), so the editor's Docs panel and
// F1 need no files. Empty when the engine is built without Lua.
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace kke::apidocs {

// One parameter or return value of a function: its name, type, what it is, and whether it can be left out.
struct Param {
    std::string name, type, doc;
    bool optional = false;
};
// A place in the source: "engine/src/ScriptVM.cpp", 106. Recipe paths are relative to the repository.
struct Where {
    std::string path;
    int line = 0;
};
// One table, function or hook of the Lua API, as the Docs panel and F1 show it.
struct Entry {
    // What the entry documents.
    enum class Kind { Table, Function, Hook } kind = Kind::Function;
    std::string id;        // "lua:timer.Create", "lua-table:timer", "lua-hook:Think"
    std::string table;     // "timer" (empty for a hook)
    std::string qualified; // "timer.Create", "Vec", "Think"
    std::string signature; // "timer.Create(name, delay, reps, fn)"
    std::string tip;       // one line
    std::string doc;       // the paragraph
    std::string example;   // code to copy
    std::string stability, side;
    std::vector<Param> params, returns;
    std::vector<std::string> errors;
    std::vector<Where> sources;  // where the engine implements it
    std::vector<Where> examples; // where cookbook recipes use it
};
// One cookbook recipe: its file, title, summary, where it sits in the cookbook, its picture and the calls it uses.
struct Recipe {
    std::string id, file, title, summary, chapter, page, picture;
    std::vector<std::string> functions; // what it uses
};

// Every entry of the index, tables first, in the index's order.
const std::vector<Entry>& entries();
// Every cookbook recipe the index knows.
const std::vector<Recipe>& recipes();
// "timer.Create", "Vec", "Think" or a table name: its entry, or null. A bare word the index doesn't know is tried as
// the end of a qualified name when only one entry ends that way ("Create" alone is ambiguous: null).
const Entry* find(std::string_view name);
// Entries whose name, tip or doc hold every word of `words` (any case), best matches first: a name that starts with
// the words, then one that contains them, then the tip, then the doc.
std::vector<const Entry*> search(std::string_view words, size_t most = 200);
// The recipe for a path from Where::path ("docs/cookbook/recipes/astar.lua"), or null.
const Recipe* recipeFor(std::string_view path);

} // namespace kke::apidocs
