# Break the City

A game made only from a process diagram: the proof of concept of the game process notation
(task 209h, [docs/PROCESS.md](../../docs/PROCESS.md), plan [docs/plans/gpmn.md](../../docs/plans/gpmn.md)
section 10). A small city is generated from a seed and checked by a rule book; then you have three
minutes to bring half of its buildings down with wrecking charges. Fall off the edge and you are put
back on the street, with every building you knocked down still down.

## Run it

It is Lua only and runs in the starter game's program (`game.json` "host"), so there is nothing to
build for it once `starter_game` is built:

```sh
./khy game break_the_city                        # play
KHY_OPTION_BOT=1 ./khy game break_the_city       # the bot plays it to the end, then quits
KHY_OPTION_BOT=1 KHY_OPTION_FALL=1 ./khy game break_the_city   # and walks off the edge once (the Recover path)
tools/check_game break_the_city --headless --frames 1800 --shots 600:mid.png
```

Controls: WASD to walk, the mouse to look, **F** (or **RT** on a pad) throws a wrecking charge where you look.

## How it works

The game is the diagram in [process.gpmn.json](process.gpmn.json):

| Node | Kind | What it does |
|---|---|---|
| start | start | |
| city | generate | `what = city`, `book = static`, `seed = 7`, `tries = 3`: the script makes the street map from the seed and keeps it only when the rule book says it can be finished (start corner to far corner, never stuck); otherwise the next seed |
| race | first | the goal and the clock race: the first to happen cancels the other |
| half | destroy | `of = buildings`, `percent = 50` |
| clock | timer | 180 s |
| respawn | do | `call = respawn`: back on the street |
| win, lose | ends | |

and one Recover way: `half --die--> respawn -> half`. The interpreter keeps what `half` had counted when
it comes back from its Recover path (lesson `process/falling-off-does-not-mend-the-city`).

[scripts/game.lua](scripts/game.lua) never decides who wins. It does only what the diagram asks of
the world: it builds the city when the Generate step runs (breakable structures that carry their own
weight, `breakable.structure`), tells the diagram when a building is down (`process.signal(p, "destroy",
"buildings", 1, total)` when less than half of it stands, `breakable.standing`), puts the player back
when the Do step says `respawn`, and fails the diagram with `die` when the player falls below the city.

Open the diagram in the editor (**View > Game process**, or `KHY_PROCESS_FILE=games/break_the_city/process.gpmn.json`)
and change the numbers: 30 % in 60 seconds is a different game, with no change to the script.

[process-broken.gpmn.json](process-broken.gpmn.json) is a copy broken on purpose: the goal and the clock
race, then wait for each other at an All join, which only one of them can ever reach. `process.load`
refuses it and the editor's bar says why in plain words.

## In the launcher

The editor's Projects page marks it "(game process)" and says it can be finished; a game whose diagram
can't be finished says so with the first problem (`projects::processGames`, engine/src/ProjectList.h).

## Tests

`tests/test_break_the_city.cpp`: the diagram passes the checks, the broken copy is refused in plain
words, a bot run wins after a fall without losing the buildings down, the clock wins when the city
stands, the launcher lists process games that can be finished first.
