# cb

Chaos Buddies match data and restart

Two helpers of the Chaos Buddies game: its tunable data files and the match restart. A game table, not the engine: since 19 Dec each is the engine's data.load, khy.restart, khy.restarts or khy.keep under its old name.

## cb.data(name) -> data, why

Loads data/<name>.json (and its variants) from the game folder as a table.

Chaos Buddies keeps its numbers (match, items, crates) in data files so they can be tuned without code. It is the engine's data.load: the same table all round, kept up to date when the file changes; nil and why when the file is missing or broken.

- `name` (string): The data file, e.g. "match", "items", "crates"
- returns `data` (table): The file as a table
- returns `why` (string): Why not (only with nil)

## cb.match() -> n

Which match this is (0 the first, one more each cb.restart).

A script that keeps something in shared across its own reload (the item slots) starts it empty when the number changed: a new match starts clean.

- returns `n` (integer): The match's number

## cb.restart()

Starts a new match: every script reloads at the start of the next frame.

Everything the scripts made (walls, crates, HUD) is made again. Never call it from inside the script that must survive; it takes effect after the frame.


## cb.setup(setup?) -> setup

Keeps the match setup (map seed, teams) across cb.restart, or reads it back.

cb.setup{seed = 42, teams = 4} keeps the table in the game (plain values only); cb.setup() returns it, an empty table before any.
The lobby's board sets it on a re-roll and restarts; arena.lua builds the generated map from it (scripts/_mapgen.lua).

- `setup` (table, optional): The setup to keep; none reads it
- returns `setup` (table|nil): The kept setup, when called with none
