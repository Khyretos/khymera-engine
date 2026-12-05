# Impact feedback (impact.*)

Kees 2026-11-29: "the hits don't sound or feel impactful in both games; see other games: speed lines to convey speed,
screen shakes to indicate force, impact frames". One Lua call per hit gives all of it, by the kind of hit and its force:

```lua
impact.hit{ at = hit.pos, normal = hit.normal, force = 0.8, kind = "blunt" }
```

| What | Why it works | Setting (per kind, at force 1) |
|---|---|---|
| Camera shake | grows with the blow and dies off fast, so force reads without blurring the view (Eiserloh, "Juicing Your Cameras With Math", GDC 2016) | `shake` 0..1, `shake_seconds` |
| Camera kick | one directed jolt away from the face that was hit, fast out and eased back: the blow pushes the view the way it bounced (recoil; Vlambeer, "The Art of Screenshake", Jan Willem Nijman 2013) | `kick` (degrees, 0..15), `kick_seconds`, `fov_punch` (degrees wider at the peak) |
| Hit-stop | the game almost stops for a few hundredths of a second on contact, so the blow lands (fighting games' hit pause; Sakurai, "Hitstop", Masahiro Sakurai on Creating Games, 2022) | `hit_stop` (real s), `hit_stop_speed`, `hit_stop_from` (no stop for taps) |
| Speed lines | radial lines from the screen's edges for a moment (manga motion lines) | `lines` 0..1, `lines_seconds` |
| Flash | a light at the hit that fades at once (light.flash) | `flash`, `flash_range` |
| Particles, sound | the kind's effect and sound event at the hit (fx.play, audio.event), scaled by force | `fx`, `sound` |

Built-in kinds: `blunt` (a hammer on wood), `slap`, `bullet` (no stop, a tick of shake), `blast` (big shake, flash, long
lines), `break` (a wall giving way). Change one or add your own:

```lua
impact.define("sledge", { shake = 0.7, hit_stop = 0.09, lines = 0.6, fx = "wall_crack", sound = "weapon.hit" })
impact.scale{ shake = 0.5 }   -- a game's own "screen shake" setting
impact.lines(0.6, 0.3)        -- speed lines alone: a throw, a dash
```

The player's **Reduce motion** (Settings > Accessibility) turns the shake, the kick and the speed lines off;
`impact.scale{ shake = x }` scales the kick with the shake. The editor's Sound Graph panel has every kind under
**Hit feel**.

## Split screen

With one view the hit-stop slows the whole game (khy.timeScale) and the shake and lines cover the screen. With more
views (Application::views(): player 1 is view 1, player 2 view 2 ...) a hit reaches only the players it names, the
hitter and the one hit, the way fighting games freeze the two fighters and not the world:

```lua
impact.hit{ at = c.at, normal = c.normal, force = k, kind = "slap", viewer = { hitter, victim } }
impact.lines(0.7, 0.4, victim)     -- a thrown body: lines on their view only
local s = impact.speed(2)          -- player 2's speed now: 1, or the hit-stop's 0.05
```

- **Shake**: only those views' cameras shake.
- **Speed lines**: drawn inside those views' rectangles.
- **Hit-stop**: the game's time is not slowed; each named player gets a stop instead, read with `impact.speed(player)`
  in Lua or `ScriptModule::impactSpeed(player)` in C++. The game's player code multiplies its animation and movement
  dt by it, so those two freeze for a moment and everyone else plays on. Physics debris is not slowed.

No `viewer`: every view.

Code: `engine/include/khy/ImpactFeedback.h` (the numbers, testable), `engine/src/modules/ScriptImpact.cpp` (Lua).
Used by Kreative Destruction (tools.lua: every swing that lands, each break) and Chaos Buddies.
