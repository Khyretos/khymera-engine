# Chaos Buddies

A goofy base-destruction party game for two teams. Crates come down on parachutes; you carry them home to your build pad and spend them at your computer on tools, explosives, vehicles and buddies, then tear the other team's base down before they flatten yours. Every wall is a real breakable structure: slap it, hammer it, blow it up, and the pieces fall where the physics puts them.

```sh
./khy game chaos_buddies          # from the play folder (test switches: "Run it" below)
```

## How it plays

- Two teams, red and blue, each with a walled base: a house, a build pad and a computer behind an outer wall with barbed wire on top and a gate with a door only your team opens.
- Crates parachute onto the field. Carry one home (it slows you down), throw it over a wall, or steal one from the other team's pad.
- At the computer the crates on your pad buy items: a sledgehammer, a handgun, an SMG, a shotgun, impact grenades, C4, a bazooka, a meteor hammer, a morning star, gloves, a crate drone, carts, a pickup truck and a motorbike.
- Buy buddies too (a plain buddy, or a ninja, soldier, cyborg or superpower buddy): from the buddy ring you send them to get crates or items, defend, stay, follow or attack, or take control of one.
- Your bare hands slap: a tap shoves, a charged slap let go on the sweet spot knocks someone out for a moment. Explosions and flying stones hit everyone in reach, your own team too.
- The first base demolished to 90% loses. The match setup changes the win percentage, a time limit, the base material and the crate rate.
- Up to four players on one screen (split screen, or a window each with more screens), with an AI rival or buddies filling the teams.

| Read | For |
|---|---|
| [IDEA.md](IDEA.md) | The idea in one paragraph |
| [docs/SPEC.md](docs/SPEC.md) | The MVP, rules, items, controls, how it is built, open questions |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every decision and why |
| [docs/ASSETS.md](docs/ASSETS.md) | Every model and sound, its pack and where it is used |
| [TASKS.md](TASKS.md) | Small tasks with a check each |
| [data/](data/) | match.json, items.json, crates.json: every number in the game |
| [docs/design/](docs/design/) | The design study 00-09 with Kees's answers |

## Controls

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Move | WASD or the arrow keys | left stick |
| Look | mouse | right stick |
| Jump (vault a low wall, climb a ledge) | Space | A |
| Sprint | Left Shift (hold) | click the left stick |
| Walk | Left Alt (hold) | push the stick part of the way |
| Crouch (while sprinting: slide) | C | B |
| Slap: tap to shove, hold to charge and let go | F | RT (bare hands) |
| Use the item in your hand (hold to charge a swing or throw) | left mouse | RT |
| Set off your C4 (once one is out) | tap the left mouse | tap RT |
| Aim over the shoulder (alt swing with the sledgehammer and chain weapons) | right mouse | LT |
| Pick up or put down a crate, use the computer, open your gate's door, take an item | E | X |
| Throw the crate you carry (hold for further) | left mouse | RT |
| Drop the item in your hand | X | Y |
| Get in or out of a vehicle | E | Y |
| Next or previous item (bare hands, tool, weapon) | R swaps tool and weapon | RB / LB |
| Put your item away or take it out | G | none (LB / RB to bare hands) |
| Buddy ring (orders for your buddies) | 1 | d-pad up |
| Items ring | 2 | none |
| Emote ring | 3 | d-pad left |
| Map | M | d-pad right |
| Ping (tap), ping ring (hold) | Z | d-pad down |
| Camera: first person, close, far | V, mouse wheel for distance | click the right stick |
| Scoreboard (hold) | Tab | View |
| Computer: pick, buy, change page, close | arrow keys, Enter, Q / R, E | d-pad, A, LB / RB, B |
| Join the match as another player | none | press A on another controller |
| Play again (win screen) | Enter | A |

Every action can be changed in Settings > Controls.

## Run it

```sh
./khy game chaos_buddies          # from the play folder
cd build/bin && ./games/chaos_buddies
```

Switches for test runs and filmed proof (each is `KHY_OPTION_<NAME>=value` before the command):

| Switch | What it does |
|---|---|
| `RIVAL=0` | No AI rival |
| `FILL_PAD=5` | Five crates on each pad at the start |
| `LEVEL=name` | Plays `levels/<name>.level.json` instead of the arena |
| `VIEW=first`, `PITCH=-80` | Starts in first person, looking down |
| `PROOF=chase` | The camera follows the rival from behind its shoulder, the way a player sees it (for videos) |
| `PROOF=climb` | You try to climb the red wall, first bare, then from crate steps into the barbed wire, then running and jumping at it from a low slab (no wall climb), then standing in the wire on top (with `RIVAL=0`) |
| `PROOF=slide` | You sprint at the parked rival, slide (crouch while sprinting) and slap it while sliding, then jump out of a second slide and slap in the air (the rival must be on) |
| `PROOF=soak` | A bot plays you against the rival for as long as the run lasts, cycling through every move (crates, sledge, C4, slides, guns, meteor hammer, morning star, the wire); a `soak:` line every 10 s and `soak: STUCK` lines |
| `PROOF=hammer` | You walk up to the outer wall that faces the sun (red or blue) with a sledgehammer and swing every 1.6 s (the aimed two-handed swing; `SWING=overhead` or `both` for the alt fire, `VIEW=first` from the eyes) on one spot: 4 hits crack it, the 5th bursts it at about 10 s (with `RIVAL=0`; film 15 s) |
| `PROOF=stow` | You take a sledgehammer, put it on your back (G), walk with it there and take it out again (TASKS 1.21) |
| `PROOF=knockout` | At 11 s a full slap knocks you out: the body falls as a ragdoll and gets up by itself (with `RIVAL=0`) |
| `PROOF=windup` | The charged slap's wind-up held as at 0.2, 0.5, 0.8 and 1.2 s of charge (the hand drawn further back, the chest turning with it), from the front-left and from above, then a full slap let go (with `RIVAL=0`) |
| `PROOF=bazooka` | You stand 14 m from the red wall with a bazooka and fire both rockets at it (with `RIVAL=0`) |
| `PROOF=fpdown` | First person looking 60 degrees down, standing and then walking: no collar or chest in the way |
| `PROOF=meteor` | A meteor hammer throw at full length (yellow ring, full strength), then a short one (white ring, half) (with `RIVAL=0`) |
| `PROOF=star` | At the red wall with a morning star: a short whirl (weak), then a full one, each let go at the wall (with `RIVAL=0`) |
| `PROOF=c4throw` | You throw a C4 at the foot of the red wall from 6 m and set it off: it sticks on the wall at knee height and bursts it (with `RIVAL=0`). `WALK=1`: then walk through the hole over the rubble (jump onto a heap, crouch under the top): `PASS` or `FAIL` |
| `PROOF=vehicle` | A motorbike for red comes down by parachute beside the red pad; you get on with its Ride button, ride it 6 s and get off (`proof vehicle:` lines; with `RIVAL=0`) |
| `PROOF=carry` | You carry a crate on the open field while the camera goes round you (front, side, back, other side, above), then walk; `crate arms: N mm` lines say how far the arms go into the crate (G155) |
| `PROOF=kneewall` | You walk along the outside of the red wall over a 0.6 m and a 0.45 m wall without pressing jump: the auto vault (with `RIVAL=0`) |
| `PROOF=shot` | With `COOP=2`: player 1 shoots player 2 three times from 6 m (first person, level); the log prints the health left (100, 88, 76, 64) |
| `PROOF=wire` | The camera looks along the red wall top close up, then from the ground 12 m out: the barbed wire coils |
| `PROOF=drone` | You launch a crate drone; the camera follows it fetching crates to the red pad; at 45 s a shot brings it down (with `RIVAL=0`) |
| `PROOF=stones` | C4 on the blue wall with the rival just inside, the camera on the rival: set off at 6.5 s, flying stones knock it out (run it without `RIVAL=0`; film 12 s). `FAR=1`: you and the rival 4.5 m inside, past the blast's reach, so only a stone can knock you out |
| `PROOF=slap` | Slaps on the parked rival: a light one (a shove), one on the sweet spot (stunned), one at nobody (a miss: you stumble). Needs the rival: run it without `RIVAL=0` |
| `PROOF=jump` | You jump on the open field (the jump pose) (with `RIVAL=0`) |
| `RIVAL_DEBUG=1` | The rival logs its path and the wall boxes near it |
| `SIGN_VIEW=1` | The camera holds above the first team's build pad, its pad sign and base sign in sight (G904 proof stills) |

A filmed run: `KHY_MAIN_MENU=0 KHY_OPTION_PROOF=chase KHY_OPTION_FILL_PAD=5 KHY_FIXED_DT=60 KHY_SHOTS=... ./games/chaos_buddies`.

Made from the starter template; how the template's player, camera and scripts work: [games/template/README.md](../template/README.md).
