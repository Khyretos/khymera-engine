# clock

Day and night - time passes, the sun and moon move, the light follows.

The day-night clock (khy/DayNight.h, docs/MOODS.md). Once started, the hour runs on (a whole
day takes dayLength real seconds, 20 minutes by default), the sun and moon move, and the
lighting goes from dawn through golden hour and dusk to a moonlit night. The hooks Dawn, Dusk
and Hour (e.hour) fire as it passes them. Choosing a mood (mood.set, a scene) stops the clock,
because that look wins.


## clock.dayLength(seconds?) -> seconds

Reads or sets how many real seconds a whole day takes.

1 to 864000 (ten real days).
- `seconds` (number, optional): Omit to read
- returns `seconds` (number): The length now

## clock.hour() -> hour

The hour now as a number, 0..24 (7.5 is half past seven).

For the time as text, use clock.time.
- returns `hour` (number): 0..24

## clock.isDay() -> day

True between sunrise and sunset.

Whether the sun is up.
- returns `day` (boolean): The sun is up

## clock.mode(mode?) -> string

"cycle", "day" or "night": time passes, or it is always midday, or always midnight.

A game offers it as its own setting (settings.add, a choice) and calls clock.mode(settings.get(key)). Day and night stand the clock still at the middle of the day or the night of its sunrise and sunset; clock.start, set and resume then leave the hour alone until the mode is "cycle" again. Lights the scene even when no script started the clock. With no argument it only returns the mode.
- `mode` (string, optional): "cycle", "day" or "night".
- returns `None` (string): 

```lua
clock.mode(settings.get("mygame.dayNight"))
```

## clock.moon(phase?) -> phase

Reads or sets the moon's phase (0 new, 0.25 first quarter, 0.5 full).

A game moves it day by day; numbers wrap round (1.25 is 0.25).
- `phase` (number, optional): 0..1; omit to read
- returns `phase` (number): The phase now

## clock.moonLight(scale?) -> scale

Reads or sets how strongly the moon lights the scene (0 none, 1 the engine's, up to 3).

The moon's light also follows its phase (a full moon is brightest) and the weather (clouds dim it). A scale, so a game can have bright fairy-tale nights or near-black ones.
- `scale` (number, optional): 0..3; omit to read
- returns `scale` (number): The scale now

```lua
clock.moonLight(1.5)
```

## clock.moonSky(scale?) -> scale

Reads or sets the moonlit sky's blue glow in the shadows (0 none, 1 the engine's, to 3).

Follows the phase too, and clouds in front of the moon take most of it away.
- `scale` (number, optional): 0..3; omit to read
- returns `scale` (number): The scale now

```lua
clock.moonSky(0.5)
```

## clock.nightExposure(share?) -> share

Reads or sets how much of the night's exposure lift is kept (0 none, 1 the engine's).

At deep night the engine lifts the exposure to 2.2 so moonlit shapes read. A lamp-lit town washes out under it (its pools merge into one glow); a lower share keeps the night dark and the pools separate.
- `share` (number, optional): 0..1.5; omit to read
- returns `share` (number): The share now

```lua
clock.nightExposure(0.4)
```

## clock.nightSaturation(amount?) -> amount

How much colour is left at night, 0 grey to 1 the engine's look.

Below 1 the picture's saturation eases down from dusk to deep night; 1 (the default) leaves it alone. Kept between 0 and 1.5. Without an argument it only reads.
- `amount` (number, optional): 0 grey .. 1 no grading .. 1.5
- returns `amount` (number): The amount now

## clock.pause()

Stops time; the sky keeps the look it has.

clock.resume goes on from here.

## clock.resume()

Time passes again after clock.pause.

Starts the clock from where it is if it wasn't running.

## clock.running() -> running

True while time is passing.

False when paused, stopped, or taken over by a mood.
- returns `running` (boolean): Time passes

## clock.set(hour)

Jumps to an hour (18.5 is half past six); stays frozen unless started.

The light changes at once. Hours wrap round (25 is 1).
- `hour` (number): 0..24

```lua
clock.set(18.5)
```

## clock.start(opts?)

Starts time passing, from an hour, with the day's length and sun path.

Every field is optional; ones left out keep what they were.
- `opts` (table, optional): The day

```lua
clock.start{hour = 7, dayLength = 1200}
```

## clock.stop()

The clock lets go of the lighting, which stays as it was.

Time stops and a mood or a script can light the scene again.

## clock.sun() -> towards, elevation

The direction towards the sun and how high it stands, in degrees.

The elevation is below 0 at night.
- returns `towards` (Vec): Unit vector towards the sun
- returns `elevation` (number): Degrees above the horizon

## clock.time() -> text

The time now as text, "07:30".

Hours and minutes, 24-hour.
- returns `text` (string): "HH:MM"

```lua
ui.text(hud, "clock", clock.time())
```
