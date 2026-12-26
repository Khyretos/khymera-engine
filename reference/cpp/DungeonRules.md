# khy/DungeonRules.h

The dungeon rule book, round 2 (task 210, docs/DUNGEON_RULES.md): a generated dungeon is made in layers and kept only when every layer passes. "We need to focus on the rule book and how we can apply rules and define rules to make better dungeons" (Kees, 2026-11-15).

- `struct Tier`: One difficulty tier. Every field is a generator parameter's default (a parameter set to something else wins), so a tier is only a starting point: tune it afterwards.
- `const std::vector<Tier>& tiers()`: The difficulty tiers.
- `const Tier* findTier(const std::string& name)`: nullptr when unknown
- `int roomsFor(const Tier& tier, int players)`: Rooms a tier makes for `players` people: its range's top for one, about one more room per player after that... see roomsFor's comment in the .cpp for the curve; capped at 40.
- `int enemiesFor(const Tier& tier, int players)`: Enemies in a slay room for `players` people (more friends, more to fight).
- `const std::vector<std::string>& sectionNames()`: The section names the "sections" parameter takes, in any order, comma separated: key       a key from a room before a locked door (the 195 rule book places it) slay      clear the room of its enemies (a slay quota): the room's ways on open torches   light every torch in the room (the first puzzle) button    push the crate onto the plate (a weighted button) lure      a guard behind a window door: make a noise so he opens it boss      the end: slay the boss (behind the seal when the dungeon has forks) treasure  the end: take the treasure (instead of the boss)
- `const std::vector<std::string>& conditionNames()`: The room clear conditions a section can be (slay, torches, button).
- `void addParams(Generator& generator)`: The parameters this book adds: tier, players, sections, goal, forks, style, floors, storey, rewards, rusty, coop, lure, enemies. A generator that has them is a tiered dungeon.
- `bool tiered(const Params& params)`: Whether the params carry this book's parameters, and the tier they name (nullptr: "custom").
- `const Tier* tierOf(const Params& params)`: the tier named, or nullptr ("custom" or no book params)
- `struct Wanted`: What the parameters ask for once the tier's defaults are filled in.
- `Wanted wanted(const Params& params)`: What a dungeon should contain for these settings.
- `Stage missionStage()`: The stages (GenDungeon.cpp puts them in order): mission after the graph, puzzles after the 195 rules, populate after dress (GenDungeon runs it instead of the plain spawns when active), check last.
- `Stage puzzlesStage()`: sections as room clear conditions, the seal, the lure, dead-end rewards, doors by rule
- `Stage populateStage()`: enemies, guard, boss and props by the rules; a fortress's heights and stairs
- `Stage checkStage()`: the dungeon as a khy::dep graph, checked with the rules; made again when it fails
- `dep::Graph depGraph(const Layout& layout, int players = 0)`: The finished layout as a dependency graph (one area per open region between gates; see the top of this file). `players` 0: the layout's own "players" parameter (1 without one).
- `struct Finding`: This book's own rules over a finished layout (the dep check is separate).
- `std::vector<Finding> checkRules(const Layout& layout, const dep::Graph& graph, const dep::Report& report)`: Checks a dungeon against the rules and lists what is wrong.
- `bool isGate(char glyph)`: a gate of either book (doors, cracked, outside, bars, seal, window, hidden)
