# Kreative Destruction: specification

Status: **draft 2, answered by Kees 2026-11-23 14:09** (his answers: [DECISIONS.md](DECISIONS.md) "Answered", D-15 to D-25). MVP step M1 is being built.
Nothing past the MVP below gets built until Kees has said yes to this spec.

Read with: [../IDEA.md](../IDEA.md) (the pitch), [DECISIONS.md](DECISIONS.md) (every choice and why),
[ASSETS.md](ASSETS.md) (every Synty Construction model: where and when it is used),
[../TASKS.md](../TASKS.md) (the steps, small enough for a local model to take one).

## 1. The core loop (one minute of play)

```
 break a piece off ──> pick it up ──> carry it to the skip ──> paid ($) + XP
        ^                                                          │
        │                                                          v
  stronger swings, bigger loads <── level up: 3 points <── buy a better tool at the base
```

- **Break**: swing the tool at a wall. Each hit breaks bonds round the hit point; the size of the hole
  depends on the tool's power times your strength. Pieces that lose their hold fall off.
- **Carry**: look at a loose piece and press Use. You carry it if it is under your carry limit
  (strength). Heavy loads slow you down. Drop or throw it with Use again.
- **Deliver**: drop it into the skip. Payout = `mass (kg) x material price ($/kg) x size bonus`.
  The size bonus is 1.0 for a hand-sized piece and grows with the piece's size (up to x3 for a
  whole wall panel). Pieces smaller than 5 cm turn to dust and pay nothing (the engine already
  removes them, task 218-12).
- **Spend**: at the base's computer buy tools; on level up put 3 points into strength, speed or stamina.

## 2. The MVP (the first playable version)

The MVP is **one job, solo, about 15 minutes**: the foreman's first day, a small wooden hut.
It is done when Kees can play it from start to "job done" and it is fun to knock the hut down.

| # | Piece | What the player sees | Engine parts it uses |
|---|---|---|---|
| M1 | The site | A quiet street and a fenced plot. From where you start: the wooden hut straight ahead, the base (portable office) on your left, the container (skip) on your right, the foreman in between. Cones, pallets, a wheelbarrow and floodlights round it | `physics.box`, `models.load/spawn` (Synty Construction), `mood` |
| M2 | The hut | A small wooden house (about 4 x 3 m, one door, two windows, a plank roof on beams) built from breakable wood: planks split along the grain, beams hold the roof until they go | `breakable.structure` with `wood` (and the material library, task 220), stress solver (roof falls when its walls go) |
| M2b | Things inside | The hut has a table, chairs, a shelf and boxes (Synty POLYGON Office / Town props): break them or carry them to the container | `models.spawn` + bodies; furniture pays by its material |
| M3 | Swing a tool | Claw hammer to start: small chips and single planks. Sledgehammer (first purchase): holes, whole planks fly. The tool is in the hand and swings with a clip | `player.hold`, `player.strike`, `breakable.blast` at the hit point (power from tool x strength) |
| M4 | Pick up and carry | Look at a loose piece, press Use: it comes to your hands (or onto your shoulder when long). The HUD shows its weight and what it pays | **new game C++** (see 5): find the piece under the crosshair, carry it as a held body, drop it |
| M5 | The skip | Drop a piece in: a coin sound, "+$4 brick 12 kg x1.4" floats up, the piece is gone | the same game C++ (takes the piece out of the breakable) + Lua payout |
| M6 | Money, XP, level | HUD: money, level and XP bar, carry weight. Level up: a panel to put 3 points into strength, speed, stamina | Lua + RmlUi page (`ui.load`), `store` to save |
| M7 | The base computer | Walk up to the portable office, press Use: a shop with the tools (claw hammer owned, sledgehammer $150, others greyed "later") | Lua + RmlUi page |
| M8 | The foreman | A builder (Synty character) by the base. Short lines, step by step: "First day on the job? Knock a hole in that wall." -> "Pick up that plank, bring it to the skip." -> "Buy a sledgehammer on the computer." -> "Now take the whole hut down." -> "Job done! Here's your pay." | Lua (`subtitles.say` or a speech bubble page), the foreman as a model with an idle clip |
| M9 | Job done | When 90% of the hut's mass is in the skip (or dust): a summary (pay, XP, best piece) and "Next job: coming soon" | Lua |
| M10 | Save | Money, level, stats, owned tools and the tutorial step outlive a restart | `store` |
| M11 | First person | V switches to first person with a dot in the middle; its size is a setting (0 = off). You start in third person | the template's camera, a crosshair page |

**Not in the MVP** (each is its own later step in TASKS.md): placing the base yourself, the delivery truck, recycling streams, the town map and more houses, steel and
brick houses, the saw and cutter, jackhammer recoil, wheelbarrow and truck, buffs (food and drinks),
hidden vaults, split screen and online, profiles and character
customisation, creative mode, the wrecking ball crane, C4, the super sledgehammer and the laser sword.

## 3. Progression (numbers are first guesses, all in one data file)

All numbers live in `scripts/00_balance.lua` so Kees (or a local model) can change them without
touching code.

| Stat | Starts | Per point | Max (lvl 100, all points) | What it does |
|---|---|---|---|---|
| Strength | 10 | +1 | ~110 | Swing power x (1 + strength/20); carry limit = 15 kg + 4 kg x strength (max ~450 kg: a whole wall) |
| Speed | 10 | +1 | ~110 | Walk and run speed x (1 + speed/100); swing rate x (1 + speed/150) |
| Stamina | 10 | +1 | ~110 | Stamina bar = 50 + 5 x stamina; sprint and swings use it; it refills when you rest |

- XP: 1 XP per kg delivered plus 1 XP per 10 bonds broken. Level n needs `50 x n^1.5` XP
  (level 2 after ~50 kg, level 10 after ~1 house, level 100 after ~5-10 hours).
- Levels cap at 100; money never caps.
- **Buffs (P2, optional, D-15):** you are always at a base 100%. Food: +10% strength for a few minutes;
  drinks (coffee, water, never alcohol): +10% stamina. Better food and drinks you unlock give more.
  Nothing runs down if you never eat: there is no hunger.
- **No health** (D-19): hits on friends only knock them over, goofy ragdolls, then they get up.
- **Recycling (after the MVP, D-25):** every piece shows its material, volume and stream when you aim
  at it. The plain container takes everything; sorted streams (Dutch first: plastic, paper, rest,
  wood, metal, glass, stone; later finer, like Japan) pay more and give more XP. Optional, never forced.

| Tool (Synty model) | Price | Power | Notes |
|---|---|---|---|
| Claw hammer (SM_Tool_Hammer_Claw) | owned | 1 | Chips and single planks; the tutorial tool |
| Sledgehammer (SM_Tool_Hammer_Sledge) | $150 | 4 | Holes in wood and brick; the first upgrade, in the first hour |
| Mallet (SM_Tool_Hammer_Mallet) | $60 | 2 | Later: faster swings, weaker |
| Handsaw / circular saw / saber saw | later | cut | Cuts beams and plywood along a line (later step, needs a cut tool in the engine or blast-on-a-line) |
| Concrete breaker / jackhammer | later | 6 | Floors and foundations; recoil you have to hold steady (strength) |
| Angle grinder, concrete saw | later | cut | Steel frames, rebar |
| C4, wrecking ball, super sledgehammer, laser sword ($1,000,000) | later | silly | The end game |

Material prices ($/kg) for the MVP: wood 0.30, brick 0.20, concrete 0.10, steel 1.00, glass 0.05.
A 12 kg plank delivered whole is about $5; the hut is worth about $250-400 in total, so the
sledgehammer comes after about half the hut.

## 4. Controls (the shared demo layout, docs/INPUT.md "Demo controls")

| What | Keyboard / mouse | Controller |
|---|---|---|
| Walk, sprint, jump | WASD, hold Shift, Space | left stick, click left stick, A |
| Swing the tool (main action) | left click | R2 |
| Aim / hold the swing ready | right mouse | L2 |
| Pick up / drop (interact) | E | Y |
| Throw what you carry (second action) | F | X |
| Next / previous tool | Q / Z, or 1-9 | d-pad right / left |
| Shop and stats | E at the base's computer | Y |
| First / third person (later) | V | click right stick |

## 5. How it is built (so anyone can find their way)

| Folder / file | What |
|---|---|
| `scripts/game.lua` | The site, built from `levels/site.level.json` (the editor's Level panel): ground, street, fence, base, ute, container, props; the places are `shared.site` (D-52) |
| `scripts/hut.lua` | The wooden hut as a `breakable.structure` (parts list: walls, beams, roof), sized by the level's `wood_hut` entity, plus the level's `structure_box` entities (D-54) |
| `scripts/tools.lua` | Tools: the one in your hands, the swing, where it lands, what breaks, the sound and chips (`shared.tools`: equip, swing, materialAt; hooks ToolHit, ToolMissed, ToolTired, ToolChanged) |
| `scripts/01_state.lua` | The player's progress (`shared.state`): money, xp, level, stats, owned tools, the tool in hand, stamina now |
| `scripts/economy.lua` | Money, XP, levels, stats; payout for a delivered piece |
| `scripts/intro.lua` | The first morning (G231): the contractor, the contract you sign with your name, the claw handed over, his car driving off, the foreman's call and talk; then foreman.lua's work order (`shared.intro`; hooks IntroStep, IntroDone; KHY_OPTION_INTRO=off skips it) |
| `scripts/foreman.lua` | The tutorial steps (G231 order: a nail recycled in the skip, a look at the shop, then the plank, the sledgehammer, the barrow, the house, the shed) |
| `scripts/00_balance.lua` | Every number from section 3 (`shared.balance`): the tools table, strength and speed bonus, start stats, stamina |
| `scripts/00_assets.lua` | Every Synty Construction model and its part, as `shared.assets` (made by `tools/make_asset_list.py`) |
| `ui/*.rml, *.rcss` | HUD, shop, level-up panel, job done |
| `src/main.cpp` | The modules the game uses |
| `scripts/hud.lua` | The HUD and levelling up (D-50) |
| `scripts/skip.lua` | The skip pays for what lands in it (D-49) |
| `scripts/carry.lua` | Use picks up / puts down, Throw throws, the carry limit (D-48) |
| `scripts/tools_bar.lua` | The tool bar on the number keys (D-47) |
| `src/CarryModule.cpp` | **New C++** (Lua can't reach breakable pieces): `carry.*` Lua table: `aim()` (the loose piece under the crosshair: mass, material, size), `pickUp()`, `drop()`, `throw(speed)`, `inside(boxMin, boxMax)` (pieces in the skip) and `take(piece)` (out of the world, for the payout). It uses only engine headers (`khy/RigidBreakables.h`, `khy/ScriptBreakables.h`, `khy/RigidWorld.h`) |
| `animation/` | The template's body (walk, run, climb, hands on held things); PlayerBody::poseTwoHands calls the engine's shared two-handed tool (khy/TwoHandTool.h: the swing keys, styles and holds; khy/TwoHandBody.h: the body's turns and the hands' targets; khy/PoseCheck.h), D-55; stow on the back (D-43, D-44) |

**Engine requests** (go to the engine thread through the coordinator, not patched here):
- E1: a Lua way to reach a breakable's loose pieces (what `src/CarryModule.cpp` does by hand), so
  other games get carrying too. Until then the game's own module does it.
- E2: `breakable.structure` parts drawn with a Synty model instead of a textured box (the same need
  as bug 218-20), so the hut can be made of the real SM_Bld_House_Wall pieces.
- E3: a cut along a line (saws), later.

## 6. Done when (MVP)

- `./khy game kreative_destruction` starts on the site; the foreman's steps play from first hit to "job done".
- Screenshots on the PC: the site, a hammer hit, carrying a plank, the skip payout, the shop, level up, job done.
  A video of the whole first day (about 15 min, or a 2-minute cut).
- 60+ fps on soucouyant while the hut comes down; 0 warnings; `tools/check_game kreative_destruction` OK.
- Every model it uses copied into `assets/` (`tools/project/gather_assets.py games/kreative_destruction`).
