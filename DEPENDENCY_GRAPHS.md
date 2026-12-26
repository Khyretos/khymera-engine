# Dependency graphs: can this game be finished?

`khy::dep` (`engine/include/khy/DepGraph.h`, task 211) checks what a player must do, get and reach
before the end, as a graph. It says in plain words when a game can't be finished or when a choice
the player makes strands them (a soft lock), and measures the shape: the critical path, how many
things are open at once, the acts and whether each act is a small diamond.

Run it: `./khy dep check samples/dungeon-good.json` (and `samples/dungeon-broken.json`). In Lua:
`dep.check(graph)` ([api](api/lua/dep.yaml)). Rule books ([RULE_BOOKS.md](RULE_BOOKS.md)) check the
cells of a generated map; dependency graphs check the progression on top of it (Dormans: the
mission apart from the space).

## The graph

```json
{ "name": "Sunken crypt", "goal": "lich", "players": 1,
  "nodes": [
    { "id": "gate", "kind": "start" },
    { "id": "west", "kind": "area", "label": "West ossuary" },
    { "id": "skeletons", "kind": "slay", "amount": 4, "needs": ["west"] },
    { "id": "small_key", "kind": "key", "label": "Small key", "needs": ["skeletons"] },
    { "id": "iron_door", "kind": "lock", "label": "Iron door", "uses": ["small_key"] },
    { "id": "lich", "kind": "goal", "minutes": 4, "needs": ["iron_door"] } ],
  "edges": [ { "from": "gate", "to": "west", "kind": "leads-to" } ] }
```

| Node kind | What | Fields that matter |
|---|---|---|
| `start`, `goal` | where it begins and ends (`"goal"` names the final one; other goal nodes are sub-goals) | |
| `task`, `puzzle`, `event`, `beat` | something to do, a puzzle, something that happens, a story point | `minutes` |
| `item`, `key` | something you get | `count` (copies), `refill` (comes back) |
| `lock` | something a key opens | |
| `area` | a room or region | `room` on other nodes says which area they stand in |
| `slay` | defeat enemies | `amount` |
| `button` | a (weighted) button or plate | `amount` = weight |
| `and`, `or` | gates: all needs / any one need | |

Every node: `label`, `need` (`all` default, `any`), `optional` (a side quest), `minutes`, `lane`,
`act`, `room`, `minPlayers` (a co-op step), `tags`, and the shorthands `needs` / `uses` (lists of ids).

| Edge kind | Meaning (from comes first) |
|---|---|
| `needs` | `to` needs `from` done or held |
| `uses` | `to` needs `from` and uses it up (a small key, a bomb, a rope) |
| `unlocks` | key `from` opens lock `to` (the key is kept) |
| `leads-to` | walk from area `from` to `to`; two-way unless `"oneWay": true` |

A node is reached when its needs are met (all, or any for `need: any` and `or`) and, when walking
ways were drawn into it, one of them is reached. The way back of a two-way walk is another way in,
never a requirement.

## What it checks

| Code | Severity | Plain words |
|---|---|---|
| `cycle` | error (warning when nothing the goal needs is in it) | "'a' needs 'b' and 'b' needs 'a', so none of them can ever happen." |
| `goal-unreached` | error | walks back along what's missing to the first need nothing gives |
| `key-behind-lock` | error | "The key 'Red key' is behind its own lock 'Red door'" |
| `used-up-twice`, `needed-after-use` | error (warning when not needed for the goal) | "Soft lock: if you use the only 'Small key' on 'Bone gate' first, you can't open 'Iron door' any more ..." with the fixes (another copy, a refill, keep it, an order) |
| `coop-required` | error | the goal can only be reached with more players: co-op is a bonus, never the only way |
| `never-reached`, `no-use` | warning | can never be done; doesn't help finish (mark `optional` for side quests) |
| `lock-no-key` | warning | nothing opens a lock |
| `linear`, `too-wide` | warning | an act with 4+ single steps in a row, or more than 6 things open at once |
| `needs-players`, `tangled` | note | a step for more players; sub-plots that share many steps |

The soft-lock checks look at items that get used up only: everything else only ever grows, so the
reachability fixpoint settles it in linear time. The full search over every state (where the player
stands, what they hold) for the shortest way to get stuck is task 212.

## What it measures

- **Layers**: the earliest step each node can be done; the width per layer is the number of things
  in flight (Weinberg, GDC 2016).
- **Critical path**: the chain that sets the play time, by `minutes` when given (else steps). An
  and/or graph, so it uses Knuth's generalised Dijkstra (all = latest need, any = earliest).
- **Acts**: the dominators of the goal (Cooper, Harvey and Kennedy 2001) are the choke points every
  way passes; acts end at them (Gilbert's acts ending in a bottleneck). Choke points straight after
  each other (a corridor of rooms) don't make acts of their own.
- **Diamond score** per act: per layer between choke points 1 for 2-4 things open, 0.6 for 5-6, 0.2
  wider, 0 for one; the mean. Small diamonds are the healthy shape (Gilbert 2014; The Dreams of
  Gerontius 2019).
- **Sub-plot coupling**: the goal's sub-goals (other goal nodes, or what the goal needs), what feeds
  each, and the share of steps that feed more than one (Weinberg on Day of the Tentacle).

## From a generated dungeon

The layered generator (task 210: rooms, then things, then puzzles, then this graph) builds one per
layout with `Graph::addNode` / `addEdge` (`Node::room` names the room each step stands in), sets
`players`, and keeps the layout only when `check(graph).ok`. Conditions a room can ask for are node
kinds: slay N (`slay`, `amount`), solve a puzzle (`puzzle`), the key from room X (`key` with
`room`), a weighted button (`button`, `amount`), a co-op action (`minPlayers` 2+, always optional or
with a way for one player).

## From a scene you built by hand (task 215)

You placed a key, a door and a button and wired them: that is a puzzle, and the engine can check it. In the editor open
**Dependencies > From this scene**. It reads the scene's wires, its zones and its interactables (`khy/DepScene.h`,
`dep::fromScene`) and runs the same check as for a generated dungeon.

| In the scene | In the graph |
|---|---|
| a thing tagged `key`, `item` (`pickup`), `lock` (`locked`, `door`), `button`, `puzzle`, `slay`, `zone` / `area`, `goal` (`exit`, `win`), `start` | a node of that kind |
| a wire "when A fires, B is sent an input" | B comes after A (a key into a lock is an `unlocks` link) |
| a tag `needs:A` on B / `unlocks:B` on A | the same link, without a wire |
| a wire that sends `win`, `finish` or `complete` (or goes to `game` / `level`) | a goal node ("End of the level") that the wire's source leads to |
| a thing nothing mentions | left out (the note says how many) |

The first things a player can do (nothing before them) hang off a "start" node. A lock nothing unlocks, a goal nothing
leads to, a cycle of wires and a key behind its own door stay what they are: problems the check names with a fix line.

**The token view.** While the game plays, every output a thing fires marks it done. Done steps get a green dot, steps that
can be done now an amber ring, the rest stay plain (`dep::tokenView`; `missingNeeds` says what a step waits for). **Reset
play** forgets it. The line above the bar lists the order so far and whether that order was possible
(`dep::replay`: it names the first step that could not be done yet, or says the level is finished).
A `dep::PlayOrder` is `{ "name": "speed run", "steps": ["red key", "iron door", ...] }` in JSON, to keep next to the level.

## In the editor (task 214)

View > Dependencies lays a graph out by itself (layers, crossings swept out, swimlanes per room,
player or act), with a matrix and a time view, checks it on every change and offers one-click
fixes; kids mode refuses loops. `dep::fromLayout` turns a generated dungeon into a graph. See
[EDITOR.md](EDITOR.md) "Dependencies" and `khy/DepLayout.h`.

## Mission grammar (task 213)

`khy/MissionGrammar.h` makes the mission of a dungeon from rewrite rules kept as data (after Dormans 2010: the
mission is made apart from the space). A rule replaces one symbol with a small graph, and a mission is built from the
start symbol until only terminals are left; the terminals become `khy::dep` nodes.

```lua
local m = dep.mission({ tier = "hard", players = 2, seed = 7 })   -- m.graph passed dep.check
```

- **Rules** (JSON/YAML): `lhs` (the symbol), `nodes`, `edges` (`[from, to]` or `{from, to, kind, tight}`), `entry` and
  `exit` (which new nodes take over the edges into and out of the old one; a key-lock rule has two entries: the test
  that gives the key, and the lock on the way), `weight`, `grow`, `newSkill`, `minSkills`/`maxSkills`, level and size limits.
- **Built-in grammar** (`dep::mission::defaultGrammar()`, `mission::toJson` to start your own): a start rule with
  three acts (a one-act dungeon below a size of 26 steps), a threshold guardian, a mid-boss whose tool the boss needs, the
  act rules (a task, a task then more, or a key-lock around more), the task rules (fight, torches, plate, explore) and
  the skill chain *learn in a safe room, use again twice, combine with the older skill, prove it against a foe*
  (kihon, kihon-kata, kata, kumite). Every skill's steps are in that order in the graph (tested).
- **Size and tiers.** The size asked for is four steps for every room of the tier (`roomsFor`, which grows with the players, task
  210); under it, symbols that can grow do, at it only rules without `grow` run, so every derivation ends. `validate()`
  proves each symbol can end and names a bad rule.
- **Rising difficulty.** A node has a level (its act). A fight has `amount + perLevel * level` foes, times
  `1 + 0.5 (players - 1)`; minutes grow 10 per cent a level.
- **Co-op is optional.** From two players each act gets one chest with `minPlayers = 2` that nothing waits for.
- **Tight edges.** `Mission::tight` lists the edges whose child must stand behind its parent in the space (the key behind its
  test), for the space mapper.
- A mission is kept only when `dep::check` passes; the next seed is tried otherwise. The same grammar, options and seed
  give the same mission, and `Mission::log` lists the rules that fired.

[theory]: the built-in rules and the four-steps-a-room scale are first guesses; none has been played. The mapping onto a space is the next section.

## Mission in a space (task 213b)

`khy/MissionSpace.h` (`mission::mapMission`, Lua `dep.mission({space = true})`) lays a mission out as rooms on a grid, the
second half of Dormans 2010. In the order of play each step becomes a room next to the room of the step before it; keys,
items and the goal sit in the room before them, a lock is a door on the way into the room behind it, and the start is the
entrance. `Space::ascii()` draws it (`E` entrance, `B` boss, `k` a sealed dead end, `=` and `!` locked doors):

- **Tight and loose.** A key behind its test: the test is a dead end holding the key, and nothing else is built from it
  (the mission puts a *crossroads* room before the test and the lock so one room never has more than three ways on).
  Other steps go anywhere free next to their parent.
- **Loops.** Rooms side by side that are not joined get a door when a coin flip (`loops`) says so, both lie on the same side of
  every lock, and neither is a sealed dead end: a loop never skips a locked door.
- **Closed before the boss.** The boss room has one door and no loop ever touches it; nothing is built after it.
- **Checks in the space.** Every room reachable with the keys picked up on the way, the boss reachable, the boss room
  closed, each key room a dead end, each lock's key reachable without crossing that lock. When one fails the next seed is tried.

- **One-way doors (task 172).** With `oneWays` (0-1) each loop door may become one-way: it drops from the deeper room back
  towards the entrance, so it is a shortcut home and never a way forward. Only loop doors qualify (never a locked door or
  the boss room's), so the main ways stay two-way, and a check (`one-way-no-trap`) walks only the allowed ways to prove every
  room is still reached and left. In the dungeon generator the link keeps its direction (`Link::oneWay`, from `a` to `b`).
- **Linearity (task 172, after Metazelda).** `Space::linearity` is the rooms on the shortest way from the entrance to the boss
  divided by all rooms: 1 is a corridor of rooms, low is a maze of side rooms. It counts every door, so it ignores the detours
  the keys force; the dungeon generator reports it as the stat `linearity`, with `oneWayDoors`. Measured (20 spaces a tier, 1
  player): easy 0.86, medium 0.89, hard 0.85, epic 0.79.

- **Forks and loops by tier (task 172c).** The PC's first two hard grammar dungeons were a line (0 forks, 0 loops, linearity
  0.79-0.89). Now `Options::sideRooms` hangs optional dead-end side rooms off the steps of each act (never off a step with two
  ways out, a key's test or the fight before the boss: a room has four sides), and `SpaceOptions::minLoops` crowds the rooms
  and joins more of them. A loop is only made between two rooms that are not fights, torch rooms or plates and have none on
  the tree path between them (a loop never walks round a test, as it never skips a lock). Loops asked for are a wish:
  when no seed gives them, the space with the most loops that passes everything else is used. `./khy gen dungeon --mission
  grammar` asks for side rooms 0/1/2/2 and loops 0/1/2/3 for easy/medium/hard/epic. Measured over 30 missions a tier: medium
  9.4 rooms with three ways or more and 1.0 loops, hard 13.2 and 1.3, epic 18.8 and 1.2, linearity 0.70-0.72 (was 0.79-0.89);
  in the finished dungeons (hard and epic, 20 seeds) 7.8 forks and 0.8 loops each. [theory]: the PC's maps will show it.

Measured on this build: 240 of 240 missions (4 tiers, 1 and 3 players, 30 seeds) got a space that passes; on average 1.7
seeds were needed, at most 26. [theory]: nothing here has been played.

**In the dungeon generator (task 213c).** `./khy gen dungeon --tier hard --mission grammar` takes the rooms and doors from the
mission's space instead of dropped rooms and a spanning tree: each cell of the space is a patch of the grid as wide as the
biggest room, a room stands at a random spot in its patch, and the doors, loops included, become the layout's links. The
entrance is the space's, the boss room is the closed one (one door, no loop), forks are off (the mission shapes the
paths). Then the mission's own steps become the layout's (task 213d):

- **Locks and keys.** Each mission lock is a locked door (key level 1 to 9 in the order of play) on the corridor of its door, a
  cell or two out of the deeper room, and each key lies in the room that holds it; the 195 rule book then *checks* that grid
  (`rulebook::checkGrid`) instead of planning its own doors, so a dungeon has exactly the mission's locks and keys. More than
  nine locks share levels (a note says so). A generator that sets `Link::lock` and tags a room `key:N` gets this for free.
- **Challenges.** A fight, the torches or the plate of a mission step become the clear condition of the room that step stands
  in (bars across the ways on, foes, torches, a plate and a crate), in the order of play. A room that is a dead end, such as the
  test that guards a key, holds its challenge as a bonus (a chest) instead of bars. The tier's `sections` are not used then.
- The layout is still thrown away and made again when the rule book, the dep check or this book's rules fail.

Swept once by hand: 4 tiers, one and three players, 12 seeds each (96 layouts), every one passed; the committed test holds hard (1 player, 8 seeds) and epic (3 players, 4 seeds). [theory]: not
played, and not looked at in the editor: the dungeons' look (corridor lengths, door positions) is untried.

## Rooms that choose (task 216)

A graph may hold **slots**: placeholders for "an obstacle here" or "a reward here" that are not decided when the
level is made. `dep::RoomResolver` (`khy/RoomChoice.h`) decides one the first time the player enters its room, from how they
have been playing, and only keeps a choice after which `dep::check()` still passes.

```cpp
dep::RoomResolver resolver(graph, seed);
resolver.addSlot("room4", "obstacle", { {"guards", NodeKind::Slay, 3, {"fight"}},
                                         {"torches", NodeKind::Puzzle, 0, {"puzzle"}} });
dep::Choice c = resolver.enter("room4", style);   // decides now; later calls give the same answer
```

- Each option is put into a copy of the graph and checked. One with an error (a cycle, a goal nothing reaches, a
  co-op step, a soft lock) is rejected and `Choice::rejected` says why. `empty` (leave the slot as it was) is always
  possible, so a room always resolves; a graph that was already broken is never touched.
- The rest score `1 - load` per tag, averaged. `PlayerStyle::finishRoom({"fight"})` raises the fight load (a running
  average over the last rooms), so a player who fights a lot is offered a puzzle and one who never fights, a fight.
  A hurt player (`setHealth`) is pushed away from `fight` and towards options with relief `heal`.
- Ties go to a hash of the seed, the room and the option: the same seed and play give the same dungeon.
- `resolver.toJson()` lists every slot, what it became and what was rejected, to save with a playtest.

[theory]: the scoring numbers are a first guess, untried with real players. Lua: `dep.choose(graph, slot, style, opts)` (stateless: it returns the new graph). Not yet wired to a game.

## Sources (ideas only, written anew)

Gilbert, "Puzzle Dependency Charts" (Grumpy Gamer, 2014); Weinberg, "Journey into the DAG" (GDC
2016); Geoff, "Puzzle Dependency Charts" (The Dreams of Gerontius, 2019); Fonseca, "Puzzle
dependency charts"; Dormans, "Adventures in Level Design" (PCGames 2010); Kahn 1962; Knuth 1977, "A
generalization of Dijkstra's algorithm"; Cooper, Harvey and Kennedy 2001, "A Simple, Fast Dominance
Algorithm"; Dormans and Bakkes 2011; Yannakakis and Togelius 2011; Hunicke 2005 (task 216). Research notes: research/puzzle-dependency-graphs.md in the project files.
