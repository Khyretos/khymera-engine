# sky

The living sky's knobs - stars, meteors, cloud motion, light, shadows and volume.

How alive the sky is (khy/Sky.h SkyLife). Each knob is a number from 0 (off) up to its
maximum; true is 1 and false is 0. Call a knob without an argument to read it.
The player's sky settings (Settings > Sky) scale these down further on slower machines.


## sky.cloudGlow(amount?) -> amount

Sunset light on the clouds' undersides, 0..2 (0 = off).

Around sunset the low sun lights the clouds' undersides warm orange to pink.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.cloudLight(amount?) -> amount

Sun and moon light through the clouds, 0..2 (0 = flat).

Sun and moon light through the clouds - lit tops, dark bases, bright edges.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.cloudMotion(amount?) -> amount

Clouds change shape as they drift, 0..2 (0 = fixed shapes).

How much the clouds change shape as they drift (faster in wind).
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.cloudShadows(amount?) -> amount

Cloud shadows moving over the ground, 0..2.

How strong the moving cloud shadows on the ground are.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.cloudVolume(amount?) -> amount

0 = the flat painted cloud layer, up to 1 = ray-marched volumetric clouds.

How the clouds are drawn: 0 is the cheap flat painted layer, 1 is volumetric - ray-marched
through a real 3D layer, with heaped cumulus, dark bases, storm towers and shadows cast by the
same shapes. Between 0 and 1 it is volumetric with fewer steps. Neither replaces the other.

- `amount` (number|boolean, optional): 0..1; omit to read
- returns `amount` (number): When read: the value now

## sky.cloudsOverPicture(on?) -> on

true: the engine's clouds drawn over the mood's sky picture too (default false).

The engine draws its clouds (the flat layer, or the volumetric one) over the gradient sky. A mood
with a sky picture shows the picture as it is, and the moods' pictures are "Pure Sky" ones with no
clouds. Set this to true to draw the weather's clouds over the picture as well (G398).

- `on` (number|boolean, optional): true or false (1 or 0); omit to read
- returns `on` (number): When read: 1 or 0

```lua
mood.set("golden_hour")
weather.set("partly_cloudy", 0)
sky.cloudsOverPicture(true)
```

## sky.life(knobs?) -> knobs

Reads every knob as a table, or sets several at once ({twinkle = 0.5, ...}).

With a table, sets the knobs it names (every value is checked before any is set). Without, returns all of them.
- `knobs` (table, optional): Any of twinkle, starColors, milkyWay, meteors, cloudMotion, cloudLight, cloudShadows, cloudVolume, cloudGlow, cloudsOverPicture
- returns `knobs` (table<string, number>): When read: every knob's value

```lua
sky.life{meteors = 15, milkyWay = 1.5, cloudVolume = 1}
```

## sky.meteors(amount?) -> amount

Shooting stars - about two a minute at 1, a shower at 15.

How many shooting stars cross a clear night sky.
- `amount` (number|boolean, optional): 0..15; omit to read
- returns `amount` (number): When read: the value now

## sky.milkyWay(amount?) -> amount

The faint band of the galaxy across a clear night, 0..2.

How bright the Milky Way is on a clear night.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.starColors(amount?) -> amount

Spread of star colours and brightness, 0..2 (0 = all alike).

How much stars differ in colour (blue-white to red) and brightness.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now

## sky.twinkle(amount?) -> amount

How much the stars twinkle, 0..2 (more near the horizon).

Star twinkle; stronger near the horizon, where the light goes through more air.
- `amount` (number|boolean, optional): 0..2; omit to read
- returns `amount` (number): When read: the value now
