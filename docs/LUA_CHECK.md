# Checking Lua scripts

The engine checks game scripts before they run. It finds:

- syntax errors;
- engine functions that don't exist, wrong argument counts and misspelled hooks;
- things the sandbox doesn't have (`load`, `require`, `io`, `os`);
- loops that can never end and functions that always call themselves;
- the usual Lua slips: typo'd globals, unused locals, unreachable code.

The editor shows the results as squiggles and in the Problems panel. `khy_lua_check` prints them, and CI can fail on them.

The check reads the script and never runs it, so a script can't hang the checker or change anything.

While a script runs, the ScriptVM still has its own guards (see [SCRIPTING.md](SCRIPTING.md), "Safety"):

- an instruction budget per call, which stops a loop that never ends;
- a memory cap;
- a broken hook is skipped, and the rest of the game keeps going.

When one of these stops a script, the report says which file and line it stopped on. The editor shows it next to what the checker found, as a `lua-runtime` problem (codes R001 to R004 below).

## On the command line

```sh
khy_lua_check games/my_game/scripts              # every .lua under the folder
khy_lua_check games/my_game/scripts --strict     # warnings count as errors (CI)
khy_lua_check a.lua --json                       # {"diagnostics": [...]} for other tools
khy_lua_check scripts --hints --style            # also unused names, trailing spaces, long lines
khy_lua_check scripts --game games/cookbook      # also knows the tables that game's own C++ adds
khy_lua_check scripts --globals view,player      # or name extra globals yourself
khy_lua_check scripts --ignore L212,K107         # leave codes out (a prefix such as L2 leaves out a group)
khy_lua_check --tokens a.lua                     # the highlighting the editor gets
khy_lua_check --codes                            # every code with its tip
```

It prints one problem per line, like a compiler, then a count:

```
games/my_game/scripts/main.lua:12:11: warning: physics.boxx is not an engine function; did you mean physics.box? [K101]
1 file: 0 errors, 1 warnings, 0 notes
```

It exits with 0 when there are no errors, 1 when there are errors, and 2 for a bad command line. It is built with the engine (`cmake --build build --target khy_lua_check`) and needs no other files: the checker and the API index are built into it.

## In C++ (the editor, tools)

```cpp
#include "khy/LuaCheck.h"

std::vector<khy::Diagnostic> problems = khy::luaCheckFile("games/my_game/scripts/main.lua");
auto [diagnostics, tokens] = khy::defaultLuaChecker().analyze(code, "main.lua", opts); // after an edit
std::string hover = khy::defaultLuaChecker().hoverText("lua:physics.box");           // signature + tip
```

- `khy/Diagnostic.h` has the shared problem type. It has no Lua in it, and the same type carries node graph and C++ problems.
- `LuaCheckOptions` sets the following:
  - `strict`: warnings become errors.
  - `hints`: report hints too, which the editor shows faded.
  - `style`: whitespace and line length checks.
  - `globals`: extra names a script may read.
  - `ignore`: codes to leave out.
- `LuaChecker::extraGlobals(vm.state())` lists the tables a running game added that the index doesn't have (the cookbook's `view`). Pass them as `globals`.
- `fileStamp(path)` tells a watcher that a file changed, so it can check the file again on save.

Speed: a 435-line script takes about 30 ms to check in the cloud test machine's debug build. All 49 scripts in the repository take 0.4 s together. That is fast enough to run on save, or after a short pause in typing, but not on every key press.

### The JSON

`--json` and `khy::toJson` write one object per problem:

| key | what |
|---|---|
| `source` | who found it: `lua-check`, `lua-runtime`, `node-graph`, `cpp`, `log` |
| `file` | the path as given |
| `line`, `col`, `end_line`, `end_col` | 1-based. Columns count bytes of the UTF-8 line, and the end column is the last byte, included. Line 0 means the whole file. |
| `severity` | `error`, `warning`, `info`, `hint` |
| `code` | the stable code below, for docs, filters and ignore lists |
| `message` | one line: what is wrong, and what to do where possible |
| `tip` | under 90 characters, the same for every problem with this code: the tooltip |
| `fix` | optional `{line, col, end_line, end_col, text, title}`: replace that range with `text` (the editor's lightbulb) |
| `related` | optional `[{file, line, col, message}]`: other places that explain it, such as the start of a block that is not closed, or a traceback |
| `node_id`, `pin` | node graph problems only: the node and pin it is about |

### Highlighting

`luaTokens(code)` returns every token with its line, byte column, length and one of these kinds:

| kind | for |
|---|---|
| `keyword` | `local`, `function`, `if`, `end`, `true`, `nil`, ... |
| `string` | quoted strings and long strings (a long string or comment gives one token per line) |
| `number` | numbers |
| `comment` | comments |
| `operator` | punctuation and operators |
| `local` | a local, parameter or loop variable |
| `global` | a Lua global the sandbox has (`print`, `math`), `shared`, or a global the script sets |
| `api_table` | an engine table (`physics`); `id` is `lua-table:physics` |
| `api_function` | an engine function (`physics.box`, `Vec`); `id` is `lua:physics.box`, for the hover |
| `hook_name` | the `"Think"` in `hook.Add("Think", ...)`; `id` is `lua-hook:Think` |
| `deprecated` | an engine function marked deprecated (the editor strikes it through) |
| `unknown` | a global or engine function that does not exist |
| `error` | where reading stops (an unfinished string) |
| `name` | any other name (a field, a method) |

Names get their kinds from the same scope analysis the checker uses. A local `physics` that hides the engine's table is a `local`, not an `api_table`.

## Where the rules come from

- **Syntax** uses Lua 5.5's own parser, so "it checks" means "it loads". luacheck's parser gives the better position and names the block that is not closed. What Lua 5.5 added (`global` declarations, `local <const> a, b`, `function f(...args)`) is read by both; assigning to a `for` loop variable, which 5.5 refuses, is a K001.
- **The engine API** comes from the documented index, `engine/api/khy_lua_api.json`, which `tools/api_index/lua_index.py` makes from `docs/api/lua/*.yaml` and the bindings themselves (see [API_INDEX.md](API_INDEX.md)). Argument counts are checked only for functions whose docs have been reviewed. Drafts guess their arguments from the C++, and a guess is not enough to call a call wrong.
- **luacheck** handles the usual slips. It is MIT licensed, by Peter Melnichenko and the lunarmodules contributors, and kept in `third_party/luacheck` (see [DEPENDENCIES.md](DEPENDENCIES.md)). Its codes keep their numbers with an `L` in front, and its documentation explains each one: <https://luacheck.readthedocs.io/en/stable/warnings.html>.
- **The engine's own rules** (K codes) live in `engine/src/lua_check/khy_check.lua`. That is Lua, so a new rule is a few lines of Lua plus a test in `tests/test_lua_check.cpp`.

Globals a script sets at its top level are fine, because every script has its own globals. A global set inside a function is reported (L111), since it usually should have been a `local`.

## The codes

Each code below has a severity and a tip. The tip is the editor's tooltip, and `khy_lua_check --codes` prints the same list. Strict mode turns warnings into errors.

### Engine rules (K)

| code | severity | what | example |
|---|---|---|---|
| `K000` | error | The checker itself failed. The script may still be fine; please report it. | |
| `K001` | error | Syntax error: Lua can't read the script, so nothing else in it is checked yet. | `if x then print(x)` with no `end` |
| `K002` | error | The file could not be read. | |
| `K101` | warning | No such engine function. It is nil, so calling it is an error. Comes with a "did you mean" and a fix. | `physics.boxx(...)` |
| `K102` | warning | Too few arguments for a reviewed engine function. | |
| `K103` | warning | More arguments than the function takes; the extra ones are ignored. Marks the first extra one. | `Vec(1, 2, 3, 4)` |
| `K104` | warning | Looks like a misspelt engine hook in `hook.Add` / `hook.Remove`, with a fix. A name that resembles no engine hook is taken as the script's own event and not reported. | `hook.Add("Thnik", ...)` |
| `K105` | error | Not in the script sandbox: `load`, `loadfile`, `dofile`, `require`, `io`, `os`, `debug`, `package`, `string.dump`, and the Lua 5.1 names `unpack`, `setfenv`, `getfenv`, `loadstring`, `module`. The message says what to use instead. | `os.time()`: use `khy.time` |
| `K106` | warning | The function is deprecated. It still works, but the message names the newer one. | |
| `K107` | info | The function is experimental and may change in a later engine version. | `breakable.ball` |
| `K108` | error | Writing to an engine table. They are read-only, so this is an error when it runs. | `physics.gravity = 3` |
| `K109` | warning | A colon on an engine table passes the table as the first argument. The fix makes it a dot. | `physics:box(...)` |
| `K110` | error | A `while true` or `repeat ... until false` loop with no `break`, `return`, `goto`, `error()` or `coroutine.yield()` inside, and no call to the script's own functions (which might yield). It never ends; the budget would stop the script. | `while true do print("x") end` |
| `K111` | warning | A loop whose condition reads only locals that nothing in the loop changes. Once it starts, it never stops. Not reported when the condition reads a field, a call or `#t`, which can change without an assignment. | `while i < 10 do print(i) end` |
| `K112` | error | A numeric `for` with step 0, which Lua stops with an error. | `for i = 1, 10, 0 do` |
| `K113` | error | A function that calls itself before anything can stop it (no `if`, loop or `return` comes first), so it can never finish. | `local function f(n) return f(n - 1) end` |
| `K114` | error | `rawget(_G, "console")` (or `_ENV`) for an engine table. A script's environment inherits the engine tables through its metatable, so `rawget` skips them and gives nil, and code behind `if console then` never runs (every KD and CB console command went unregistered this way, G660). Write the name itself. tools/ci/check_lua_engine_rawget.py scans the whole tree for it. | `local con = rawget(_G, "console")` |
| `K115` | error | Two or more names set from one `and`/`or` whose right side is a call: `local id, why = models and models.load(p)`. Lua cuts a call to its first result inside an expression, so every name after the first is always nil (KD lost load errors this way twice, 14 Dec). Write it in two lines: `local id, why` then `if models then id, why = models.load(p) end`. tools/ci/check_lua_and_multi.py scans the whole tree for it. | `local a, b = f and f(x)` |

### Runtime stops (R, from the ScriptVM)

These come from a script that ran, not from the checker. They have source `lua-runtime`; `ScriptVM::toDiagnostic` and `ScriptVM::diagnostics()` make them, and the log line starts with `file:line:`.

| code | severity | what |
|---|---|---|
| `R001` | error | The script ran past its instruction budget in one call (an endless loop) and was stopped. The line is where it was running when stopped. Its hooks and timers are removed until it is fixed and saved. |
| `R002` | error | The script ran out of memory (64 MB by default) and was stopped. |
| `R003` | error | A Lua error. The traceback's Lua frames come as `related` places. |
| `R004` | error | `coroutine.yield()` where there is no coroutine. |

### Node graphs (G, from the node graph compiler)

These come from `NodeGraph::compile`. They have source `node-graph`, carry the node's id in `nodeId` and, for a problem with one input, the pin's name in `pin`, so the editor can mark the node and the socket. `graphDiagnostics()` makes them; `checkCompiledGraph()` adds the Lua checker's findings on the generated code, moved onto the node that made that line.

| code | severity | what |
|---|---|---|
| `G001` | error | This block isn't in this version of the engine. |
| `G002` | error | A "When" starts a chain; inside a block, Start does that. |
| `G003` | hint | Not connected to a "When" or Start, so it never runs. |
| `G004` | error | The typed value isn't the kind this input takes. |
| `G005` | error | This input has no default: connect something or type a value. |
| `G006` | error | The wire leads to a node that was removed. |
| `G007` | error | Wires can't cross a block's edge; pass the value in through an input. |
| `G008` | error | The wire carries a different kind of value than this input takes. |
| `G009` | error | The values feed each other in a circle, so none can be worked out. |
| `G010` | error | This value belongs to another "When"; use it in that chain. |
| `G011` | error | This value comes from a step that hasn't run yet at this point. |
| `G012` | error | The graph can't work out this value. |
| `G013` | error | The arrows loop back on themselves, so the chain would never stop. |
| `G014` | error | Too many steps inside each other; split it up with a block. |
| `G015` | error | This block uses itself, so it would never end. |
| `G016` | error | This block lost its Start; add one so it knows where to begin. |
| `G017` | error | This node gives a value; it can't be a step in a chain. |

### luacheck rules (L)

| code | severity | what |
|---|---|---|
| `L011` | error | Syntax error (reported as K001) |
| `L111` | warning | Setting a global inside a function: did you mean a local? |
| `L112` | warning | Changing a field of a global that is never set |
| `L113` | warning | Reading a global that is never set: a typo, or a missing local. Comes with a "did you mean" when a known name is close. |
| `L121` | error | Setting a read-only global |
| `L122` | error | Setting a field of a read-only global |
| `L131` | hint | A global that is set but never used |
| `L142` | error | Setting a field of a read-only table |
| `L143` | warning | Reading a field that does not exist (of a standard library table: `math.florr`) |
| `L211` | hint | Unused local |
| `L212` | hint | Unused argument (name it `_` to say so) |
| `L213` | hint | Unused loop variable |
| `L221` | warning | A local that is read but never set: always nil |
| `L231` | hint | A local that is set but never read |
| `L232` | hint | An argument that is set but never read |
| `L233` | hint | A loop variable that is set but never read |
| `L241` | hint | A local that is changed but never read |
| `L311` | hint | A value overwritten before anything reads it |
| `L312` | hint | An argument overwritten before anything reads it |
| `L313` | hint | A loop variable overwritten before anything reads it |
| `L314` | warning | The same field twice in one table constructor: the first value is lost |
| `L321` | warning | Reading a local before anything sets it |
| `L331` | warning | Changing a local before anything sets it |
| `L341` | warning | Changing a field of a local that is nil there |
| `L411` | info | Declaring a local again in the same scope |
| `L412` | info | Declaring an argument again |
| `L413` | info | Declaring a loop variable again |
| `L421` | info | A local hides another local |
| `L422` | info | An argument hides a local |
| `L423` | info | A loop variable hides a local |
| `L431` | info | A local hides an outer local (an upvalue) |
| `L432` | info | An argument hides an outer local |
| `L433` | info | A loop variable hides an outer local |
| `L511` | warning | Code that can never run |
| `L512` | warning | A loop that runs at most once |
| `L521` | hint | A label nothing jumps to |
| `L531` | warning | More names than values: the last names get nil |
| `L532` | warning | More values than names: the extra values are dropped |
| `L541` | hint | An empty `do ... end` |
| `L542` | hint | An empty `if` branch |
| `L551` | hint | An empty statement (a stray `;`) |
| `L561` | info | A function with many branches (only with a complexity limit set) |
| `L571` | warning | A numeric `for` that counts down without a negative step, so it never runs |
| `L581` | hint | `not (a == b)` reads better as `a ~= b` |
| `L582` | warning | `not a == b` is `(not a) == b` |
| `L611` | hint | A line with only spaces (style) |
| `L612` | hint | Spaces at the end of a line (style) |
| `L613` | hint | Spaces at the end of a string (style) |
| `L614` | hint | Spaces at the end of a comment (style) |
| `L621` | hint | Mixed tabs and spaces in the indent (style) |
| `L631` | hint | A line longer than the limit (style, 120 by default) |

## Leaving a problem out in the script

luacheck's inline comments work:

- `-- luacheck: ignore 212` on a line leaves that line's L212 out.
- `-- luacheck: globals view` lets the rest of the file read `view`.

To leave out engine codes, use the `ignore` option (`--ignore K107`).
