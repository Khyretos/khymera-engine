# Agents, CLI and MCP

The engine is made to be used by an AI agent as well as by a person. An agent should never have to ask a question
this manual answers. This page lists every way to drive the engine without a mouse.

## Things an agent reads

| What | Where |
|---|---|
| Rules and which skill fits which job | `AGENTS.md` (Claude Code reads it through `CLAUDE.md`) |
| Skills: make a game, Lua scripting, check and debug, explain, C++ module | `docs/skills/*/SKILL.md` |
| The whole Lua API, machine-readable | `engine/api/kke_lua_api.json`, and `engine/api/lua/*.lua` for lua-language-server |
| The whole C++ API | `python3 tools/docs_site/manual.py cpp --json out.json` (name, kind, header, line, signature, comment), or `tools/api_index/cpp_index.py` with libclang |
| Examples for each function | `engine/api/kke_examples.json` (every cookbook recipe that calls it) |
| What the engine learned | `docs/lessons/` (`tools/lessons/lessons.py find "query" --json`) |
| Everything in one file | `llms-full.txt` on the docs site, `llms.txt` as the index |
| This manual | `docs/manual/` |

## Things an agent runs

| Command | What it does |
|---|---|
| `tools/new_game NAME` | Makes a project from the template |
| `tools/check_game NAME` | Runs it a few seconds with no screen, prints script output, every warning and error with file and line, then OK or FAILED; `--shot f.jpg`, `--keys "e space"`, `--pad`, `--frames N --record/--replay` for repeatable runs |
| `tools/runner/kkrun build|tests|demo NAME|shots A B|all` | One command per job and one PASS/FAIL line, for a small local model |
| `build/bin/tools/kke_lua_check` | The Lua checker ([LUA_CHECK.md](../LUA_CHECK.md)) |
| `python3 tools/project/kke_project.py list` / `sync NAME` | Lists projects; makes a project open in VS Code with no red squiggles |
| `python3 tools/api_index/lua_index.py --check` | Fails when the Lua API docs are out of date |
| `python3 tools/docs_site/manual.py check` | Fails when the manual, the recipes or the C++ documentation fall behind |
| `python3 tools/ci/check_layer.py` | Fails when a game includes a library header |
| `./kke game NAME`, `./kke demo NAME`, `./kke editor` | Starts a program |
| `build/bin/tools/kke_server` | The dedicated server, headless ([SERVER_HOSTING.md](../SERVER_HOSTING.md)) |

The editor is also scriptable from inside the running game: the `editor` Lua table ([editor](editor.md)).

## MCP (Model Context Protocol)

An MCP server lets an agent call the engine as tools instead of parsing text. What exists and what does not:

| Server | State |
|---|---|
| **Lessons** (`find_lessons`, `get_lesson`, `lessons_for_task`, `rules`, `list_areas`) | Designed, not built: [lessons/MCP_PLAN.md](../lessons/MCP_PLAN.md). The database it serves exists. |
| **Engine and editor** (the goal: one executable, bind an MCP or a CLI to it, like Godot) | Not built. See the plan below. |

### Plan for the engine and editor MCP

The same one-executable idea as Godot: `kke_editor --mcp` speaks MCP over stdio and drives the running editor. Every tool is
a thin wrapper over something that already exists, so nothing new has to be invented:

| Tool | Wraps |
|---|---|
| `list_projects`, `open_project` | `kke_project.py list`, `GameManifest` |
| `run_check` | `tools/check_game` (returns the printed lines and OK/FAILED) |
| `screenshot` | `check_game --shot`, the editor's own capture |
| `lua_api_search`, `cpp_api_search` | `kke_lua_api.json`, `manual.py cpp --json` |
| `read_file`, `write_file`, `problems` | the Code tab, the Problems list |
| `editor_command` | any command id from the command palette |
| `lua` | the `editor` and `play` Lua tables with undo |
| `find_lessons` | the lessons server above |

This is a task for the editor thread; it is listed here so the manual says where it is going. Until it exists, an agent
works through the shell commands in the table above, which already cover build, run, check, screenshot and API lookup.
