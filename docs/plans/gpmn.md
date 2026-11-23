# GPMN: Game Process Model Notation (task 209, design)

Status: design, 2026-11-23. Built so far: 209a (model and file) and 209b (validator) in `kke/Process.h`, `engine/src/Process.cpp`, tests in `tests/test_process.cpp`. The build steps are at the end.

Kees's idea (2026-11-15): a node language for making small games, learning from BPMN but tuned for
games, so that "little kids like my daughter" can make a game that is easy, intuitive and can always
be finished. Where it lives: a node editor for kids and consoles, and a launcher of mini games (a bit
like Roblox or Rec Room, without aggressive monetisation).

## 1. What we are making

**One sentence:** a small, checked, executable diagram of how a game goes from start to finish, drawn
with our own shapes, that the engine can validate before it runs and then run as the game's rules.

Goals:

1. **Every game can be finished.** A game that starts can end (win or lose), and from every moment the
   player can reach an end. No soft locks. Where the world could trap the player, the diagram needs a
   recovery step (respawn, reset, a way back).
2. **Easy for a child, deep enough for Kees.** The same file opens as a kid's build menu (pick a goal,
   toggle "breakable", place things) and as a node view (every event, gateway and rule).
3. **The diagram is the game's truth, not a picture.** Layout is apart from meaning, so any view
   (nodes, build menu, a list, a live token view) shows the same game.
4. **Built on what we have.** Runtime actions are the engine's documented Lua functions (like
   `NodeGraph`), needs and locks are the dependency graph (`DepGraph`, tasks 195, 211), generated
   places keep their rule books (`RuleBook`, 195, 204), facts and rules are `GameRules`.

Not goals: a business process engine, a second scripting language, a general modelling tool, a Roblox
clone with a store. Complexity is not the focus; the rule book and how rules are defined are.

## 2. Prior art: what we take, in our own words

We learn the ideas and write our own shapes, code and file format. Nothing is copied: no shapes, no
bpmn.io or bpmn-js, no embedded modeler (Kees, 2026-11-15). Licences are noted for the record.

| Source | Idea we take |
|---|---|
| OMG, *Business Process Model and Notation 2.0* (2011) | Tokens that travel through a graph; start and end events; gateways that split and join (exclusive, parallel, inclusive, event-based); boundary events that interrupt a task (a timer, an error); sub-processes that fold a part into one node; a definition is checked before it runs |
| OMG, *CMMN 1.1* (2016) | Case-style work: tasks that become available when their conditions hold, in any order (our "needs" style) |
| OMG, *DMN 1.3* (2019) | A rule table in place of a tangle of gateways (loot tables, "which enemy in this room") |
| Flowable (flowable.com, Apache-2.0) | How an open engine defines and executes processes, and how its modeler feels to use. Ideas only; no code or assets |
| van der Aalst, "The application of Petri nets to workflow management" (1998) | **Soundness**: every started process can complete, completes properly, and has no dead steps. This is our "always finishable" check |
| Murata, "Petri nets: properties, analysis and applications" (1989) | Reachability and boundedness in a state space; a state from which no end can be reached is a deadlock (our soft lock) |
| Harel, "Statecharts: a visual formalism for complex systems" (1987); W3C SCXML 1.0 (2015) | Nested states, parallel regions, history; events that move a machine. Our acts and parallel gateways |
| Adams and Dormans, *Game Mechanics: Advanced Game Design* (2012), Machinations | Resources flowing through a diagram as the model of a game's economy; a diagram you can run and watch |
| Schaul, "A video game description language for model-based or interactive learning" (2013) VGDL; Piette et al., "Ludii" (2020) | A game as a short, data-only description (objects, interactions, win and lose conditions) that a program can check and play |
| Weinberg, "Journey into the DAG" (GDC 2016); Gilbert, "Puzzle Dependency Charts" (2014); Dormans, "Adventures in Level Design" (2010) | Needs graphs, acts that end in choke points, missions apart from space (already used by `DepGraph`, `docs/DEPENDENCY_GRAPHS.md`) |
| Epic, Unreal Blueprints; Epic, UEFN devices and Verse; Media Molecule, Dreams | What makers like: wire "when this happens" to "do that", devices with a few settings, a live view of what runs. Ideas only |
| JGraph, draw.io and mxGraph docs (Apache-2.0) | The cell model: everything is a cell (a vertex or an edge), a parent for groups and swimlanes, style as data, a model/view split with transactions. Ideas only; if shapes are ever reused, only the basic and flowchart sets, with credit |

## 3. The model

A GPMN file holds two parts. The **process** (nodes, edges, settings) is the meaning; the **layout**
(positions, sizes, colours) is only a view. The game runs from the process alone.

### 3.1 Cells

Everything is a cell: a **node** or an **edge**. A cell has an id, a kind, settings (data, like a style:
`{"count": 50}`), and a parent (an act, a lane, or none). An edge goes from a named **port** of one node
to a port of another. This is the draw.io cell idea, with our own kinds below.

### 3.2 Two styles in one diagram

- **Flow** (BPMN-like): a token moves along edges; for scripted sequences, game loops and rounds.
- **Needs** (CMMN and puzzle-chart-like): a task is available when what it needs is done, in any order;
  for exploration and puzzles. A needs group compiles to a `DepGraph`.

A diagram can mix them: a flow step can be "do these things in any order" (a needs group), and a needs
task can start a flow.

### 3.3 Tokens and progress

The player's progress is **tokens** in the diagram, as in BPMN and Flowable. The live view draws the
path travelled and where the token is now, as a game moment (a kid sees "I am here, I need these two
things next"). Parallel gateways make more tokens; a join waits for all of them.

### 3.4 The node set (small on purpose)

New kinds are added only when a game needs one. Names are plain words.

**Events** (round shapes; they wait for something to happen)

| Kind | Meaning |
|---|---|
| Start | where the first token is. Exactly one per process (one per act) |
| Win, Lose | ends. A process may have several; every path must end at one |
| Area | a player or thing enters or leaves a region (hitbox, zone) |
| Collect | N of a kind of thing picked up |
| Defeat | N enemies, or all of a group, defeated |
| Destroy | N things, or a percent of a set (a city, a wall) broken |
| Timer | a time has passed, or a repeating tick |
| Message | a named event the game or another node sent (also from Lua hooks) |

**Steps** (rounded boxes; they do something, then the token moves on)

| Kind | Meaning |
|---|---|
| Do | run an engine function with settings (spawn, show text, play sound, give item, set fact); any documented Lua binding, as in `NodeGraph` |
| Generate | make a place: dungeon, city, terrain, with a seed and a rule book (`gen::`, `RuleBook`); fails, and retries another seed, when the book breaks |
| Camera | set the camera rule (follow, fixed, orbit, cutscene) through the camera rig |
| Rule | set a game rule or fact (`GameRules`), for example "no flying without fuel" |
| Table | pick by a rule table (DMN style): loot, wave composition, difficulty tier |

**Gateways** (diamond shapes; they split and join paths)

| Kind | Meaning |
|---|---|
| Either | exclusive: one way, by a condition or a choice |
| All | parallel: split to all ways; as a join, wait for all |
| Any | inclusive: some ways, by conditions |
| First | event-based: whichever event happens first wins, the others are dropped |

**Structure**

| Kind | Meaning |
|---|---|
| Act | a sub-process folded into one node (a room, a level, a round); has its own Start and ends |
| Needs | a case-style group: tasks and items with `needs`, `uses`, `unlocks` edges, finished when its goal is reached (compiles to `DepGraph`) |
| Loop | repeat a part until a condition (waves, rounds, "best of three") |
| Recover | a **boundary** on a step or an act: when the player dies, time runs out or an error happens, go to this path instead (respawn, reset the room, back to the entrance) |

Goals for kids are **presets** that make a small diagram: "reach the end region", "race", "destroy N
things", "destroy 50% of the city", "defeat all enemies", "sandbox: everything ragdolls". The presets
are normal diagrams; a kid can open one in the node view and change it.

## 4. Validation (before the game runs)

A diagram is checked when it is saved, in the editor as the maker builds, and again on load. Messages
are plain words that name the node and say what to do (the `Diagnostic` shape the editor already uses).

| Check | Fails when | How |
|---|---|---|
| has-start | no Start, or two in one act | structure |
| has-end | no Win or Lose reachable | structure |
| path-ends | a token can get to a node with no way out that is not an end (a dead end) | graph walk |
| gateway-balance | an All split is never joined, or a join waits for a path that can never arrive | structure and state search |
| reachable | a node no token can ever reach | state search |
| sound | from some reachable state, no end can be reached (a soft lock), or an end is reached while a token is still running elsewhere | **workflow-net soundness** (van der Aalst): explore the markings of the net, bounded |
| needs-ok | the needs group fails any `DepGraph` check: cycle, goal-unreached, key-behind-lock, used-up-twice, needed-after-use | `DepGraph::check` |
| generated-ok | a Generate step has no rule book, or its book can fail with no retry | `RuleBook` |
| recoverable | a step the player can fail (a fall, a fight, a timer) has no Recover path, or the Recover path itself cannot reach an end | structure and state search |
| finite | a Loop or a Timer can repeat for ever with no exit condition | structure |
| kid-level | goal is missing, or the goal needs something the world does not contain (for example "destroy 50%" of a set with nothing breakable) | goal-specific |

State search treats events as always possible unless something stops them, which is the safe choice: if
an end cannot be reached even when every event happens, the game cannot be finished. Where a condition
depends on play (a fight, a jump), the check assumes the player may win it, and the Recover rule above
catches the case where they cannot.

The search is bounded (a token cap, a state cap). A diagram too big to check says so, and fails the
check, rather than passing unverified.

## 5. How it runs

1. **Check.** The validator above. A failing diagram does not run in the launcher; in the editor it can
   still be tried with a warning.
2. **Compile.** Needs groups become a `DepGraph` (checked, then used to track progress). Steps that call
   engine functions are compiled to Lua the way `NodeGraph` does (`compileGraph`), so errors map back
   to the node. Events subscribe through the engine's hooks and zones.
3. **Run.** A small token interpreter (`kke::ProcessRun`) holds the tokens, waits at events, runs
   steps, and fires `process.*` hooks (`ProcessNode`, `ProcessEnded`) for the live view and for Lua.
   Determinism: it advances only in the game's fixed update, so replays and bot duels run the same.
4. **Save.** Tokens and facts are part of the save (`SaveSlots`), so "continue" returns to the same
   place in the diagram.

The interpreter is deliberately small. The cost of a diagram is the cost of its steps, not of the
interpreter.

## 6. File format

`<game>/process.gpmn.json` (or one per act), next to `game.json`:

```json
{
  "gpmn": 1,
  "name": "Break the city",
  "process": {
    "nodes": [
      { "id": "s",  "kind": "start" },
      { "id": "g",  "kind": "generate", "what": "city", "seed": 7, "book": "city_walkable" },
      { "id": "d",  "kind": "destroy",  "percent": 50, "of": "buildings" },
      { "id": "w",  "kind": "win" },
      { "id": "t",  "kind": "timer",    "seconds": 180 },
      { "id": "l",  "kind": "lose" }
    ],
    "edges": [
      { "from": "s", "to": "g" },
      { "from": "g", "to": "d" },
      { "from": "d", "to": "w" },
      { "from": "t", "to": "l" }
    ]
  },
  "layout": { "s": { "x": 0, "y": 0 }, "g": { "x": 160, "y": 0 } }
}
```

Rules for the format: plain JSON; a version number; unknown kinds are an error that names the kind;
`layout` may be missing (the editor lays it out); settings are validated against the kind's schema,
which is also what the editor's side panel shows.

## 7. Editor

- **Our node editor, extended** (`NodeGraph`, `EditorGraph`, the editor's node view) with a **process
  mode**: our own shapes (circles for events, rounded boxes for steps, diamonds for gateways, a frame
  for acts), colours by lane, icons by kind. One combined editor, two modes: blueprints (what a thing
  does) and processes (how a game goes). No shape or code from a diagram library.
- **Kids' build menu** inside the game: place things, toggle breakable, pick a goal; it writes the same
  file. The validator runs as they build and answers in plain words ("There is no way to the end. Add a
  door or a bridge.").
- **Console and gamepad**: the same editor with big tiles, a cursor that snaps to ports, no text entry
  (numbers by stepper, names from a list). Controller is the first design target of the build menu.
- **Live view**: while playing, the path travelled is highlighted and the current step pulses.

## 8. The mini-game launcher

- A game is a folder: `game.json`, the process file, scripts, and **its own copies of every asset it
  uses**. A launcher lists installed games, lets a player play, make a copy and edit, or share.
- **Assets**: creators get our blockout kit, procedural animation and generators. Synty packs stay in
  Kees's own games only (licence); nothing from them is in the creator kit.
- **No aggressive monetisation**: no ads, no loot boxes, no timers that push buying, no pay-to-win. If
  there is ever a store, it is optional cosmetic items for creators.
- **Safety**: process games run in the sandboxed script VM (per-script environments, no file or network
  access outside the game's folder), with the existing resource limits. Sharing, moderation and
  accounts are out of scope until the notation works.

## 9. How it maps to the engine

| GPMN | Engine |
|---|---|
| Area event | zones and triggers (`zone.*`, hitboxes) |
| Collect, Defeat, Destroy | existing events (`ItemPicked`, entity death, `BreakGraph` stats) as counters |
| Do | `NodeLibrary::fromApi` functions, compiled to Lua |
| Generate | `gen::` stages with `gen::rulesStage()` and the rule book |
| Camera | `CameraRig` modes |
| Rule | `GameRules`, `rules.*` |
| Needs | `DepGraph` |
| Recover | respawn and reset functions; the rule books' `can-leave` rule |
| Save | `SaveSlots` |

## 10. The proof of concept

A tiny game made only from nodes: **"Break the city"**. A Generate step makes a small city with the
walkable-city rule book; a Destroy event counts 50% of the buildings; a Timer of 180 s loses; a
Recover step resets a player who falls out of the world. Success: the validator passes; a deliberately
broken copy (no path to the end, a join that never arrives) fails with a message a child can read; the
game plays through with a bot; a screenshot of the live token view and a video of a full run.

## 11. Build steps

No review waits between steps. Each step ends with tests, docs and a lesson.

| Step | What | Done when |
|---|---|---|
| 209a | **Model and file**: `kke/Process.h`, load and save the JSON, node kinds and settings schemas, layout apart from process | round-trip tests, unknown-kind errors |
| 209b | **Validator**: has-start, has-end, path-ends, reachable, gateway-balance, sound (bounded state search), finite | table-driven tests of good and broken diagrams |
| 209c | **Needs, generate, recover checks**: `DepGraph` and `RuleBook` plugged in, recoverable | a needs group with a cycle fails; a Generate step without a book fails |
| 209d | **Interpreter**: `ProcessRun`, events and steps, deterministic, saves its tokens (**done**: `kke/ProcessRun.h`, `tests/test_process_run.cpp`) | a diagram plays in a headless test, replay-identical |
| 209e | **Engine mapping**: Area, Collect, Defeat, Destroy, Timer events; Do, Camera, Rule steps; the `process.*` hooks | the POC runs headless |
| 209f | **Editor, process mode**: shapes, side panel from schemas, live token view, validator messages | an editor audit and screenshots |
| 209g | **Kids' build menu and presets**, gamepad first (**done**: `kke/KidsMenu.h`, `kidsmenu.*`, recipe `kids_goal_menu.lua`; a visual hand check on a pad is left to the PC) | a preset game made and finished with a pad only |
| 209h | **POC game "Break the city"** and the **launcher list** | the proof in section 10 |

## 12. Open questions

- Whether acts can be shared between games (a library of acts) before the launcher has a store.
- How much of Do should kids ever see: a short list of picked "devices" (as UEFN does) is probably
  right, with the full function list only in the node view.
- The state-search caps for large diagrams: measured in 209b.
- Whether Machinations-style resource flows are a node kind (an economy) or stay in `GameRules` facts.
