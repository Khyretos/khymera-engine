# The Khymera Engine manual

**Fuse your ideas.** Khymera Engine is a product of Kreative Kompas.

**Read this first. If a question is answered here, the answer is "read the manual".**

This is the one place that says how everything works: what a project is, how a demo is built, what every
function does, how to make a certain kind of game, how to drive the engine from a script or an AI agent.
It is written for a person who has never seen the engine and for an AI that has to work in it without asking.
Plain words, small steps, and a link to the exact file for every claim.

**Where it is.** Every program folder carries this manual as web pages: `runtime/manual/index.html` (open it in any
browser, no internet needed; the search box searches every page). In the editor, **Help > Manual** (Shift+F1) opens
it. It is built from `docs/` with each build (`tools/docs_site/book.py`, chapters in [SUMMARY.md](SUMMARY.md)); the
same book is online at the docs site. [How to use the manual](howto/use-the-manual.md) shows the search, the side bar
and the shortcuts.

## I want to...

| I want to... | Read |
|---|---|
| install it and see something on screen | [Install and build](../BUILDING.md), then [Where is what](../WHERE_IS_WHAT.md) |
| learn to **make a game** by clicking and a little Lua, from a blank project | [The lessons plan](lessons-plan.md) (a plan so far), [Lesson 0](lesson-0-open-the-editor.md) |
| understand what a **project** (a game folder) contains | [Projects](projects.md) |
| understand how a **demo** is put together, file by file | [Anatomy of a demo](demo-anatomy.md) |
| make **this kind of game** (mini Minecraft, racing, party, strategy, farm, dungeon...) | [Make this kind of game](make/index.md) |
| find **a function** (Lua or C++) and what it does | [Lua API](../reference/lua-api.md), [C++ headers](reference/cpp-api.md), [how both indexes are made](../API_INDEX.md) |
| use the new building blocks: pages, input events, keys, window, virtual pad, overlay, tool panels | [The engine API for games](new-apis.md) |
| know **which library is behind which part**, and swap one | [Layers and backends](layers.md), [BACKENDS.md](../BACKENDS.md) |
| **bake** a game for Windows (.exe) or Android (.apk) | [The editor](../EDITOR.md) "Export": File > Export Game, pick **For** |
| use the **editor** | [The editor](editor.md), [EDITOR.md](../EDITOR.md), [UI rule book](../editor-ui-guidelines.md) |
| make the game by **talking to your own AI model** in the editor (Ollama, any OpenAI-compatible server, speech) | [The AI assistant](../ASSISTANT.md) |
| know **where things are after installing** (skills, the AI config, the manual, the rules for agents) | [Installing](../INSTALL.md) |
| drive the engine from a **script, CLI or AI agent** | [Agents, CLI and MCP](agents.md) |
| see how **procedural animation** ties together | [Procedural animation map](animation.md) |
| let the **clip pick itself** (motion matching) | [MOTION_MATCHING.md](../MOTION_MATCHING.md), the clip viewer's Matching tab |
| block out a level and **carve** doors and windows, then **bake** it to one mesh | [LEVEL.md](../LEVEL.md), the editor's Level panel |
| paint a **2D** tilemap, auto-tile it, place objects and physics shapes | [The editor](editor.md) "2D" and "Auto-tile" rows |
| make a **particle effect** or a **sound** in the editor | [The editor](editor.md) "Effects" and "Sound Graph" rows, [SOUND_GRAPH.md](../SOUND_GRAPH.md) |
| make far things **cheaper** (levels of detail, cross-fade, hair LOD) | [The engine API for games](new-apis.md) "Levels of detail and hair LOD", [LOD.md](../LOD.md) |
| write an editor **panel** or a debug tool | [The editor](editor.md) "For tool authors", [The engine API for games](new-apis.md) "`kke::gui`" |
| check the real-time light against a **path-traced** reference | [PATH_TRACE.md](../PATH_TRACE.md), the editor's Path traced panel |
| make a surface's **look from nodes** (bricks, rust, stone) and bake its texture maps | [MATERIAL_GRAPH.md](../MATERIAL_GRAPH.md), the Node Graph tab's New material graph, `matgraph.bake` |
| see what **reloads** while the game runs | [The editor](editor.md) "Live reload" row |
| see every **video, screenshot, paper and function** on one page | the book's "Videos and proof" part, and the showcase's copy `showcase/manual/` (made by `tools/docs_site/manual_page.py`) |
| find a lesson ("how should this feel and look?") | [Lessons](../lessons/index.md) |
| find out why something is the way it is | [Questions that are answered here](faq.md) |
| read what we learned from, and who | [References](references.md) |

## The ten-line version

1. A game is a folder with a `game.json`. The engine is a library; a game picks **modules** (lego pieces) in a small `main.cpp`.
2. Most of a game is **Lua scripts** in `scripts/`. Save a file and the running game reloads it.
3. Screens are **RML/RCSS** files (HTML and CSS look-alikes) in `ui/`, driven by a `kke::ui::Page`.
4. A game includes only `kke/...` headers. SDL, Jolt, RmlUi, ImGui, miniaudio, ENet and Vulkan sit behind the engine, so they can change without breaking games.
5. `./kke editor` opens the editor, `./kke game NAME` runs a game, `./kke demo NAME` runs a demo.
6. `tools/check_game NAME` runs a game for a few seconds with no screen and prints OK or FAILED.
7. Every demo shows its own feature and every engine system ([demo coverage](../DEMO_COVERAGE.md)).
8. Art comes from packs on your disk (Synty, Unity packs, our own); paid packs are never in git ([assets](../ASSETS.md)).
9. Every fix teaches a [lesson](../lessons/index.md), with the numbers that worked.
10. Warnings are errors. Nothing is skipped. Tech debt is written down (section T of the task list) and fixed.

## How this manual stays true

- The Lua API pages are made from the code and CI fails if a binding has no doc (`tools/api_index/lua_index.py --strict --check`).
- The C++ header page is made from the headers; `python3 tools/docs_site/manual.py check` fails when a header gets *less* documented.
- The "make this kind of game" pages are made from [`recipes.yaml`](recipes.yaml) and the real project folders; the check fails when a demo or game has no recipe or a recipe names a file that is gone.
- Every cookbook recipe is run by CI (`tools/docs_site/run_recipes.py`).

If you find a question that this manual cannot answer, that is a bug in the manual: add the answer to the right page, not to a chat.
