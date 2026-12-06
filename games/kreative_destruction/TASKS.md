# Kreative Destruction: tasks

How this list works: one line is one step that can be done and checked on its own (small enough for
a local model: it names the file to change and how to check it). `[x]` done, `[ ]` open, `[~]` started.
Each step's check is `tools/check_game kreative_destruction` (OK) plus what it says to look at.
Proof pictures and videos come from the PC. Design: [docs/SPEC.md](docs/SPEC.md);
choices: [docs/DECISIONS.md](docs/DECISIONS.md); models: [docs/ASSETS.md](docs/ASSETS.md).

## 0. Setup (done in the cloud, 2026-11-23)

- [x] Project folder from the template (`tools/new_game kreative_destruction`), in the root build (D-01)
- [x] Title "Kreative Destruction", tagline "Don't forget your helmet", mood clear_day, own input file
- [x] IDEA.md, docs/SPEC.md (MVP, loop, numbers), docs/DECISIONS.md (choices and open questions)
- [x] Every Synty POLYGON_Construction model registered: docs/ASSETS.md + scripts/00_assets.lua, made by tools/make_asset_list.py (D-05)
- [x] Kees answered Q1-Q9 (2026-11-23 14:09): docs/DECISIONS.md "Answered", D-15 to D-25
- [x] POLYGON Office (792) and POLYGON Town (704) registered too: 2,179 models in docs/ASSETS.md and scripts/00_assets.lua, kit files for all three packs (D-24)
- [ ] PC: `assets/kits/POLYGON_Construction.kit.json` measured on the real pack (`./khy kit guess ... --measure`)

## 1. MVP: the foreman's first day (docs/SPEC.md section 2)

- [x] M1 Site (cloud 2026-11-23; look check on the PC): `scripts/game.lua`: ground, the plot with the wire fence, the kerb and street; from the start point the hut plot ahead, the base on the left, the container on the right (D-21); ute, foreman spot and props from `shared.assets`. Look: picture of the site from the start point.
- [x] M2 Hut (cloud 2026-11-23, splinters seen in the cloud test; look check on the PC): `scripts/hut.lua`: a 4 x 3 m wooden hut as `breakable.structure` (plank walls, door and window holes, roof beams and planks). Check: it stands; a `breakable.blast` at a wall corner drops that wall and the roof sags.
- [x] M2b Furniture inside the hut (shed_furniture.lua, 6 Dec: 7 things via rooms.fit, [proven] cloud stand-ins, [theory] Synty models) (POLYGON Office / Town props): breakable or carried, pays by material (D-24).
- [x] M3a Tool in hand (cloud 2026-11-23; the hand on the handle is a PC look check, the cloud has no Synty): `scripts/tools.lua`: the claw hammer held with `player.hold` (grab point from the asset viewer, else `grip` in 00_balance.lua). 1 / 2 or Q / Z pick a tool you own.
- [x] M3b Swing (cloud 2026-11-23): left click (R2) plays `Sword_Attack` (`player.strike`); at the tool's hitAt the head lands where the crosshair points, within reach of the chest, and `breakable.blast` breaks round it (power x strength). Swings cost stamina. Cloud: 5 claw swings = a hole beside the door; a sledge swing ~55 pieces.
- [x] M3c Sounds and chips (cloud 2026-11-23; heard only on the PC): `impact.wood`/`impact.metal`/`impact.stone` from the sound library, `weapon.swing`, `wood_chips`/`sparks`/`stone_chips`, dust on big hits, a small shake for the sledge. Hammers ring off steel (D-41).
- [x] M3d The sledgehammer in two hands (cloud 2026-11-23, Kees's notes): right hand higher on the handle, left at its end, carried slanted up by the right shoulder; a level swing posed in code (`animation/TwoHandSwing.h`): wound up behind the right shoulder, round level at chest height into the target, through to the left, the shoulders and hips turning with it. `player.hold(m, {twoHands = true, support = 0.06})`, `player.swing{seconds, hitAt}`. D-43. Look check of the swing on the PC (the cloud renders too slowly to see it move).
- [x] M3e Stow (cloud 2026-11-23): `player.stow(true)` puts the held tool across the back (head over the right shoulder), the hands free; a swing or picking a tool takes it back. M4's pick-up calls it. D-44.
- [x] M3g Aimed sledge swing (Kees 15:58, D-46): the face meets the crosshair's point facing into the surface, the hips lead, the arms stay on the handle, the blow from a 180 cm / 90 kg person. Cloud frames done (cloud-repro/sledge-aimed-swing-*); PC slow-motion video and Kees's look check.
- [x] M3h Tool bar (Kees 16:42, D-47): nine slots on the number keys at the bottom of the screen, 1 claw hammer, 2 sledgehammer, bought tools fill the next free slot, the held one lit. `scripts/tools_bar.lua`.
- [x] M3j Sledge swing from the top hand's side, grips as editor data (interactions.json), pose check (D-51, Kees 18:46/18:49).
- [x] M3k Low blows (knee to waist height): the body bends at the hips and knees so the hands reach (D-53). Waist-height scenario: pose check 120 -> 0 frames with a fault in the 7-scenario run. Knee height (target 0.54 m): 0 frames with a fault too (scenario 8).
- [ ] M3i Selection wheel for the pad (Kees 16:42): hold a button, pick a tool on a wheel; the engine has the wheel's maths (`khy::RadialMenu`, khy/Orders.h), the drawn wheel is new. After the MVP unless Kees asks sooner.
- [ ] M3f The claw hammer's swing: still the mannequin's `Sword_Attack` (one hand, D-40); a hammer clip (Mesh2Motion or Mixamo) or a posed one like the sledge's.
- [x] M4a (cloud 2026-11-23) C++ `src/CarryModule.cpp`: `carry.aim()` returns the loose piece under the crosshair `{mass, material, size}` or nil. Unit test in the game's test file.
- [x] M4b (cloud 2026-11-23: a 2.5 kg plank picked up, held 0.84 m ahead at chest height, dropped, taken) `carry.pickUp()` / `carry.drop()` / `carry.throw(speed)`: the piece follows the hands (a held body pulled to a point in front of the chest), heavier than the carry limit says "Too heavy (needs strength N)".
- [x] M4c Carrying slows you by load / limit (`scripts/carry_load.lua`, `B.carryLoad` in 00_balance.lua: free under 25% of the limit, x0.55 at the limit, eased over 0.3 s; it also owns the wheelbarrow's slow and the speed stat, so letting go of the barrow no longer drops the stat bonus). [proven, headless run: 11 kg x1.00, 33 kg x0.79, 55 kg x0.55; walking with a real piece still a PC look]. The shoulder: the carry grips' "Top / back" (key 3).
- [x] M5 (cloud 2026-11-23: a 15 kg plank carried over and thrown in paid $7.33, "+$7.33 wood 15 kg" floated up; coin sound is `ui.activate` until the library has a coin) Skip: `carry.inside(min, max)` finds pieces in the skip; `scripts/skip.lua` pays them (D-08), `carry.take(piece)` removes them, "+$5 wood 12 kg x1.4" floats up, a coin sound.
- [x] M6a (cloud 2026-11-23, D-50) HUD (`scripts/hud.lua`): money, level, XP bar, carry weight, stamina.
- [x] M6b (cloud 2026-11-23: 210 XP = level 3, 6 points; L opens the panel, 1/2/3 spend; D-50) Level up: XP from `00_balance.lua`; a panel to put 3 points into strength, speed, stamina; the stats change swing power, carry limit, walk speed.
- [x] M7 (cloud 2026-11-25, D-55; the mouse-click test is still to write) Shop at the base's computer (`scripts/shop.lua`, the level's `shop_computer`): buy the sledgehammer ($150); later tools greyed with "coming later".
- [x] M8 Foreman (`scripts/foreman.lua`): the five tutorial steps (SPEC M8) as lines over his head, each waiting for its event. (M30: a card under the top of the screen, early steps count, step in shared.state.tutorial for M10. [proven, cloud] all five steps and the card going after "Job done", m30-test/zz_foreman.lua; the Synty foreman with UAL's idle is [theory]: the cloud has no Synty characters, a yellow post stood in.)
- [x] M9 Job done: 90% of the hut's mass delivered or dust -> summary page. (M29, scripts/job.lua, B.jobDoneAt: measured by volume, standing + loose pieces that still pay; summary = pay, XP, best piece, "Next job: coming soon". [proven, cloud] page seen with a test threshold, m29-test/00_zz_job.lua; PC look at a real 90% still to do.)
- [x] M10 (found built: scripts/save.lua + 01_state.lua, a `saves` slot, Play > "New game" clears it) Save with `store`: money, level, stats, tools, tutorial step; "New game" in the pause menu resets it.
- [x] M11 (found built: V is the engine's player.view toggle, B3; the crosshair setting is B4) First person: V toggles; a dot crosshair with a size setting (0 = off); the tutorial starts in third person (D-20).
- [ ] MVP proof on the PC: pictures of every step, a video of the whole day, fps while the hut comes down (60+).

## Kees's play notes

Kees 16:46: his feedback while the game is built is notes, filed here or in docs/DECISIONS.md and fitted in where it is logical; only what is really important moves up. Notes so far: 14:59 site looks (D-45), 15:11/15:12 two hands and stow (D-43, D-44), 15:58 aimed swing (D-46), 16:42 tool bar and wheel (D-47, M3i). 18:46/18:49 sledge swing from the top hand's side, grips as data, pose check (D-51, M3j). Open question with the coordinator: Kees's "right-handed swings left to right" (18:49) vs "right hand above swings right to left" (18:46); built: the wind-up on the top hand's side.

### Kees 2026-11-24 20:05 / 20:07 (top bugs, "janky")
- [x] B1 ([proven, cloud] the "E Pick up 0.2 kg wood" prompt seen in the M27 soak frames; M28: no prompt for pieces that pay $0.00) Picking up wood didn't work for Kees. There was no prompt, so he couldn't know the key: show "E  Pick up (2.5 kg wood)" over the piece you look at, or "Too heavy" in red. Pieces you can't step on or push are the engine thread's debris collision fix.
- [x] B2 Sledge animations bad: D-51 (top-hand side, grips on the handle, pose check plus the engine's motion verifier on every frame of the swing).
- [x] B3 First person shows your own body when you look down (full-body first person: the camera at the eyes on a gimbal), provable by a toggle. One shared camera for both games: khy/FirstPersonBody from the Chaos Buddies thread, ported here as in games/template (proof: KHY_OPTION_VIEW=first KHY_OPTION_PITCH=-60).
- [x] B4 Crosshair settings in the menu: width in pixels, cross or dot (the engine's, Settings > Controls > CROSSHAIR; hud.lua turns it on).
- [x] B5 Crouch is a toggle: press once (the crouch binding is a Toggle trigger whose pressed fired every other press; each change of its held state now counts).
- [x] B6 The hammer hits the point the crosshair ray hits first (D-46): too far is an empty swing; a wall gets the side swing.
- [ ] B7 (sledge done: 7 scenarios, m5-test/zz_swing_scenarios.lua, verifier + pose check + a frame-by-frame look) Every procedural animation gets 5-10 test scenarios (chest, head and knee height, close and far, left hand on top, walking into the swing, a person as the target), each run through the motion verifier.
- [x] B9 The held tool never goes into walls (the carried sledge's head sat 4 cm in a wall the body stood 0.5 m from): a ray along the carried handle; a wall in the way lifts the handle upright, leaning away from the wall (D-52). Test m5-test/zz_b9_wall.lua. Left: the ground, and one-handed tools.
- [x] B11 (hands 0.46 m ahead of the feet at the hit now, was 0.38; D-52) The sledge stance stood close: about 0.5 m from the wall at a chest-to-head-height hit (the head comes down beside the body, the hands 0.38 m ahead of the feet); in first person the wall fills the view. Look at a longer reach at the hit (arms more out, the stance further back) with Kees's look.
- [x] B12 (fixed, D-53: the carry grip 8 cm further forward; 0 faults in the run) The 7-scenario swing test run in one go: scenario 3 (walks up 1.3 m) has about 20 frames with the top arm 12 degrees behind its limit and the hand 4 cm off while walking with the carry; run alone, or after scenario 2 only, it has none. Something scenario 1 leaves (most likely the rubble of its hit on the walk-up path) is the cause; walking over rubble with the sledge carried needs a look.
- [ ] B13 First-person body (engine task 229b, rubble-v4 bundle 5f2100c37): once the base has it, drop the tuneFirstPerson lines in src/main.cpp (foldNeck, forward 0.10, lookDownForward 0.12): the engine defaults are the fix, and 0.12 would now mean a different lean (eased in past -54 degrees). Then look at -60/-70/-80 frames.
- [x] B14 (D-55) Fire = horizontal swing, alt fire = overhead (Kees 05:44); the overhead for the concrete slab on the ground (06:05).
- [x] B15 (D-55) Hold poses for standing, walking and running (Kees 05:44 pictures); running 84 -> 0 frames with an arm fault (steadyChest).
- [x] B16 (D-55) The sledge well above the claw hammer (Kees 05:52): radius 0.9, push 22, smash 4; before/after frame cloud-repro/m12.
- [x] B17 (D-55; cloud m12-test/zz_slab.lua: 3 overhead hits broke 23 concrete pieces, a 2.1 kg one carried to the skip paid $0.21) The concrete slab under the hut, breakable, pays at the skip (Kees 06:05): the level's `concrete_slab`.
- [x] B20 (2026-11-25) The slab broke into small pieces (23 from 3 hits, longest 0.25 m). Now chunks: breakable.structure takes `smallest` / `growth` (engine, docs/BREAKABLES.md) and the level's concrete_slab props set them (0.12 m at the hit, +0.6 m per m away). Cloud m12-test/zz_slab.lua: 3 overhead hits give 5 pieces, the longest 0.52 m, 9 kg; a 6 kg chunk carried and thrown in the skip paid $0.73 [proven, log; frame cloud-repro/b20/carried-chunk.png]. A look on the PC still wanted.
- [x] B18 (D-55) One shared two-handed set in the engine (khy/TwoHandTool.h, TwoHandBody.h, PoseCheck.h) for Chaos Buddies too.
- [x] B19 (M20: the reach guard never pulls the tool back toward the body; M21: the overhead wind-up top 6 cm further forward, clear of the face; overhead scenarios 9-11 bad pose frames 35 -> 24 -> 2, twitch frames 77 -> 47) Overhead at a wall (chest, waist): the left upper arm 4-8 degrees behind on the way back (the pose check, 19-23 of 230 frames); the side swing's hold before it (left upper arm behind).
- [x] B21 (fixed 2026-11-25) The 11 swing scenarios in one run were far worse than each alone. (a) The side swing's bow limit (15 degrees) left waist and knee out of reach; back to 45. (b) player.teleport now resets the body even to the same spot (noteTeleport, engine-walk's find). (c) Root cause of the overhead order-dependence: scenario 3's walk-up turned the engine's stair gait on near the slab edge; it stayed at weight 1 standing still, and CharacterIk::reset() never cleared it, so after the next teleport the hips dropped 0.45 m and the swing was made kneeling. reset() now clears the stair gait. All 11 in one run: pose-check bad frames 1/1/1/13/26/3/1/0/5/12/16 (were 1/1/1/19/21/12/10/14/63/23/43); scenario 9 stands (frame looked at). The verifier still flags twitches in every scenario (B23). Why the stair gait engages on a flat walk near a slab edge is with the engine-walk thread [theory: debris chunks read as risers].
- [x] B23 (fixed 2026-11-26) The motion verifier failed every swing scenario on hand acceleration at the swing's start (320 m/s^2; CB saw 452-527). Cause (KHY_SWING_LOG yaw): walking up to the stance turned the body 48 degrees in 4 frames, and the stance turn ran at a constant 240 deg/s that started and stopped in one frame, flinging the held hands round. The turn now eases (240 deg/s, 2400 deg/s^2, PlayerModule m_stanceTurn); the shared holdWalk is 4 cm higher so the left arm is not at full reach while walking. All 11: side swings 0 bad pose frames and 0 hard breaks (were 1-4 / 1-6), twitch frames about half; overheads unchanged. Left: the first step's foot/calf twitch (engine walk) and the arm at the hit.
- [ ] B25 (low priority, Kees 2026-11-25 23:39, OK'd the shoulder hold "for now"): the held sledge should sway a little with the weight shift from leg to leg, standing, walking and running ("natural for one to shift weights from one leg to the other making the user at least move the item").
- [x] B26 (M20: walk hold grip in like the standing one, hold pace on a damped spring; cloud holds test arm twitches walk 13 -> 2 frames, run 2 -> 0) Sledge held while walking/running: the motion verifier's arm twitches (PC b55: walk 27/150, run 16/140 frames). The calf/foot twitches are the same with no tool (locomotion, walk thread).
- Note (engine/rubble thread 2026-11-25): if KD ever gets split screen, the first-person head fold shows headless in the other view; after setPoseModifier(drawn, ...) call `models->setModifierViews(drawn, 1u << ownerView)` (engine-split-head bundle, on b51). Nothing needed for one view.
- [ ] B22 Held tools take the Inspector's grips: call applyInteractionGrip() (khy/Equipment.h, grip-editor bundle, queued for b41) when equip() builds the held item, once the base has it.
- [ ] B10 A swing's first frame after a walk: both feet are up for one frame as the walk starts (the motion verifier, every scenario that walks); look at the locomotion start with the engine thread.
- [x] B8 Everything in this game buildable and editable in the editor (Kees's rule). The site (ground, props, fence, the spots the scripts use, the start) is levels/site.level.json, opened in the editor's Level panel; game.lua builds from it (D-52). The hut's sizes (width, depth, height, door, windows, roof, ridge beam, lamp) are its `wood_hut` entity's props, and more breakable boxes are `structure_box` entities (D-54). Props draw as their models' outlines with the editor thread's level-models bundle. Not yet: turning the hut (breakable.structure parts have no rotation), and the hut's slab is its own box to resize with it.

## 2. After the MVP (phases from docs/ASSETS.md; each is planned with Kees first)

- P2: mallet, crowbar, food and drink boosts (D-15), place the base yourself, delivery truck for orders, wheelbarrow as a cart, big skip, first person, house walls from the Synty models (needs E2), more houses on one street.
- P3: recycling streams, Dutch first (D-25); saws and the grinder (needs a cut, E3), the trailer to move the base, the skip truck and the tip.
- P4: concrete and brick houses with steel frames, breakers and the jackhammer with recoil, vaults with cash, the mini loader.
- P5: big machines, the wrecking ball crane, C4.
- P6: profiles, character looks (Synty builders), split screen, online, creative mode, the town map, level 100, the super sledgehammer and the $1M laser sword.

## Engine requests (sent to the engine thread through the coordinator)

- E1: Lua access to a breakable's loose pieces (aim, carry, take). The game's CarryModule does it until then.
- E2: breakables drawn as a model (the Synty house walls), the same as bug 218-20.
- E3: cut along a line (saws, grinder).
- E4: which material a breakable's piece is, from a ray hit (`physics.raycast` gives 0 for breakable pieces). tools.lua looks it up from where the part stood until then (D-41).

## Hand-off 2026-11-26 (stop until Saturday)
- In b69b: M35 (overhead bow/knee drop, no calves in walls), M36+M37 (overhead wind-up hands at (0.05, 1.80, 0.30): overhead hard-break frames 0, scenario 9 passes, 10/11 down to 3/4 bad frames).
- Open twitches: scenario 11 left elbow 3 frames at the ground strike (BodyShape swivelRate 20 deg/frame; an eased swivel, swivelAccel, halved it but added pose flags in 4 scenarios: reverted). Side swings: lowerarm_r ~60 m/s^2 over at 0.30 s; scenario 6 upper arms at 0.07 s. First-step calf/foot twitches belong to the engine thread.
- Kees fixes finger clipping himself in the editor (interactions.json fingerRoom): don't code it.
- Test: m5-test/zz_swing_scenarios.lua (shared.zzOnly = n or {a,b}); KHY_SWING_LOG=1 logs swing, drawn wrists + elbows, socket drift.
