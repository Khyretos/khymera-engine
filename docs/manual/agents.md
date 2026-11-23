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
| `./kke <command> [--json]` | **The one door** (task 227): projects, project, new, build, run, shot, log, refs, test, check, files, read, write, get, set, assets, docs, lessons, open, live. Every one answers in JSON with `--json`. Full reference: [AGENT_TOOLS.md](../AGENT_TOOLS.md) |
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

## Inside the editor: the AI assistant

The editor has its own chat with your model (View > AI Assistant, Ctrl+Alt+I): the same tools as below, driven by a
local model you set up in one YAML file. See [The AI assistant](../ASSISTANT.md).

## MCP (Model Context Protocol)

An MCP server lets an agent call the engine as tools instead of parsing text. It is built (task 227):

| Server | State |
|---|---|
| **kke** (`./kke mcp`, or `python3 tools/agent/kke_mcp.py`; Claude Code finds it through `.mcp.json`) | Built. Every `./kke` command is a tool with the same arguments and the same JSON: projects, build, run, shot (the picture comes back to the model), log, refs, test, check, files, read, write, get, set, assets, docs (the manual search), lessons, open, live. [AGENT_TOOLS.md](../AGENT_TOOLS.md) |
| **Live link** (the `live` tool, `./kke live ...`) | Built. A project opened with `./kke open NAME` or from the editor's Projects page listens on 127.0.0.1:7357: run Lua in it, run any editor command, go to a view, pick a thing (`select`), set an asset's axes and grips, take a picture, read the problems and the log, quit. Every answer says which view shows and what is picked. |
| **Lessons** as a separate server | Not needed now: the kke server's `lessons` tool searches them. [lessons/MCP_PLAN.md](../lessons/MCP_PLAN.md) has the fuller design. |

Connect any other client with the command `python3 <engine folder>/tools/agent/kke_mcp.py` (Python 3, nothing else).
A small or local model without MCP uses `./kke <command> --json`.

The editor is also scriptable from inside the running game: the `editor` Lua table ([editor](editor.md)), which the
live link's `lua` request reaches from outside.
