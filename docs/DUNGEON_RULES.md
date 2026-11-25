# Dungeon rule book: tiers, sections, doors and noise

Task 210 (round 2 of the rule book, after [RULE_BOOKS.md](RULE_BOOKS.md) and the dependency graphs
of [DEPENDENCY_GRAPHS.md](DEPENDENCY_GRAPHS.md)). Kees, 2026-11-15: a dungeon is made in layers
(the dungeon, then its things, then its puzzles, then the dependency check), and it is kept only when
it has a start, an end and nothing that can lock you in.

Code: `engine/include/kke/DungeonRules.h` and `engine/src/DungeonRules.cpp` (the layers),
`kke/Door.h` (doors you hold and push), `kke/Hearing.h` (noise through open ways),
`engine/src/ScriptHearing.cpp` (Lua `hearing.*` and `door.*`), the demo
`demos/dungeon_demo/scripts/rule_book.lua`; tests `tests/test_dungeon_rules.cpp`.

## Try it

    cd play
    ./kke gen dungeon --seed 42 --tier hard          # the map, the rule lines and the dep line
    ./kke gen dungeon --seed 42 --tier hard --dep    # the whole dependency report
    ./kke gen dungeon --tier epic --seeds 100        # 100 seeds: every one passes every layer, or exit 1
    ./kke gen dungeon --tier medium --players 3      # bigger, more foes; co-op chest (never needed)
    ./kke gen dungeon --tier hard --style fortress   # floors up and down, stairs between them
    ./kke gen dungeon --tier hard --mission grammar  # rooms and doors from the mission grammar (task 213, docs/DEPENDENCY_GRAPHS.md)
    ./kke gen dungeon --tier easy --goal treasure    # ends at a treasure instead of a boss
    ./kke gen dungeon --sections key,lure,torches,boss
    LAYOUT=gen TIER=hard ./kke demo dungeon          # play it (doors, keys, bars, the guard, bombs)

`--dot FILE` writes the dependency graph for Graphviz.

## The layers

The generator's stages run in this order; each later one reads what the earlier ones made, and the
last one throws the dungeon away (the next try's seed) when anything fails.

| Stage | What it does |
|---|---|
| rooms | rooms on a grid; with a tier the room count comes from the tier (and the players) |
| graph | the rooms joined (a spanning tree plus a few loops) |
| mission | the shape of the adventure: forks that split from one room and meet again later; fortress floors |
| corridors | the corridors on the grid |
| rules | keys and locked doors on the narrow places, a cracked wall (task 195) |
| puzzles | the sections (rooms you must clear), bars, the seal and its halves, dead-end rewards, doors |
| dress | pieces, torches, the boss or the treasure |
| spawns | the foes, the boss, props (barrels, crates) by the rules |
| check | builds the kke::dep graph (task 211) from the map and checks it, then the rules below |

## Tiers

| Tier | Rooms | Sections (in order) | Forks | Cracked walls | Foes a fight | Fortress floors | About |
|---|---|---|---|---|---|---|---|
| easy | 3-5 | key, slay, boss | 0 | 0 | 2 | 2 | 8 min |
| medium | 7-8 | key, torches, slay, boss | 1 | 1 | 3 | 2 | 12 min |
| hard | 11-12 | key, slay, torches, lure, key, slay, boss | 1 | 1 | 4 | 3 | 20 min |
| epic | 18-20 | key, slay, torches, key, button, lure, slay, torches, key, boss | 2 | 2 | 5 | 4 | 30 min |

`--tier custom` (the default) keeps the plain dungeon of before. Every number can be set on its own
(`--forks`, `--floors`, `--enemies`, `--sections`). The minutes are what the tier aims at; the dep line
says what the critical path is estimated at (walking, fights and puzzles).

**Players.** `--players N` scales the rooms (`round(max * (1 + 0.35 (N - 1)))`) and the foes a fight
(`+ (N - 1) / 2`). With two or more, a co-op plate pair and a co-op chest appear: two players stand on
the plates and it opens. Co-op is never needed to finish (the dep check fails a dungeon that needs it).

## Sections and the end

A section is a room you must clear to go on. Its bars (`!`) close the way out until it is done:

| Section | Done when |
|---|---|
| key | a key on the way opens the next locked door (task 195's staged keys) |
| slay | every foe in the room is down (a kill quota: its `level`) |
| torches | every puzzle torch (`i`) in the room is lit |
| button | the crate (`q`) is on the plate (`p`) |
| lure | the guard behind the window door (`w`) heard a noise and opened it |
| boss | the boss is down: the end (`--goal treasure`: taking the treasure is) |

Sections go on choke rooms (rooms the end can't be reached without), spread along the way, in the
tier's order. When the map has fewer choke rooms than sections, a section becomes a bonus in a side
room: no bars, but its chest (a prize) opens only when the room is done. The `sections-on-the-way`
rule keeps bonuses to a quarter at most.

**Forks meet again.** A fork splits at one room into two ways that join again further on. Both halves
of the seal (`h`) lie one on each way; the boss's door (`&`) opens only with both. So each way has a
reason, and neither is a dead end.

**No bare dead ends.** A room or corridor with one way in holds something: a chest, a reward (`g`),
or a hidden wall (`$`) with treasure behind it (a bomb opens it; a bomb flower `f` waits at the
entrance when there is one).

**Fortress.** `--style fortress`: rooms on floors (`storey` metres apart); each room is a floor
above, the same, or below its parent; corridors ramp, stairs (`<`) mark the climbs. The demo plays the
cave style this round; the fortress is in the layout (heights on every piece and marker).

## The rules the check keeps

On top of task 195's six (start and end, the end reachable, never stuck, can leave, keys before locks,
gates look different):

| Rule | Holds when |
|---|---|
| dep | the kke::dep graph from the map reaches its goal, nothing required needs co-op, every lock has its opener |
| no-bare-dead-end | every dead-end room or corridor holds a reward or sits by a hidden wall |
| sections-in-order | the required sections come in the tier's order along the dependency layers |
| boss-sealed | the end can't be reached without the seal (when there is one) |
| sections-on-the-way | at most a quarter of the sections are bonuses |
| tier-size | the room count is at least the tier's (scaled by players) |

The dep graph is built from the real cells: every area between gates is a node, every key, half,
bomb, chest and condition is a node, every gate is a lock that needs its opener. Removing a key (the
test `AKeyTakenAwayIsCaught`) makes the check say NOT OK.

## Doors you open on purpose

`kke/Door.h`. Hold interact near a door: the hand goes to the handle (`player.reach`). Then the move
stick pushes it (towards the door) or pulls it (away); a door only swings its own way. It is passable
from 60 degrees.

- **Locked** (`1`-`9`): it budges a degree or two and rattles; after half a second the bubble says
  "Locked. We need a key." With the key the lock clicks ("The key fits.") and it opens like any other.
- **Rusty** (`--rusty`, the share of side doors, default 0.3): stuck the same way; the bubble says
  "Rusty door. Maybe we can force it." Run into it from its push side (3 m/s or more: a run, not a walk) and it bursts
  open: 105 dB, everything near hears it.
- **Barred** (the guard's window door): only opens from inside. Knock (interact) and someone may come.

## Noise and stealth

`kke/Hearing.h`. A sound has a level in dB at 1 m. Each listener (a foe, the guard) has a threshold
from its listening radius (`60 - 20 log10(radius)`). The sound travels only through open ways: the
cells are zones, doorways are portals; a closed door takes 35 dB off, a window 6 dB, a wall or a
hidden wall everything. The way is the quietest-loss path (Dijkstra over portals), and the level drops
by `20 log10(distance)` along it plus a little air loss. A knock on a door rings through half its loss.
When the sound engine knows the room (`AudioModule::soundPath`), its transmission is used too.

What hears it gets more alert: calm, curious (walks to look), alerted (comes for you). It calms down
again with time. Footsteps are 46 dB walking and 62 running; a knock 80; a blow 75; a bash 95-105; a
bomb 110.

The lure: the guard stands behind a window door. Knock on it, step back into the dark; he hears it
through the window, comes, unbars and opens the door ("Hm? Who's there?"), steps out to look, gives up
("Must have been rats.") and walks back. The door stays open.

## The demo

`LAYOUT=gen` in the dungeon demo builds the generated dungeon (dungeon.lua) and plays the rule book on
it (rule_book.lua): doors, keys, the seal, bars, bombs, puzzle torches, the crate and plate, chests,
the guard and stand-in foes that hear. `RULES_SHOW=doors` and `RULES_SHOW=stealth` play by themselves
for the videos.

Not yet: real enemies (stand-ins until task 185), online sync of doors and the guard, the fortress in
the torchlight demo.

## Sources (ideas only, written anew)

- J. Dormans, *Adventures in Level Design: Generating Missions and Spaces for Action Adventure Games*,
  PCG Workshop 2010: a mission (what you do, in order) made first, the space built to fit it.
- J. Dormans and S. Bakkes, *Generating Missions and Spaces for Adaptable Play Experiences*, IEEE
  TCIAIG 3(3), 2011: missions and spaces as graphs rewritten by rules, lock-and-key patterns, forks.
- M. Brown, *Boss Keys* (Game Maker's Toolkit video series, 2016-2018): dungeons drawn as key/lock
  graphs; linear against branching, keys that make you come back.
- R. Gilbert, *Puzzle Dependency Charts* (Grumpy Gamer, 2014): what needs what, read backwards from
  the end; the kke::dep graph (task 211).
- Sound: the inverse-distance law (6 dB per doubling of distance) and transmission loss through doors
  and walls, as any acoustics text gives them.
