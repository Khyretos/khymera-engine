# The API index

The engine's Lua and C++ APIs are kept in machine-readable form, for:

- the editor (autocomplete, hover tips, the API browser, the Lua checker);
- lua-language-server, for people who write scripts in another editor;
- the docs site.

Both indexes are made from the code itself, so they can't fall behind it.

| file | what | kept in the repo? |
|---|---|---|
| `engine/api/khy_lua_api.json` | every Lua table, function, hook and value type, with docs, examples and stable ids | yes; CI checks it is current |
| `engine/api/lua/*.lua` | the same as LuaCATS annotations (`---@meta`) for lua-language-server | yes |
| `<build>/api/khy_cpp_api.json` | every public declaration under `engine/include/khy`, with docs from the comments | no: made from the headers (about 6 MB) |

## Lua: how it is made

**Never edit the generated files by hand** (`engine/api/khy_lua_api.json`, `engine/api/lua/*.lua`,
`engine/api/khy_examples.json`, `engine/src/CodeCppApi.cpp`, `engine/src/CodeApiNames.cpp`,
`engine/src/modules/EditorSearchIndex.inc`, `engine/src/EditorIconNames.cpp`): the index records each binding's source
line, so any C++ edit near a binding changes it. After a change, regenerate them all and check them in with it:

```sh
python3 tools/ci/check_generated.py --fix   # remakes every generated file (cloud, PC or CI: no build needed)
python3 tools/ci/check_generated.py         # the gate (CI, BUILD on intake): fails on any drift or hand edit (G695)
```

```sh
python3 tools/api_index/lua_index.py            # writes engine/api/khy_lua_api.json and engine/api/lua/*.lua
python3 tools/api_index/lua_index.py --check    # CI: fails when they are out of date or a doc is wrong
python3 tools/api_index/lua_index.py --report   # documented, drafted and missing, per table
python3 tools/api_index/lua_index.py --strict   # also fails on drafts (once every table is reviewed)
python3 tools/api_index/draft.py <table>        # starts docs/api/lua/<table>.yaml from the C++
python3 tools/api_index/show.py <table>         # prints each binding's C++, for writing its docs
```

The index comes from three sources:

1. **What exists** comes from the C++ (`tools/api_index/lua_scan.py`), never by hand. It reads:
   - every `registerFunction("table", "name", ...)`;
   - the documented `ApiFunction` lists (`play`, `rules`, `order`, `ai`);
   - `fsm`'s `api(...)` entries;
   - the bindings registered in a loop (the sky knobs);
   - the Lua half of the scripting layer in `ScriptVM.cpp` (`hook`, `timer`, `Vec`).

   A binding with no docs is an error in `--check`. A doc for a binding that no longer exists is an error too.
2. **What it does** is written by hand in `docs/api/lua/<table>.yaml`, one file per table. `_types.yaml` has the value types (`Vec`, and the aliases `Thing`, `BodyId`, `Color`, ...). `_hooks.yaml` has the events scripts can hook.
3. **Examples** are every cookbook recipe and game script that calls the function, found by searching for `table.name(`. Cookbook recipes come first (`tools/docs_site/run_recipes.py` runs them, so they are tested). At most six per function.

### The YAML

```yaml
table: sky
module: ScriptModule          # where the bindings live
tip: The living sky's knobs.  # one sentence, under 90 characters: the tooltip
doc: |                        # the full text: hover, API browser, docs site
  How alive the sky is ...
page: docs/MOODS.md           # the guide page for this table
functions:
- name: cloudGlow
  tip: Sunset light on the clouds' undersides, 0..2 (0 = off).
  doc: Around sunset the low sun lights the clouds' undersides warm orange to pink.
  params: [{name: amount, type: number|boolean, optional: true, doc: "0..2; omit to read"}]
  returns: [{name: amount, type: number, doc: "When read: the value now"}]
  # optional: example (Lua), details, see, errors, since,
  # stability: experimental, deprecated: "use sky.x", side: client|server|both
```

Rules that `--check` enforces:

- every function has a `doc`;
- every `tip` is 90 characters or less;
- every param has a `doc`;
- every type is known (Lua's own types, the `_types.yaml` names, `HookName`, `|` for either and `[]` for a list).
- `returns` lists as many values as the binding gives back at most. The check reads the binding's `return N;` lines, and skips a binding that returns through a helper (`return fail(...)`). Where the code is right to give back more than the docs list, put `returns_vary: true` on the function.

`optional: true` means the Lua code really treats the argument as optional (`luaL_opt*` or a nil check). A default the node editor fills in doesn't make it optional.

A table whose docs are still being written has `review: draft`. Draft entries are in the index, so autocomplete knows them, but the Lua checker doesn't trust their argument counts (docs/LUA_CHECK.md).

### The JSON

```json
{
  "version": 1,
  "counts": {"functions": 551, "documented": 153, "draft": 398, "missing": 0},
  "tables": [{
    "id": "lua-table:sky", "name": "sky", "module": "ScriptModule", "tip": "...", "doc": "...",
    "functions": [{
      "id": "lua:sky.cloudGlow", "name": "cloudGlow", "qualified": "sky.cloudGlow",
      "signature": "sky.cloudGlow(amount?) -> amount",
      "tip": "...", "doc": "...",
      "params": [{"name": "amount", "type": "number|boolean", "optional": true, "doc": "..."}],
      "returns": [{"name": "amount", "type": "number", "doc": "..."}],
      "side": "client", "sources": ["engine/src/modules/ScriptBindings.cpp:1234"],
      "stability": "stable", "deprecated": "use ... (only when deprecated)",
      "example": "sky.cloudGlow(1.5)  (a hand-written one, when the YAML has it)",
      "examples": [{"path": "docs/cookbook/recipes/living_sky.lua", "line": 7}],
      "errors": ["what the Lua error says when it is called wrong"],
      "node": "the node graph's title for it, when it is a node",
      "review": "draft (only while it is one)"
    }]
  }],
  "hooks": [{"id": "lua-hook:Think", "name": "Think", "side": "both", "tip": "...", "doc": "...", "args": [...]}],
  "types": [{"id": "lua-type:Vec", "name": "Vec", "kind": "class", "fields": [...], "methods": [...]}]
}
```

**Ids** are stable, so the editor, the docs site and diagnostics can link to an entry:

| id | what |
|---|---|
| `lua:table.fn` | a function |
| `lua-table:x` | a table |
| `lua-hook:Name` | a hook |
| `lua-type:Vec` | a value type |
| `cpp:khy::Class::method` | a C++ declaration |

**side** says where a binding exists:

- `client`: the game, in ScriptModule.
- `server`: the dedicated server, in ServerScripts.
- `both`: the bindings in ScriptVM, ScriptCalls, ScriptTables, ScriptStore and ScriptBreakables.

### lua-language-server

`engine/api/lua/` is a LuaCATS library. To use it in VS Code or Neovim, point lua-language-server at it:

```json
{ "workspace.library": ["<engine>/api/lua"], "runtime.version": "Lua 5.5" }
```

The engine runs Lua 5.5. A lua-language-server from before it knew 5.5 refuses that value: write `"Lua 5.4"` there, the engine API reads the same.

That gives autocomplete, hover docs, parameter hints and type warnings for every engine table, hook name (`HookName`) and `Vec`.

## C++

```sh
python3 tools/api_index/cpp_index.py -p build     # writes build/api/khy_cpp_api.json
```

It needs libclang's Python bindings (Apache-2.0 with LLVM exception: `apt install python3-clang libclang-dev`) and a configured build directory for the include paths. Every header in `engine/include/khy` is parsed in one translation unit. Each entry has:

- `id` (`cpp:khy::AnimPlayer::play`; overloads add their parameter types, `cpp:khy::f(int)`);
- `kind`, `name`, `qualified`, `signature`;
- `include` (the `#include` line), `header`, `line`;
- `doc`: the `//` comment block right above the declaration, or the comment after it on the same line;
- `tip`: the doc's first sentence, cut at 90 characters;
- `params` with defaults, `returns`, `bases`, enum `values`;
- `stability` (experimental when the doc says so), `deprecated` (from `[[deprecated]]`).

The icon constants (`khy::ui::icons::*`) are grouped into one entry per icon set.

That index is for tooltips and the API browser. Real C++ autocomplete and diagnostics come from clangd reading the build's `compile_commands.json` (Apache-2.0 with LLVM exception). That is what the editor's C++ pane runs.

## For the editor

| want | read |
|---|---|
| Lua autocomplete | `tables[].functions[]`: `qualified`, `signature`, `tip` |
| Lua hover | `LuaChecker::hoverText(id)`, or the entry's `signature` + `doc` |
| hook names after `hook.Add("` | `hooks[]` |
| highlighting and squiggles | `khy::LuaChecker::analyze` (docs/LUA_CHECK.md) |
| C++ tooltips and API browser | `<build>/api/khy_cpp_api.json` |
| C++ autocomplete and errors | clangd |
| the Examples page, "see it in maze.lua" | `engine/api/khy_examples.json` (`examples[]`, `byFunction`, `byTable`), made by `tools/api_index/examples_index.py`; the page is [EXAMPLES.md](EXAMPLES.md) |

CI runs `lua_index.py --strict --check` and `examples_index.py --check` (the `api-docs` job), so the index can't fall behind the engine.
