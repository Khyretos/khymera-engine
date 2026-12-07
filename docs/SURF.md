# Surf spots

A surf spot (S-1207, G369; `khy/SurfWave.h`, `khy/ScriptSurf.h`) is the open sea's swell plus breaking
waves: they come in sets, rise out of the swell, stand up as they reach the break line and peel along
their crest, then roll on as whitewater until they run out on the beach.

## The same waves for everyone, nothing sent

Every number about the waves is a function of the time alone: which wave of the schedule is where, how
big it is (from the spot's seed and the wave's number, an integer hash), where along its crest it has
broken. Every player computes them from the session's shared clock, `net.time()` (the host's session
time; a client's estimate of it from the snapshots' send times, `NetClient::serverTime`). So a beach of
players sees the same sets and the same peel without one byte of wave data on the network.

## Making a spot

The editor's **View > Surf spot** edits the spot the running game loaded, live: face height and the
size spread, how the set builds, waves a set, period, lull, speed, how the face stands up, the peel
angle and side, crest length and shoulder, the whitewater and how it fades, the lip's curl and the wall under it, where the peak is and which
way the waves go, the seed, and the swell's Gerstner waves. A side view (along the waves' travel) and a
top view (each crest, broken parts white, the throwing lip orange) show it at the game's clock or a time
you scrub. **Save** writes `surf/<name>.surf.json` in the game's folder.

The peel angle decides whether a wave is makeable: the break runs along the crest at
speed / tan(angle). At 45 degrees it runs as fast as the crest comes in; below about 25 it closes out.

## In Lua

```lua
assert(surf.load("reef"))
local f = surf.face(board.pos)        -- height, normal, flow, wave, steepness, stage, toPeel, onFace, broken, lip
local y = surf.height(Vec(x, 0, z))   -- swell and breakers
for _, c in ipairs(surf.crests()) do print(c.index, c.height, c.breaksAt) end
```

## Cost

`height` is about 0.3 us and `face` 1.3 us on the cloud test machine (tests/test_surf_wave.cpp), so a
surfer's board, the camera and foam spots take a few hundred calls a frame at most. The barrel and lip
(G370) are drawn from `face()` as a separate layer, because a height field cannot fold over itself.

Tests: tests/test_surf_wave.cpp.

## The breaking waves on screen (G370)

The sea's grid is a height field: it can carry the swell but not a lip that folds over the face. So each
breaking wave near the camera (within 140 m) gets a ribbon of its own (`khy::buildSurfBreakers`,
khy/SurfBreakers.h), rebuilt every frame from the same shared-clock model the physics reads, and drawn by
the sea's own water shader (engine/shaders/ocean.vert's breaker mode), so it has the same colour,
reflections and small waves as the water round it:

- across the wave, the profile from the model: the long back slope, the crest, and the face, which stands
  up as the wave comes in;
- under a thrown lip the face is pulled into a wall (the spot's **Face wall**);
- the lip itself is thrown forward off the top and falls as it goes, like water leaving a ledge: out to
  2 x **Lip curl** x the height ahead of the top, down to a quarter of the height over the trough, so the
  water's surface crosses the same vertical line more than once (the barrel);
- whitewater foam on the broken part (most just behind the peel, thinning as the bore rolls on) and white
  at the lip's edge;
- spray (`khy::surfSpray`, the spot's **Spray**): a fine mist off the lip as it throws and a burst where it
  lands, emitted as the scripts' particles. It is picked from a hash of the shared clock, so every player
  sees the same puffs. At most 1,500 a second (`SurfBreakerSettings::sprayPerSecond`; the phone gets half).

The ribbon's edges sit a few centimetres under the sea, which covers them, so the two never fight for the
same pixels. Tests: tests/test_surf_breakers.cpp (the lip folds over the face, foam only once broken, the
spray's budget and that it is the same for everyone, the rebuild's cost).

## Surfers (G371)

`khy::SurfRider` (khy/SurfRider.h) is one surfer and their board on the spot's waves, stepped on the shared
clock (at most 1/120 s a step, so a slow frame doesn't change the ride):

- **Paddling**: lying on the board, the arms push up to the board's paddle speed; the water's slope and its
  movement push the board too, and drag holds it to the water forwards and sideways.
- **Catching**: on a face at least *catch steepness* steep, moving towards the beach at *catch speed* x the
  wave's speed, the wave has the board (`caught`, the moment to pop up).
- **Popping up** takes *pop-up time*; then **riding**: the face's slope drives the board (near the top of a
  breaking wave the water itself moves at nearly the crest's speed, which is what carries a surfer), the rails
  hold the line (*rail grip*), a lean carves, more with speed, and a carve costs speed.
- **Wiping out**: the lip landing on whoever is there in the *lip time* after the wave breaks at that spot,
  or riding straight down a face steeper than *too steep*. The surfer is held under (*held down*, longer on a
  bigger wave), tumbling with the whitewater; the leash keeps the board within its length (the board, far
  lighter, does the moving); then they surface, reel the board in and lie on it again.

Every number is the board's file (`<game>/surf/<name>.board.json`, kind `khymera.surfboard`), edited in the
Surf spot view's **Surfboard** section, live for every surfer in the running game. Lua: `surf.board`,
`surf.rider`, `surf.control`, `surf.riderState`, `surf.removeRider`.

Tests (tests/test_surf_rider.cpp): a bot that paddles in as a wave comes, pops up once it has it and angles
along the crest rides 10.9 s and 50 m along the crest at up to 9.2 m/s; without popping up there is no ride;
sitting at the peak as it pitches is a wipeout, the board stays within the leash (1.2 m of 2.4 m), and the
surfer surfaces and gets back on; the same inputs give the same ride; the board file round-trips.

## The beach online (G372)

demos/surf_demo is the hangout: the sea, the spot and the board from its `surf/` folder, your surfer, the
other players' surfers and bots (`scripts/surf_beach.lua`). Online, each machine steps only its own surfer
and sends its state with `net.setState` (where, how fast, which way, paddling / riding / wiped out); the
others read it with `net.states`. The waves are never sent. Nearby voice chat is the engine's
(khy::VoiceModule, docs/NETWORKING.md "Voice"): a voice comes from where that player's state says they are,
so from their board in the lineup. **V** watches the next surfer (spectating), then back to your own.

## Frame budget (G373)

The surf beach is a hangout: up to 16 players surfing, paddling, sitting on the sand and talking. The
targets are the Steam Deck at 60 fps (16.7 ms, 1280x800) and the test phone (Xiaomi 23013PC75G) at
30 fps (33.3 ms) with half-resolution water and half the particles. The reference post runs at 60 fps
on the Deck; that is the bar. Each system gets a slice, with room left for the frame's spikes:

| System | Deck (ms, GPU unless said) | Phone (ms) | What is in it |
|---|---|---|---|
| Sea surface | 2.0 | 4.0 | the ocean mesh (256 cells round the camera, swell in the vertex shader) plus the breakers' height in the same pass |
| Breaker layer (G370) | 1.5 | 3.0 | the standing face, barrel and lip as a mesh along each crest near the camera (only the one or two waves within 120 m) |
| Foam and spray | 1.0 | 2.0 | at most 4,000 spray particles on the Deck, 2,000 on the phone; foam as a texture on the water, not particles |
| Players | 2.0 | 4.0 | 16 skinned surfers and boards; the 8 nearest at full detail, the rest at lower levels (crowd LOD) |
| Beach, sky, props | 3.0 | 6.0 | terrain, palms, rocks, sky; baked lighting where it can be |
| Post and UI | 2.0 | 3.0 | tone map, FSR/upscale, the hangout UI |
| Waves on the CPU | 0.3 (CPU) | 0.6 (CPU) | surf.face/height for 16 boards x 8 samples, the camera, foam spots: about 300 calls a frame (test: 0.13 ms a frame on the cloud machine; a face takes the swell's slope from its own derivatives, `OceanWaves::heightAndSlope`) |
| Breaker mesh build (G370) | 0.5 (CPU) | 1.0 (CPU) | rebuilding the ribbons each frame (tests/test_surf_breakers.cpp `RebuildingEveryFrameIsCheap`) |
| Surfer physics (G371) | 1.0 (CPU) | 2.0 (CPU) | 16 boards on the face, paddle, pop-up, wipeouts with the leash |
| Voice (G372) | 0.5 (CPU) | 1.0 (CPU) | Opus encode of our voice, decode of up to 4 speakers at once, positional mixing |
| Network | 0.3 (CPU) | 0.5 (CPU) | 16 players' states; no wave data (the shared clock does that) |
| Total | 12.5 GPU + 2.6 CPU main | 22 GPU + 5.1 CPU | leaves 4 ms on the Deck and 11 ms on the phone |

How it is checked: tests/test_surf_wave.cpp `ABeachOfSurfersFitsTheWaveBudget` runs a frame's worth of
wave queries (16 boards x 8 samples + 150 more) five times and fails when even the fastest run is over the CPU slice (the slower runs are other programs on a shared machine); the demo's bench run
(`KHY_BENCH`, with bots) will measure the GPU lines on soucouyant and on the phone once G370-G372 exist.
No Steam Deck is at hand: its numbers come from the PC with the GPU clock capped, until one is.
