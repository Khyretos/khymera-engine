---
id: animation/state-machines-from-data
title: State machines from data, and HFSM2 next to them
area: animation
kind: technique
status: merged
date: 2026-11-07
tasks: [F88]
tags: [state machines, hfsm2, animation, ai]
what: Data-driven state machines for designers, HFSM2 for code.
why: Pick the runtime by who has to change the machine.
how: See the body.
source: thread lesson file lessons/state-machines-data-driven-and-hfsm2.md
---

## The lesson as written by its thread

### 1. Pick the runtime by who has to change the machine
- HFSM2 (MIT, one header) is fast and allocation-free, but its states are C++ types: the compiler builds the machine. Lua, a node graph or an editor can't make or change one while the game runs.
- So the main machine is our own, built from data (`kke::fsm`, `kke/StateMachine.h`): a shared read-only `Definition` (from C++ or JSON) and many small `StateMachine` instances.
- HFSM2 stays as a second technique for hot, fixed C++ machines. One test runs the same machine through both and checks they agree after every event.

### 2. One runtime covers every kind
- Flat: states under the root. Hierarchical: compound states. Pushdown: push/pop stack. Orthogonal: a parallel state where all children run. History: a compound state remembers the child it left (shallow) or the whole branch (deep).
- Store everything per state in flat arrays sized once: active flag, current child, history child, time. A push saves copies of "current child" and "time" into a stack block that is also allocated once (16 deep).

### 3. The rules that make it predictable (UML statecharts, xstate)
- Enter parent first, exit child first.
- Offer an event deepest state first. When a child fires, mark its parents as blocked for that event. In parallel regions, each region can answer the same event.
- A transition exits up to the nearest common parent of source and target, then enters down. If that parent is the source or the target, go one higher (external). With `internal`, the source isn't left.
- If the domain is a parallel state, only exit and re-enter the region that holds the target. That lets one region change another without stopping it.
- A state entered by this event's own transition must not answer the same event. Keep an "entered at" serial per state and compare it with the serial when the event started.
- Never change state from inside a hook. Queue sends, go, push and pop that come from hooks (32 items) and handle them when the hook returns.
- Cap chains of automatic (guard or timed) transitions at 8 per step, and count when the cap hits. Two states that point at each other would otherwise hang the frame.

### 4. Saves that survive editing
- Save by state path ("Combat.Attack"), not by index. After the designer adds or renames states, a load skips names that are gone and starts missing branches from their initial child.
- A load runs no enter/exit hooks: it puts the machine back, it doesn't replay the way there.
- `capture()`/`restore()` copy the raw arrays for rollback. Read no clocks and no random numbers.

### 5. Lua glue that doesn't break coroutines
- Inside a binding, call Lua functions on the `lua_State` the binding was given, and raise the first error after the C++ call returns. From the per-frame update (no caller), go through `ScriptVM::callRef` and `callHookWith`.
- Fire one `StateChanged` hook per step, comparing the active path before and after. That gives one event per step instead of one per enter/exit, and node graphs see where the machine ended up.
- Documented bindings (`ApiFunction` with a label) become node-graph nodes automatically. Pure getters become value nodes.

### 6. Measure, with context
- Release build, 1000 machines with 3 events and 1 update each per frame: 0.14 ms a frame (0.8% of 16.7 ms), about 50 ns an event. A replaced `operator new` counted 0 allocations while they ran.
- HFSM2 on the same machines took 0.04 ms (about 13 ns an event). The difference is the price of being editable.

### 7. Build in a locked-down cloud box
- Hosts like freedesktop.org and lua.org were blocked. A fake `wayland-scanner` on PATH plus `-DSDL_WAYLAND=OFF` got past the first. For Lua and SQLite, copy the tarballs from a local build's `_deps/*-subbuild/*/src/` and pass `-DFETCHCONTENT_SOURCE_DIR_LUA=...` and `-DFETCHCONTENT_SOURCE_DIR_SQLITE=...`.

Tested: `kke_tests --gtest_filter='*StateMachine*'` passes 36 of 36 (C++, Lua, recipe, HFSM2 cross-check), and the full suite was run.

From the thread lesson file lessons/state-machines-data-driven-and-hfsm2.md.
