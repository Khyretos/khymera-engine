---
id: world/every-dungeon-can-be-finished
title: "Every dungeon can be finished: a rule book checks every state; broken ones are made again"
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [195]
tags: [procedural, dungeon, wfc, rule-book, solvability, keys, locks, bombs, softlock, regenerate, reachability]
what: "In wfc_demo seed 162 the player stood in the middle of the dungeon, walled in. No generator promised a start, an end and a way between them, and nothing stopped a used-up item (a bomb on the wrong wall) from stranding a player."
why: "Kees, like BPMN (everything that starts needs an end): a good dungeon can always be finished, or at least left by the entrance; staged keys and puzzle MacGuffins (a bombable wall that looks different) must always have a fallback, unless the game is built to need an outside item (Zelda) or lets you dig (Deep Rock Galactic, Valheim)."
how: "khy/RuleBook.h: the grid becomes a small graph (one place per open area between gates; doors, cracked walls and outside gates are the ways; keys, bombs and bomb flowers the things). analyse() walks every state (where you stand, what you opened, what you picked up, bombs carried), then marks backwards which states can still reach the end and the exit. Rules read that: start-and-end, end-reachable, never-stuck, can-leave, keys-before-locks, gates-look-different. Books pick rules: static (default), zelda, diggable, none; addRule/addBook plug in more (task 204's buildings). plan() adds the progression: gates only on narrow cells the end can't be reached without (so no loop walks round a lock), keys in the stage before their door as far off the main way as possible, a cracked wall with its fallback (bomb flower, spare bombs or a crawl hole). gen::rulesStage() runs it in the dungeon and wfc generators and Context::reject() makes the layout again with the next try's seed (up to --attempts). The wfc demo also puts the player at the entrance as soon as the map is known."
purpose: "Any generated place a player must get through: a dungeon, a building (204), a level from the editor. Check the real cells, not what the generator meant, and regenerate instead of shipping a softlock."
kees: "a good dungeon will always be able to be finalized ... you should always be able to start a dungeon and end by either going to the exit or going back to the entrance"
source: Kees 2026-11-15 13:43 UTC (dungeon top view thread), the seed 162 top-view screenshot
settings:
  - name: "--rules / RULES="
    default: static
    range: static | zelda | diggable | none
    does: "the rule book; static is strict (never stuck), zelda lets the last gate need an outside item but you can always leave, diggable allows dead ends (digging is the fallback)"
  - name: "--keys / KEYS="
    default: "3 (the book's)"
    range: 0 .. 9
    does: "staged keys, a locked door at a narrow place on the way for each; fewer when the map has fewer narrow places (the note says so)"
  - name: "--cracked, --shortcuts"
    default: "1, 1"
    range: 0 .. 8
    does: "cracked walls a bomb opens, on the way to the end and as optional shortcuts (a place to waste a bomb)"
  - name: "--fallback"
    default: refill
    range: refill | spares | crawl
    does: "what saves a player who wasted a bomb: a bomb flower (bombs again every visit), enough spare bombs, or a crawl hole round the wall"
  - name: "--attempts"
    default: 24
    range: 1 .. 400
    does: "tries with a new seed when a layout breaks the book (the command still says the seed you asked for)"
proof: [tests/test_rulebook.cpp]
related: [world/one-command-makes-a-world, world/rules-per-kind-and-checks-that-reject, world/wfc-builds-from-kit-pieces]
---

## What happened

Kees's top view of wfc_demo seed 162 showed the player in the middle of the dungeon, sealed in. The
WFC path constraint already joins every corridor and room, so the map itself was whole: the player
had simply kept the spot the last place left it (the overview never moved it to the entrance). But it
showed the bigger gap: no generator promised a start, an end and a way between them, and there were no
keys, locks or puzzles whose order could be checked.

## The fix

`engine/include/khy/RuleBook.h` + `engine/src/RuleBook.cpp` (the engine), `gen::addRuleParams` and
`gen::rulesStage` (khy/Gen.h, on for `dungeon` and `wfc`), Lua `rulebook.plan/check/books`
(ScriptGen.cpp), `./khy gen` prints the report and the traced way ('*'). wfc_demo runs the book on its
own map before it builds (a broken seed is skipped), draws barred doors in the key's colour, cracked
rock with crack decals, keys, bombs and a bomb flower, lays footprints along the traced way, and you
play it: walk over keys and bombs, doors open with their key, fire throws a bomb.

Cloud numbers: the rules stage takes 0.2-0.4 ms for a 48 x 36 dungeon (2-20 states); 200 dungeon
seeds and 80 wfc seeds keep the static book. WFC dungeons have big open room clusters, so they often
have only 1-3 narrow places on the way: they get fewer keys (the note says how many fit).

## How to check it

`./khy_tests --gtest_filter='RuleBook.*'` (12 tests): staged keys, a wasted bomb with and without a
fallback, Zelda leave-rule, digging, plug-in rules, a sealed start, keys before their doors on the
traced walk, every fallback, 200 + 80 generator seeds, regenerate on a broken layout. By hand:
`./khy gen dungeon --seed 42` prints `rule book 'static': ok` and the map with the way in `*`.

## Lesson

Don't trust a generator to mean well: turn its real cells into a small graph of areas and gates, walk
every state a player can reach (including the dumb ones, like a bomb on the wrong wall), and make the
layout again when any of them can't finish or get out. Put locks only on cells the end can't be
reached without, or a loop walks round them.

## Soucouyant result (2026-11-15)

Merged at 8442b680 (task 195): rule books make every generated dungeon finishable; the sealed spawn of wfc seed 162 is the regression case.
