# teams

A game's teams and team colours, from data/teams.json; the lobby's picks on top.

Teams (khy/Teams.h, khy/modules/TeamsModule.h). A game's teams and the colours a player can pick for them are data:
data/teams.json holds a "palette" (each colour a name and an rgb of three numbers 0..1) and "teams" (each an id, the
level's word for it, and its default "main" and "trim" colour by name). Without the file: eight teams (red, blue, green,
yellow, orange, purple, pink, teal, trimmed grey) and eleven colours. A lobby hands the module the players' picks, and
no two teams wear the same main colour (the first team's pick stands). Edit the file and the game takes it within a
second. The main colour goes on a team's bodies and base, the trim on details.


## teams.all() -> teams

Every team now, keyed by id, with its main and trim colours and their names.

The lobby's picks resolved over the file's defaults; online, a joiner gets the host's (teams.share).
- returns `teams` (table): {red = {main = Vec, trim = Vec, name = "Red", index = 0, trimIndex = 9}, ...}

```lua
for id, t in pairs(teams.all()) do print(id, t.name) end
```

## teams.colours(id) -> main, trim, name

A team's main and trim colours now, and the main colour's name; nil for no such team.

The same as teams.all()[id], without making the whole table.
- `id` (string): The team's id, "red"
- returns `main` (Vec): Its main colour (nil: no such team)
- returns `trim` (Vec): Its trim colour
- returns `name` (string): The main colour's name, "Green"

```lua
local main, trim = teams.colours("blue")
```

## teams.hex(id, scale?) -> hex

A team's main colour as "#rrggbb" for a page's style; nil for no such team.

For a HUD page's RCSS (a card's border in the team's colour); scale under 1 darkens it.
- `id` (string): The team's id
- `scale` (number, optional): Times the colour (darker under 1) (default 1)
- returns `hex` (string): "#33b84c", or nil

```lua
ui.property(hud, "card", "border-color", teams.hex("red") or "#ffffff")
```

## teams.ids() -> ids

The teams' ids in order ("red", "blue", ...).

As data/teams.json lists them; a level names its bases with these words.
- returns `ids` (table): A list of ids

```lua
local first = teams.ids()[1]
```

## teams.palette() -> colours

The colours a player can pick, in order (their index counts from 0).

The lobby's colour rows show these; teams.pick and teams.share take a name or that index.
- returns `colours` (table): {{name = "Red", colour = Vec}, ...}

```lua
for i, c in ipairs(teams.palette()) do print(i - 1, c.name) end
```

## teams.pick(id, main, trim?)

Sets a team's colours, by palette name or index, over the lobby's.

A game without a C++ lobby picks this way; trim left out keeps the team's default trim.
- `id` (string): The team's id
- `main` (string|integer): A palette colour's name or index
- `trim` (string|integer, optional): The same for the trim

```lua
teams.pick("red", "Orange", "Black")
```

## teams.share(indices?)

Online, a joiner: paints with the host's colours; nil goes back to this machine's own.

The host's palette indices team by team, main then trim, as teams.all gives index and trimIndex.
- `indices` (table, optional): {main1, trim1, main2, trim2, ...}, or nil

```lua
teams.share(hostColours)
```
