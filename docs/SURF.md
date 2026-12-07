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
angle and side, crest length and shoulder, the whitewater and how it fades, where the peak is and which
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
