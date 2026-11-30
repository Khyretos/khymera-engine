---
id: editor/data-driven-picture-blocks
title: Data-driven picture blocks, and stale objects after a killed build
area: editor
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [visual scripting, blocks, build]
what: Visual scripting blocks described by data; a killed build left stale objects.
why: Kids and beginners script with blocks.
how: See the body.
source: thread lesson file lessons/visual-scripting-blocks-and-rules.md
---

## The lesson as written by its thread

Tested on khymera-engine a743bb1a (2104 tests pass).

1. A palette block is data: a JSON/YAML file with id, label, kind, assets and a
   `recipe` (a NodeGraph). Validate everything when the file is read
   (playBlocksFromText) so the game never runs half a recipe.
2. Per-thing timers in a recipe: compile `flow:start`/`flow:every` as
   `for _, me in ipairs(play.all(block)) do ... end`, so every placed copy runs.
3. Game rules the client shows and the server enforces should be ONE object
   (khy::GameRules) bound into both VMs; record which script added a rule and
   drop it on unload, or reloads pile up stale rules.
4. Lua 5.4 prints 2.0 for a float. Push whole numbers with lua_pushinteger
   (pushScore) or players see "Score 2.0".
5. If the linker gets OOM-killed (signal 9), rebuild with fewer jobs, then
   `touch` every header you changed: a std::bad_alloc on a garbage string
   length in a struct you just grew means a test object still has the old layout.

### Part 2 (57c5be0d): blueprint parity, tested
6. Watching values on wires without changing line numbers: wrap each linked
   input expression as `graph.saw(node, "pin", expr)` where saw returns its
   3rd argument. Same line, so error->node mapping still works, and a pure
   value (math.random) is evaluated only once.
7. Each ScriptVM script has its own globals: a debug hook must be a
   registered function (vm.registerFunction("graph", "saw", ...)), not a
   Lua global defined in another chunk.
8. Typed graph variables are just `vars[who or 0][name]` with a start table;
   "shared" = who 0, "each thing" = me. Renaming = rewriting node types.
9. Headless screenshots of an RmlUi editor: KHY_SANDBOX_LAYOUT + LOOK +
   KHY_SHOTS under xvfb-run with lavapipe (~3.5 fps), and xdotool clicks
   timed in wall seconds. Open debug views AFTER the level loads (loading
   closes editors). RmlUi has no `border-style`.

From the thread lesson file lessons/visual-scripting-blocks-and-rules.md.
