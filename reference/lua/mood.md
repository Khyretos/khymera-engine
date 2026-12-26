# mood

Sky, sun, fog, colour look and ambience in one go, by name (docs/MOODS.md).

A mood sets the sky, the sun, fog, colour grading and ambient sound together. Shipped ones (clear_day, golden_hour, sunset, night, misty_morning, ...) and the game's own in its moods/ folder.

## mood.current() -> name

The name of the mood in use now.

The name of the mood the game uses now ("" if none was set).
- returns `name` (string): The mood's name

## mood.list() -> names

Every mood a game can use, by name.

The names of every mood: the engine's and the game's own moods/ files.
- returns `names` (string[]): Mood names

## mood.set(name) -> ok, reason

Switches to a mood; true, or false and the reason.

Switches the game's look to the mood. A clock running (clock.start) stops, since the mood's own time of day wins.
- `name` (string): A mood name (mood.list())
- returns `ok` (boolean): True if it was set
- returns `reason` (string|nil): Why not, when ok is false

```lua
local ok, why = mood.set("golden_hour")
if not ok then print("no mood:", why) end
```
