# weather

Weather - clear to storm, fog and snow, with wind, wet ground, lightning and hooks.

Weather (khy/Weather.h, docs/MOODS.md "Weather"). One system any game can run: weather types
(clear, partly_cloudy, overcast, drizzle, rain, storm, fog, snow, blizzard, heat, or your own)
blend into each other over seconds, and drive the clouds, rain and snow particles, wet and
snowy surfaces, wind on foliage and cloth, the light, and lightning. Every effect has a game
scale here and a player setting on top, so players can lower or turn off each one. It starts
on the first weather.set, weather.random or weather.start; hooks WeatherChanging,
WeatherChanged, RainStarted, RainStopped, SnowStarted, SnowStopped, Lightning and Thunder
follow it.


## weather.changing() -> changing

True while one weather is still blending into the next.

Between WeatherChanging and WeatherChanged.
- returns `changing` (boolean): Blending

## weather.clouds(scale?) -> scale

How much of the weather's cloud cover is drawn, 0 none to 1; returns it without one.

The game's scale for the cloud layer; the player's setting scales it again.
- `scale` (number|boolean, optional): 0..1; omit to read
- returns `scale` (number): Only when reading

## weather.config(config) -> ok, reason

Sets several weather types and which weather follows which (for weather.random).

`types` is a list like weather.define's; `transitions` gives, per weather, the ones it can turn
into with a weight each ({clear = {partly_cloudy = 3, fog = 1}}).

- `config` (table): {types, transitions}
- returns `ok` (boolean): It was taken
- returns `reason` (string|nil): What is wrong with it

```lua
weather.config{transitions = {clear = {partly_cloudy = 3, fog = 1}, fog = {clear = 1}}}
```

## weather.current() -> name

The weather's name now (the one it is going to while it changes).

The target of a change that is still blending.
- returns `name` (string): "rain"

## weather.define(type) -> ok, reason

Adds a weather type, or changes a built-in one (fog, wind, rain...).

Fields left out keep the defaults: clouds, rain, snow and fog 0..1, wind m/s (2), gust 0..1
(0.3), temperature degrees C at midday (15), lightning strikes a minute (0), sunlight,
ambient and saturation multipliers (1).

- `type` (table): The weather type
- returns `ok` (boolean): It was added
- returns `reason` (string|nil): What is wrong with it

```lua
weather.define{name = "sandstorm", fog = 0.8, wind = 20, gust = 0.6, saturation = 0.6, temperature = 38}
```

## weather.ground(wetness, snow?)

Sets how wet and how snowy the ground is now (0..1), say after a cut scene.

They then dry and melt, or soak and settle, as the weather goes on.
- `wetness` (number): 0 dry, 1 soaked
- `snow` (number, optional): 0 bare, 1 white (default: as it is)

```lua
weather.ground(1, 0)
```

## weather.lighting(on)

Whether the weather changes the light (darker storms, grey days); false gives it back.

Off, the scene's own lighting stays as it was set.
- `on` (boolean): true to let the weather light the scene

## weather.particles(scale?) -> scale

How much rain and snow falls on screen, 0 none to 2; returns it without an argument.

The game's scale; the player's particle setting scales it again. false is 0, true is 1.
- `scale` (number|boolean, optional): 0..2; omit to read
- returns `scale` (number): Only when reading

## weather.random(min?, max?, transition?)

Lets the weather change by itself every so often; random(false) stops it.

Every min to max seconds the weather turns into one its transitions allow, blending over
`transition` seconds.

- `min` (number|boolean, optional): Seconds at least (default 120); false stops it
- `max` (number, optional): Seconds at most (default twice min)
- `transition` (number, optional): Blend seconds (default 40)

```lua
weather.random(300, 900, 60)
```

## weather.set(name, seconds?) -> ok, reason

Blends to a weather over some seconds (30); returns true, or false and why.

0 seconds changes at once. weather.types() lists the names.
- `name` (string): A weather type: "rain"
- `seconds` (number, optional): Blend time (default 30; 0 at once)
- returns `ok` (boolean): It started
- returns `reason` (string|nil): No weather with that name

```lua
weather.set("storm", 60)
```

## weather.start()

Starts the weather system as it is (clear) without changing it.

For a game that only wants the clock's light and the wind; weather.set starts it too.

## weather.state() -> state

Every number the weather has now (rainFall, wetness, windVector, flash...).

The blended type numbers (clouds, rain, snow, fog, wind, gust, temperature, lightning,
sunlight, ambient, saturation) and what follows from them: rainFall and snowFall 0..1,
fogDensity per metre, windSpeed m/s with gusts, windDirection degrees, windVector, wetness
and snowCover 0..1, flash 0..1, visibility in metres, and weather and changing.

- returns `state` (table): {rainFall = 0.6, wetness = 0.4, windVector = Vec, ...}

```lua
if weather.state().wetness > 0.5 then play.say("Soaked again.") end
```

## weather.stop()

Stops every weather effect and gives the lighting back.

The particles stop and the light goes back to what the scene set. weather.set starts it again.

## weather.surfaces(scale?) -> scale

How wet and snowy surfaces look, 0 none to 1; returns it without an argument.

The game's scale for wet shine, puddles and snow on surfaces; the player's setting scales it again.
- `scale` (number|boolean, optional): 0..1; omit to read
- returns `scale` (number): Only when reading

## weather.time(hour?)

Sets the hour the weather lights for by hand; time(nil) follows the clock again.

The hour (0..24) decides how warm it is and how the light falls. Normally it follows clock.*.
- `hour` (number|nil, optional): 0..24, or nil for the clock's

## weather.types() -> names

The names of every weather type, built-in and the game's own.

The built-in ones and any added with weather.define or weather.config.
- returns `names` (string[]): {"clear", "rain", ...}

## weather.wind(degrees)

Sets which way the wind blows, in degrees (0 north, 90 east).

The direction the wind blows towards; its strength comes from the weather.
- `degrees` (number): 0 = north (-z), 90 = east (+x), as the sun's azimuth
