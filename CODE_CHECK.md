# The built-in file checker (`khy check FILE`)

Task 236. One checker that the editor, the command line and the AI tools all call, with **nothing to install**.

```bash
./khy check games/my_game/scripts/main.lua      # one file
./khy check games/my_game                        # every checkable file in a folder (hidden folders such as .git and .khy are skipped)
./khy check games/my_game --json                 # { ok, files, errors, warnings, diagnostics: [...] }
```

From C++: `khy::code::checkFile(path)` in `khy/CodeCheck.h` returns `std::vector<khy::Diagnostic>` (the same type the Problems
panel and the Code tab use; positions are 1-based, line 0 means the whole file). `khy::code::check(lang, text, file)` is the
same for text that is not on disk (what the editor does while you type).

| File | What is checked | Codes |
|---|---|---|
| `.lua` | syntax with Lua's own parser, engine functions and hooks (`did you mean`), lockups, luacheck's globals/unused/shadowed | `K...`, `L...` (docs/LUA_CHECK.md) |
| `.json` `.jsonc` `.tmj` `.tsj` | the first parse error (comments allowed, as the engine reads them) | `J001` |
| `.yaml` `.yml` | tabs in the indent, then yaml-cpp (the parser the engine reads data files with): line and column of the first error | `Y001`, `Y002` |
| `game.json` | `id` and `title` are text, `modules` / `packs` / `tags` are lists of text | `G001`..`G004` |
| `.jsonl` | one JSON value a line (the project's history log) | `J002` |
| `.db` `.sqlite` `.sqlite3` | SQLite read-only: `integrity_check`, `foreign_key_check`; the file is not changed | `D001` |
| `.rml` `.xml` `.html` `.rcss` | tags that do not close, unbalanced braces | `M...` |
| C++ and the rest | **not checked here** (clangd does C++ in the editor) | |

Exit code: 0 no errors, 1 errors, 2 bad command line. `--strict` counts warnings as errors.

## Could a C++ checker be bundled? (measured 2026-11-25)

| Option | Size added | What it finds | Verdict |
|---|---|---|---|
| **tree-sitter + tree-sitter-cpp** (BSD/MIT, C) | **about 5.7 MB** object code (parser tables 5.5 MB, runtime 0.2 MB, measured with gcc -O2); a few MB less with -Os | Syntax only: unbalanced braces, missing `;`, broken declarations. No types, no missing includes, no unknown names | Worth bundling. Small, fast, no install, enough for "your C++ file does not even parse". Not done yet: a separate step |
| **libclang** (the C API; what clangd is built on) | **63.7 MB** `libclang.so` unpacked (24.5 MB compressed; the 18.1.1 build from PyPI, measured) plus clang's builtin headers (about 10 MB, needed to find `<stddef.h>` and friends) and the project's include paths | Real compiler errors and warnings, with types | Too big to ship in every editor download; fine as an optional download |
| **clang libTooling** (static) | Not measured here; a static clang tool is normally 100 MB or more and links in LLVM | The same as libclang plus refactoring and AST queries | No: the build alone is hours and the binary large. Nothing libclang does not give for this purpose |
| **clangd** (what the Code tab uses now through LSP) | Not bundled: the editor finds it on the PATH or offers a download | Everything above, live, with completion | Already the plan for C++ errors |

So: Lua, JSON, YAML, game.json, jsonl and databases are built in now. A built-in C++ syntax check would be tree-sitter
(about 6 MB); real C++ errors stay with clangd.
