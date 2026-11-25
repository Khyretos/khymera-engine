# Chaos Buddies: tasks

Main task list: 225 in /mnt/project-files/TASKS.md. Each task here is small, says which file it touches and how to check it,
so Kees, Claude or a local model can pick one up. Spec: docs/SPEC.md. Decisions: docs/DECISIONS.md.

Status: [x] done, [ ] open, [~] in progress, (Kees) needs his answer or look-OK.

## M0 Project setup
- [x] 0.1 Project folder from the template (`tools/new_game chaos_buddies`).
- [x] 0.2 Design docs 00-09 in `docs/design/`; spec `docs/SPEC.md`; decisions `docs/DECISIONS.md`; assets `docs/ASSETS.md`.
- [x] 0.3 Data files `data/match.json`, `data/items.json`, `data/crates.json`.
- [x] 0.4 Kees answered Q1-Q7 (2026-11-23 13:46), see SPEC.md section 8.
- [x] 0.5 Engine request `breakable.standing(id)`: done by the engine thread 2026-11-23 (in its next bundle); rules.lua uses it when present.

## M1 MVP (grey-box slice)
- [ ] 1.1 `src/ChaosData`: `cb.data("items")` returns data/items.json as a Lua table. Check: `print(cb.data("items").c4.cost)` prints 2.
- [ ] 1.2 `scripts/arena.lua`: field, two bases (steel + brick from match.json), pads, computers, spawns. Check: picture of both bases.
- [ ] 1.3 `scripts/rules.lua`: demolition meter (stand-in probes, D6), win at win_demolish_pct, restart. Check: blow a base down with a debug key, win screen shows.
- [ ] 1.4 `scripts/crates.lua`: parachute drops per crates.json preset, pick up, carry slow, drop, throw, pad count. Check: video of a crate carried to the pad, count goes up.
- [ ] 1.5 `scripts/items.lua` (menu RmlUi inline): the computer menu, crates consumed, item on the pad, pick it up. Check: picture of the menu with a grey unaffordable card.
- [ ] 1.6 Items: sledgehammer, pistol, grenade, C4 with numbers from items.json. Check: video of each against a wall.
- [ ] 1.7 `scripts/slap.lua`: tap shove and charged slap; a carrier drops the crate. Check: video.
- [ ] 1.8 Spawn protection (10 s, ends on attack) + HUD countdown. Check: picture.
- [ ] 1.9 Camera close / mid / far (engine `camera.zoom`, mouse wheel, D18), aim zoom (right mouse), `player.speedScale` (done). Check: three pictures.
- [ ] 1.10 HUD (`scripts/hud.lua`, RmlUi inline): crates carried, item, both gauges, timer. Check: picture.
- [ ] 1.11 Rival AI (`scripts/rival.lua`, D22): fetches crates (also from your pad), saves for C4, plants it on a red column, slaps you when you carry. Written, needs a test run.
- [x] 1.11b 2-player split screen (`src/Versus.*`, `scripts/_people.lua`, D24): a second controller presses A to join as blue, the rival steps aside, HUD and computer menu per half. `KKE_OPTION_COOP=2` brings player 2 in at the start. Cloud picture done; real two-pad test on the PC.
- [ ] 1.12 MVP proof: a full match to a demolition win, video with the fps counter, 60+ fps on soucouyant. (Kees) look-OK.

## Kees's play notes 2026-11-23 (D26-D33)
- [x] 1.13 Crate locked level in both hands (D26).
- [x] 1.14 Pad stack 2 x 2, layer on layer (D27).
- [x] 1.15 Order turns crates yellow, break them for the item (D28); the rival does it too.
- [x] 1.16 Pad and computer outside the base (D29).
- [x] 1.17 House inside the outer wall, meter 95/5 (D30).
- [x] 1.18 Stow on carry, G / LB (D31).
- [x] 1.19 Upright crates with SM_Prop_Crate_01, parachute on top (D32).
- [x] 1.20 Tuning from the PC match (D33). Check on the PC: a C4 on the house, carry speed.
- [x] 1.23 Kees 16:18 + PC batch 26: base layout from Kees's drawing (wall round house, pad, computer; steel gate with a person door, D35); pack-qualified model names and the carried crate at belly/chest height (D36); rival steals at most every 25 s, pad snap zone, walls as nav obstacles, proof switches (D37).
- [x] 1.25 Kees 16:42 + 16:45, PC batch 26: two slots + HUD, per-item hold_turn, pickups rest on the surface and glow, C4 stuck by hand or thrown and sticking, Q sets them off, rival throws, C4 1 crate / max 5, impact grenade (D38-D41). Person door widened to 1.6 m (the rival stuck in it on the PC).
- [x] 1.26 The gate's person door opens and closes (E at the door, your team only). A closed door keeps enemies out: to reach a house they need an open door or a hole blown in the outer wall. The rival opens its own door, closes it behind it, and breaches yours with C4 when it is shut (Kees 16:45, D42). Also PC batch 26 fixes: rival nav walls (queued, down to the ground, door not baked in), thrown C4 aimed at the crosshair, C4 logs.
- [x] 1.31 PC batch 27: C4 aim and flight also test the house / wall part boxes; C4 carried at the side so it shows (D43).
- [ ] 1.30 Call the engine's CharacterIk::holdSteady(side, kg) next to the held hand in animation/PlayerBody.cpp (C4, sledgehammer, crates), once the engine bundle with it is in a base.
- [ ] 1.27 Tune each item's hold_turn from PC pictures (sledgehammer upright, C4 flat and face up, or turned 90 degrees to the side).
- [x] 1.28 A stuck C4 drops when the wall piece it is on is gone (riding the piece needs a part-follow call from the engine, noted in 1.29); a green "it sticks here" ghost while aiming within reach.
- [ ] 1.29 Engine asks: an outline for the item you can take (now a pulsing tint); the held arm kept steady (held-arm rule, engine thread); C4 blasts as active-ragdoll launches once the engine has them (now a knockback push and the crate dropped).
- [ ] 1.32 Editor-first (Kees 2026-11-24): the whole game made and editable in the editor. The bases, walls, house, pad, computer, doors, spawns and drop zones become a level file made in the Level panel (plus prefabs), and the scripts read the placed markers instead of building geometry in code. Every step the editor can't do goes to the editor thread as a bug. Progress: bases, walls, house, pad, computer, doors and spawns are level shapes (A, mvp9); crate drop zones are "drop ..." shapes (B, 2026-11-24, made by mouse; cap by kind: a team word in the name makes a side zone). A level change shows in the game after Scripts (Lua) > Reload all [proven by mouse test]. Left: crate rates and item prices still in data/*.json (editable in the Code view, not yet a panel).
- [ ] 1.36 TOP BUG (Kees 2026-11-24 20:05, "janky"): broken wall pieces can't be stepped on or over and don't react; use the engine's debris collision fix (engine thread) as soon as it is in a base, and prove on the PC that you can walk on and kick the pieces.
- [x] 1.37 First person (Kees 2026-11-24): the full-body kind, as in third-person games: camera at the eyes on a gimbal, and looking down shows your own body (not arms only). One shared engine/template piece with Kreative Destruction, not a copy; proof picture looking down. Done 2026-11-24: kke/FirstPersonBody (engine), used in games/template and here; player.view("first", pitch); KKE_OPTION_VIEW=first KKE_OPTION_PITCH=-80 for the picture (shots/11). Needs Kees's look OK.
- [x] 1.38 Crosshair setting (Kees 2026-11-24): width in pixels and cross or dot, in the Settings menu; shared with Kreative Destruction. Done 2026-11-24: Settings > Controls > CROSSHAIR, Lua ui.crosshair(true).
- [ ] 1.39 Strikes aim at the crosshair (Kees 2026-11-24): a ray from the crosshair finds the first thing in reach; the procedural swing hits that point (from the side for a wall or a person); nothing in reach = an empty swing. The swing code and its test scenarios (5 to 10, smooth and on target) live in engine/src/animation/procedural/ (engine thread); the game only calls it.
- [x] 1.40 Crouch is a toggle: press once to crouch, once to stand (Kees 2026-11-24, both games; shared with Kreative Destruction). Done 2026-11-24: the binding is a Toggle trigger whose "pressed" fired on every other press; each change of its held state now counts.
- [ ] 1.41 One camera system for first and third person, the same in Chaos Buddies and Kreative Destruction (Kees 2026-11-24): built once in games/template or the engine, both games use it (with 1.37, 1.38).
- [ ] 1.42 Motion proof with the engine motion verifier (bundle bug218-34-verifier-on-91f6a173, kke/MotionVerifier.h): copy verifyMotion/motionReport/verifyFrame and setMotionCheck from games/template/animation/PlayerBody.cpp, add grips for the slap and weapons, and run ./kke verify chaos_buddies once the bundle is in a base.
- [x] 1.43 TOP BUG (Kees 2026-11-24 21:02): in the MVP9 video the runner went backwards. It was the AI rival: UAL's mannequin faces -Z in its file and rival.lua drew it at its heading without models.front, so it ran, slapped and opened doors back first. Fixed (drawn at heading + models.front). Filmed proof runs now use KKE_OPTION_PROOF=chase (scripts/zz_proof.lua): the camera behind the rival's shoulder, the way a player sees it. [theory] until the PC re-films it.
- [ ] 1.44 Walls can't be mantled, plus barbed wire (Kees 2026-11-24 21:36, D45). Outer walls go to 4.5 m in the Level panel. Wire coils sit on every outer wall top: 2 damage a touch, and you lose your grip. Health is 100, and at 0 you start at your base. [theory] until the PC films a climb into the wire. Slaps and blasts now do the design/05 damage to people (2026-11-25 PC note: no red edge on a knockout slap): a slap 2 to 8 by charge (double in the air), a blast its item's "person" number, less toward its edge, never to the blaster's own team; flying stones still take nothing. Cloud frames (PROOF=knockout, now a real sweet-spot slap) checked: health 100 to 92, the red edge round the screen, then the fall. Shots don't hurt people yet.
- [ ] 1.45 TOP (Kees 2026-11-24 22:03/22:05, design/05 "Flying wall stones"): cracked wall stones fly out from the blast, collide with each other, and become solid when at rest. A fast stone knocks a person out like a full slap, with no health loss. Waits on the engine (rubble solid: bug218-34 f4f6f73a; outward throw and the fast-debris-hit hook: engine thread). Then: a knockout state on the player (ragdoll + get-up, design/05 slaps), wire it to the hook, and film it.
- [ ] 1.46 The rival rounds wall ends and its house corner instead of scraping along them (Kees 22:03, PC MVP11 FAIL 1): nav radius 0.4 -> 0.55; nav walls get a 0.45 m margin (engine obstacles cut only the box itself, so paths ran 5 cm off the walls); corners are taken exactly, no early cut. The chase camera also keeps out of cracked wall parts (PC FAIL 2). [theory] until the PC films the first 10 s.
- [ ] 1.47 Wall breaking feel (Kees 2026-11-24 22:47, design/05 "How a wall breaks"): the sledgehammer cracks a wall part over about 5 hits and the last hit bursts the pieces outward; C4 has an explosion effect and throws pieces everywhere. Proof films show the real swings and the C4 throw, never a scripted blast. Needs 1.45 (engine outward throw) and the sledgehammer in CB.
- [ ] 1.48 Knockout (Kees 2026-11-24 22:05, design/05): a full charged slap knocks a person out as a ragdoll (engine ragdoll.*), they drop what they carry, take no input, the camera watches from the side, and they get up by themselves: about a second on the ground (Kees 2026-11-25, ragdoll/knockout.ragdoll.json), back in control 1.6 s after the hit, with 1.5 s of get-up protection. No health lost. scripts/knockout.lua, data/match.json "knockout". Flying stones use the same knockOut through the engine's "BreakableHit"(pos, velocity, h) hook (pieces of 4+ m/s and 15+ J hitting a physics character), and the rival is stunned by a piece from breakable.flying(stone_mps) within 0.8 m of its middle; both wired, waiting on the engine's rubble bundle (1.45). Cloud frames checked; [theory] until the PC films it. The get-up looks like it floats a moment (engine rise).
- [ ] 1.49 Sledgehammer: hits 1-4 on a wall part puff dust and stone chips, crack the wall a little further (a small blast that throws nothing) and grow a crack decal, the 5th bursts it along the swing (items.json hits_to_break, burst_*). Cloud frames: the part cracks into big stones, but they mostly stay in place: the outward throw is 1.45 (engine). The swing is still a punch clip (KD has the better hammer swing). Cloud frames show no hammer in the hands: the model isn't installed in the cloud and items.lua has no stand-in for a held item (nothing shows without the pack; check on the PC film).
- [ ] 1.50 Jump pose: in the air the arms come down to about 40 degrees from straight down instead of the clip's near T (PlayerBody::lowerJumpArms). Cloud frames checked. games/template has the same clips (tell the template owner).
- [ ] 1.51 PC MVP12 notes: red screen edge when hurt (fades in 0.6 s, cloud frames checked); the chase camera follows through a breach hole instead of cutting through the cracked stones (rayParts reports "inside"). [theory] until the PC films 170 s again.
- [ ] 1.52 When CB gets KD's two-handed sledgehammer swing: also take KD's first-person aim hold (the rig keeps yaw/pitch on the aimed point during the swing, max 240 deg/s, and the body turns back to the view slowly afterwards), or the hit lands 60-70 degrees off the crosshair (KD PlayerModule, next KD bundle).
- [ ] 1.53 Proof PROOF=stones: you stick a C4 on the blue wall by hand, walk off, set it off (Q); the rival stands parked just inside (shared.cb.rivalPark, proofs only); camera high inside. Cloud frames: blast and cracks with the rival right behind the wall; the knock-out needs the engine's flying stones (rubble bundle).
- [ ] 1.33 Slap rules (Kees voice notes 2026-11-24): a slap always beats a gun. A release on the sweet spot ragdolls the target and makes them drop what they hold (stealable, crates too). A miss pushes you sideways and slows you 0.5 s. A slap is a full action; the push follows the swing direction. Slide slap and slide-jump slap; an air slap does double damage and ragdolls. BUILT 2026-11-25 (slap.lua, D46): sweet spot = 78-100% of the charge, until 0.25 s past full (green band on the charge bar, the fill turns green); it knocks a person out and stuns the rival. An air slap: double damage and a knock-out. A miss: slowed for 0.5 s and a stumble to the side (player 2 only slowed). A slapped person can't fire for 0.6 s. Cloud frames (PROOF=slap) checked: shove, sweet-spot stun ("Ow!"), miss stumble. Not built: slide slaps (there is no slide yet); the push following the swing direction waits on KD's swing. [theory] until the PC films it.
- [ ] 1.34 Bazooka from the BattleRoyale pack (Kees voice notes 2026-11-24). BUILT 2026-11-25 (items.lua use.bazooka, items.json "bazooka"): 3 crates, key 5 at the computer (pad Back), weapon slot, 2 rockets. A rocket flies to the crosshair at 28 m/s, nearly straight, with a dust trail and back blast, and goes off where it first hits (wall burst along its flight, bodies thrown, 5 health). Cloud frames (PROOF=bazooka) checked: both rockets hit the red outer wall 13 m away, the wall shows a hole with sky through it and pieces at its foot. The rocket in flight is hard to see without the Synty model in the cloud. [theory] until the PC films it.
- [ ] 1.35 Meteor hammer and/or morning star (Kees voice notes 2026-11-24). Meteor hammer: a circle shows the sweet spot; a throw on target hits full strength, else half. Morning star: helicopter swing overhead, angled in front, full-extent swing. The chain is aimed.
- [ ] 1.24 Gate leaves slide open (for vehicles) and can be broken: with the vehicle milestone.
- [ ] 1.21 Two-handed sledgehammer grip and horizontal swing, item on the back when stowed: from the shared template once Kees OKs Kreative Destruction's look (its M3: `player.hold{twoHands, support}`, `player.swing`, `player.stow` / `player.stowed`). Then items.lua uses those names instead of hiding the item.
- [ ] 1.22 Allies at the computer (Kees mentioned "an ally"): design/03 recruits, after the MVP.

## Right after the MVP
- [ ] 2.0 Crate drone (Spy_Kit SK_Prop_Drone_01): built at the computer, flies one crate at a time to the pad, very fragile (D13).

## Later (design/07 milestones, each after Kees's OK on the one before)
- [ ] M0.5 Player ragdoll (engine 196 leftover)
- [ ] M2 Damage table with 12 items, crate tiers, wagon, get-up grace
- [ ] M3 Generated small maps
- [ ] M4 Buddies and body switching
- [ ] M5 Online and four teams
- [ ] M6 Medium maps, vehicles
- [ ] M7 Large maps, polish
