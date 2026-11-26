# Lessons: how Kees wants games to feel and look

Every fix Kees asked for, and every rule he gave for how games should look,
feel and be made, is one small file here. Each says **what** was wrong,
**why** it matters for a game, **how** it was fixed, what it is **for**, the
**settings** that worked (names, defaults, ranges), and where the **proof**
is (videos and pictures on the showcase page). Read the matching lesson
before you change how something looks or moves: these are the settings we
already struggled with.

This is not [lessons-learned.md](../lessons-learned.md), which records the
local Coder model's mistakes.

## Find a lesson

```sh
python3 tools/lessons/lessons.py find cloth weight       # search, best first
python3 tools/lessons/lessons.py find --task 122b        # every lesson of a task
python3 tools/lessons/lessons.py find --area lighting    # one area
python3 tools/lessons/lessons.py find --kind direction   # only Kees's standing rules
python3 tools/lessons/lessons.py show feel/no-clipping   # one lesson in full
python3 tools/lessons/lessons.py find mist --json        # the same as data (for tools and models)
```

Start with the `feel/` area: it holds the rules that apply to every game.

## Add a lesson (every task, before hand-off)

1. `python3 tools/lessons/lessons.py new <area> <slug> --task <ID> --title "..."`
   writes a template with every field.
2. Fill in every TODO. Plain words, short sentences. Name the settings with
   their default and range. Point `proof` at the task's showcase folder
   (`showcase/<area>/task<ID>/`, beside the checkout on soucouyant).
3. `python3 tools/lessons/lessons.py index` rewrites `index.json` and the
   table below. `python3 tools/lessons/lessons.py check` must say OK (CI runs it).
4. When a later round changes the fix, edit the same lesson (status, numbers,
   settings) instead of adding a second one.

## The format

A lesson is `docs/lessons/<area>/<slug>.md`: a front matter block between
`---` lines, then a Markdown body with the details, numbers and the test.

| Field | Needed | What it holds |
|---|---|---|
| `id` | yes | `<area>/<slug>`, the same as the file's place |
| `title` | yes | one line, under 90 characters |
| `area` | yes | the folder (list below) |
| `kind` | yes | `direction` (a standing rule from Kees), `fix` (something found wrong and fixed), `technique` (how to build something), `method` (how to find or prove a cause) |
| `status` | yes | `standing` (a rule), `merged`, `queued` (handed off, waiting for the PC), `open` (not fixed yet) |
| `date` | yes | `YYYY-MM-DD` of the lesson |
| `tasks` | yes | task IDs from the task list (`122b`, `PF3`, `F34`); `rule` for a rule with no task, `earlier` for older work whose number was not recorded |
| `what` | yes | what was wrong or what the rule says (under 400 characters) |
| `why` | yes | why it matters for a game |
| `how` | yes | how it was fixed or done |
| `purpose` | for `direction` and `fix` | what it is for when making a game |
| `kees` | for `direction` (or `source`) | his words, as said |
| `source` | no | where and when it came from |
| `settings` | no | a list of `name`, `default`, `range`, `does` |
| `proof` | no | showcase paths (videos, pictures, sounds) |
| `sources` | no | papers, talks and repos the fix learned from |
| `tags` | no | words people would search for |
| `related` | no | ids of other lessons |

The front matter is a strict subset of YAML: `key: value`, `key: [a, b]`,
and the `settings:` block. A value with `: ` in it, or starting with a
symbol, goes in double quotes. `lessons.py check` fails on a missing `why`
or `how`, an unknown area or kind, a broken `related` id or link, an out of
date index, and anything that must never be in the docs (IP addresses,
ports, secrets, private machine names, cloud-session paths).

`index.json` is generated (never edit it): every lesson without its body,
plus `by_task` and the area counts. `lessons.py sqlite lessons.db` writes
the same as SQLite with a full-text table. A later MCP server will serve
these to smaller models: [MCP_PLAN.md](MCP_PLAN.md).

## Areas

| Area | What |
|---|---|
| feel | cross-cutting rules for how every game looks, feels and runs |
| animation | bodies, weight, IK, hands and feet, clips |
| camera | framing, follow cameras, close-ups |
| cloth | cloth, capes, sheets, sewing, hair |
| controls | input layouts, touch buttons, prompts |
| destruction | breaking, fracture, rubble, tools and guns |
| effects | mist, water, spray, particles, sky effects |
| lighting | lights, shadows, night, moods, global illumination |
| sound | sound events, Kees's library, licences |
| world | towns, crowds, wildlife, dungeons, procedural places |
| assets | importing Synty, Unity and Mixamo assets |
| editor | the editor, its panels, themes and layout |
| ui | game menus, settings screens, HUD and text |
| performance | frame budget, profiling, making things cheaper |
| physics | rigid bodies, fluids, sleeping, determinism |
| platforms | web, phone, macOS, Windows, VR, OpenGL |
| libraries | updating third-party libraries and compilers |
| network | online play, rollback, replays |
| testing | how to prove a fix: checks, videos, measurements |
| process | how the work runs: threads, hand-offs, docs |

## Every lesson

<!-- LESSONS-INDEX-START -->
<!-- Written by tools/lessons/lessons.py index. -->

### feel (12)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Every visual effect has a game knob and a player setting](feel/every-effect-is-tunable.md) | direction | rule | Nothing visual is set in stone: each effect has a float the game can set (a Lua call) and a player setting (settings.json graphics.* plus a row in the Settings menu) that turns it down or off. |
| [What the games are: cozy survival crafting with an anime cel look](feel/game-vision.md) | direction | rule, M2, M3 | The long goal is a cozy survival crafting game (Terraria/Valheim spirit, everything discovered, no visible voxels) with an anime cel-shaded look of Guilty Gear quality. The first game after the gaps is tennis. A city sim with an overview, walking around to interact, and live citizen profiles is planned. |
| [A demo improvement goes into every demo, as shared engine code](feel/improve-every-demo.md) | direction | 166 | kke_demo's guns did not reload by hand, showed no buttons and did not break anything on a build without FEMFX, while the destruction demo had all of it. Each demo had grown its own copy of the same feature. |
| [A new technique is added as a mode, the old one stays](feel/new-technique-is-a-mode.md) | direction | rule, PF10 | Never replace a working feature with a new technique unless the gain is clearly noticeable. Add it as another mode the game picks (and the player can lower). A technique becomes the default only if it is better in both looks and performance. |
| [Nothing passes through anything: Kees hates clipping](feel/no-clipping.md) | direction | rule, 122b, 133h, 134, 137 | Bodies, hands, feet, cloth and props never visibly pass through each other. A tiny gap is fine; a visible overlap is a bug. |
| [No dither or grain in the default look](feel/no-dither-by-default.md) | direction | 15b, PF10 | Kees hates dither patterns and grain. The default look stays noise-free; dithered or noisy techniques exist only as options that are off by default. |
| [Best look that still holds 60 fps, then scale down](feel/performance-first-60-fps.md) | direction | rule, PF1 | Every default picks the best-looking mode that fits 16.7 ms a frame on the target machine. Lower presets step down from there; heavier modes are opt-in. |
| [Proof tags: theory, proven, refactor](feel/proof-tags.md) | direction | rule | A claim that something works or is done carries a tag: [theory] (written, nobody followed the steps), [proven] (reproduced by following the steps, with a link to the proof) or [refactor] (was proven, then it or something it depends on changed). |
| [A gun shoots along its barrel: turn it onto the crosshair, let the shot wait](feel/a-gun-shoots-along-its-barrel.md) | fix | 188 | Shots went off in another direction than the gun: the bullet flew muzzle to crosshair while the barrel pointed where the arm clip put it, and from the hip the shot left before the arms raised the gun and the body turned. |
| [Split screen: a first-person player's folded head is hidden only in their own view](feel/first-person-head-only-in-your-own-view.md) | fix | 225 | In Chaos Buddies split screen, player 1 in first person was drawn headless in player 2's half. |
| [Doors are held and pushed; locked doors budge and say why](feel/doors-you-open-on-purpose.md) | technique | 210 | Opening a door is a deliberate act - the hand reaches the handle, the stick pushes or pulls - and a locked door tells you it is locked by not moving. |
| [Hold a button for a tool wheel; a tap of the same button keeps its old job](feel/hold-for-a-tool-wheel.md) | technique | 220 | Tools were picked from a menu in a corner the player could not always reach, or by stepping through them one by one. |

### animation (46)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Combat is reactive: hits push bodies, shields take the blow, a parry throws the force back](animation/hits-push-bodies-and-parries-push-back.md) | direction | 175, 176, 177, 179, 182 | Kees wants fights that feel weighty: bodies react to each other, the shield side takes the hit, a hit pushes the target back, a blade slows in what it cuts, and a parry sends the swing's force back. |
| [Body parts move with human speed and acceleration limits](animation/human-joint-limits.md) | direction | 122b | Every joint and limb has human speed and acceleration limits, so nothing twitches or jumps (for example 5 cm in one frame) while the body settles or balances. Superpower moves are an explicit exception. |
| [Weight in combat means intention, not slowness](animation/weight-means-intention-not-slowness.md) | direction | 175, 184, 185, 186, 187, 179 | Kees wants combat that feels weighty like a souls game but is fast, flexible and engaging: committed actions, free target switching, directional attacks, vital points. |
| [A moving body over you is not a ceiling: crawl only under the level](animation/a-body-over-you-is-not-a-ceiling.md) | fix | 196b | In the 196 PC spar the player ended on hands and knees: the starter player's low-space check (PlayerModule::updatePosture) cast its ceiling rays against every body, so the sparring partner's ragdoll leaning in over the player's way read as a roof under 1.3 m and the player crawled. In the spar the crouch button (the dodge) also toggled the crouch. |
| [A held (locked) foot settles onto the ground under it, not at the height it was taken at](animation/a-held-foot-settles-onto-the-ground.md) | fix | 122h | On the dunes, the beam and stepping off a bank the standing soles floated 1.5-12 cm over the ground for whole stances, with the standing knee bent by as much (122g route: soles 8.9 mm off on average, p95 61 mm; standing knee 149 degrees). |
| [A kerb is not a flight of stairs: one riser is walked over, the hips ease down](animation/a-kerb-is-not-a-flight-of-stairs.md) | fix | 218 | On a single low step (a 5 cm kerb between grass and pavement in the destruction games) the hips dropped at once and the legs reached out into impossible poses. |
| [Stairs: a foot never goes up a riser in one frame, even with its sole still down](animation/a-riser-is-climbed-eased-never-in-one-frame.md) | fix | 122h | Going up the walk demo's stairs the character shook: once a step a knee turned 50-63 degrees in one frame (22 pose pops on the stairs, 10 of the route's 30). |
| [A standing foot's small step starts where the foot is held, lift included](animation/a-standing-step-starts-where-the-foot-is.md) | fix | 122g | Stopping after a walk (and turning on the spot) the standing knee popped 33 degrees in one frame, the calf at 8 m/s. |
| [A teleport lets the IK go of the old spot, and lands the feet on the ground](animation/a-teleport-lets-go-of-the-old-spot.md) | fix | 166b | After a script's player.teleport the character sat on the ground with its legs stretched out: the foot IK still held the feet locked where it had stood, metres away. A teleport to a fixed height over a hill also put the feet inside the ground. |
| [Balance rules: hips over the standing foot, never both feet ahead, held arms steady](animation/balance-rules-feet-hips-held-arms.md) | fix | 218 | Stepping off a kerb into a run, one leg kicked straight out ahead and both feet were ahead of the hips; the hips dipped over a kerb; an arm holding a lantern or hammer swung with the walk. |
| [A carried thing never passes through the body that carries it](animation/carried-things-stay-out-of-the-body.md) | fix | 122c | Lifting the lantern, it passed through the character's own chest. |
| [A two-handed carry keeps the chest square; an overhead blow slides the top hand down](animation/carry-in-both-hands-keeps-the-chest-square.md) | fix | 224, B14, B15 | Running with the sledgehammer: 84 of 140 frames with an arm fault. Overhead onto the ground: 41 of 230 frames bad (the lower hand pushed into the face, the tool 4 cm through the head, the handle's end in the belly). |
| [Getting up from a crawl: the still frame stays until the crawl has faded out](animation/crawl-keeps-its-still-frame-until-up.md) | fix | 122h | Standing up out of the crawl the pelvis, thighs and arms turned 31-49 degrees in one frame, and the crawl meter showed a limb at 10.3 m/s (limit 6). |
| [Too low to crouch: crawl on hands and knees, fitted under the roof](animation/crawl-through-low-spaces.md) | fix | 122d, 122e | Kees's walking simulator needed a low cave the character crawls through, but the starter player could not even crouch on the ground, and no crawl clip ships with the engine (UAL1 has a crouch walk only). |
| [Feet touch the ground, never float above it](animation/feet-touch-the-ground.md) | fix | 122c, 133h, 122d | The walking character looked like it floated above the surface instead of standing on it. |
| [Fingers on the ledge lip: knuckles on the corner, fingers solved against the block](animation/fingers-on-the-ledge-lip.md) | fix | 121c | In the braced hang the fingers curled in the air above the ledge top or dipped into it, and a burst of right-arm pops came at the start of the hang. |
| [Hands stop at the surface and grip real edges](animation/hands-stop-at-surfaces.md) | fix | 122b, 132e, 121c | The hand went inside the lantern while picking it up. A hand must stop at the object's surface with only a small squeeze and hold a real grip point or edge from the object's geometry or collider. |
| [Hanging: the body stays out of the wall and the arms within reach](animation/hang-rest-pose-stays-out-of-the-wall.md) | fix | 122c, 122e | In the hanging rest pose the body went through the wall and the shoulders looked dislocated: the hands were on the edge, but the arms were stretched past their length to reach it. |
| [A held weapon sits in the palm, stays out of the floor, and its blade touches what it hits](animation/held-weapons-sit-in-the-palm-and-stay-out-of-the-floor.md) | fix | 175b | In the 175 sparring video the partner's sword stood through the floor at rest, the partner sat on the floor for good after a knockdown, a left-handed fighter still held the sword in the right hand, the blade never touched the body it hit, the arms flailed and the partner had its back to you. |
| [A hit reaction has a time: the body gives and is back](animation/hit-reactions-have-a-time.md) | fix | 196b | In the 196 PC run only 3 of 15 swings landed: after one light hit on the chest the sparring partner leaned back about 40 degrees, stiff, feet planted, for seconds, and the next swings passed over it. No fall was ever logged. |
| [A hit lands on the part it touches; the balance decides what the body does](animation/hits-land-on-the-part-and-the-balance-decides.md) | fix | 196 | In the dungeon spar every hit now pushes the struck body part of a powered ragdoll: a thigh hit moves the thigh, a chest hit makes the legs step toward the capture point, a hit past what balance plus bracing takes drops the body loose, a braced block leans in and slides back. |
| [Hold a tool by its grips, wrist placed so the palm lands on them](animation/hold-a-tool-by-its-grips.md) | fix | 132e | Both hands sat wrong on the Synty jackhammer. Now each palm lies on top of its grip with a small squeeze, the fingers close round it, and the body leans over the breaker when the handles are lower or further than the arms reach. |
| [A weapon is held by its hilt, found from its cross guard or its head, never by the point](animation/hold-a-weapon-by-its-hilt-found-from-the-guard.md) | fix | 202b | In the dungeon spar and the duel, the Polytope swords were held upside down: the hand closed on the blade near the point, the hilt stuck out past the little finger. At rest the partner's blade lay across its own body. |
| [Layers on a clip must not pop the pose or push it through things](animation/layers-must-not-pop-the-pose.md) | fix | 122e | After 122d the PC still showed the hanging knees 7.2 cm in the wall, shoulders 23.3 cm past reach, 155 pose pops crawling (62 crouching), legs whipping 100-160 degrees a frame at the jump, 14 cm slide per crawling step, and the lantern 43 mm in the body. |
| [Ledge hang: hands on the edge, not in the corner](animation/ledge-hang-hands-on-the-edge.md) | fix | 121b, 121c | On the PC the hands sank into the ledge corner (455 frames), the feet slid 18.9 cm and there were 212 pose pops. |
| [An action with an intention brings its look: the eyes turn to it](animation/look-at-what-you-act-on.md) | fix | 122d | Picking up the lantern, the character did not look at it: Gestures added a head turn from the model's forward on top of the clip, so with the body bent down the view ended 27.5 degrees off the lantern. |
| [A low blow bends the body at the hips and knees, and the whole swing comes down with it](animation/low-blows-bend-the-body.md) | fix | 224, M3k | A sledgehammer swing at a waist-height wall: the body stayed upright, so the hands could not reach the hit point (pose check: 120 of 230 frames with a fault, 'reach target'). |
| [Stairs: plan each step as the foot lifts, so the whole sole lands on one tread](animation/plan-each-step-onto-one-tread.md) | fix | 122g | On the stairs the feet floated over the steps and landed across a step's edge (heel on one tread, toes over the next riser). |
| [Animations get weight: no pops, planted feet, a turn order](animation/real-weight-starts-stops-and-planted-feet.md) | fix | 121 | Movement felt weightless: arm flips on stairs, sliding feet, pops between clips. Kees: animations must feel heavy and grounded. |
| [The run's stride matches the ground: slow the clip a little, shorten the steps](animation/run-stride-matches-the-ground.md) | fix | 122c | The UAL jog covers 5.9 m/s of ground but the player runs at 3.6 m/s, so the feet slid forward on every run step. |
| [Stair feet never jump in one frame: probes look only where the foot goes](animation/stair-feet-never-jump-a-frame.md) | fix | 218 | Walking up stairs the legs jerked: a foot shot up 15 cm in one frame just before it landed and dropped 17 cm as it landed; at every lift-off the ankle jumped 4 cm; a leg reaching for the tread above snapped straight and bent again, the knee 16 cm in one frame. |
| [Stairs: the body rises after the foot lands, not with the capsule](animation/stairs-body-rises-after-the-foot.md) | fix | 122i | Going up stairs the character's body went up before its foot reached the step: it looked as if it hit air and was lifted by nothing. |
| [Stairs: hand the feet over in the air, measure the feet that are drawn](animation/stairs-feet-handed-over-in-the-air.md) | fix | 122i | After 122i the PC check_log failed the stairs parts on slide, standing foot, soles, pelvis and knee. The meters took planted from the clip while the stair gait drew the feet, and entering/leaving the stairs mixed a planted stair foot with a moving clip foot; the heel roll slid the ball 3-5 cm. |
| [Stairs: one foot over the other, the trailing leg lifts to clear the step](animation/stairs-one-foot-over-the-other.md) | fix | 122c | On stairs the character stepped like a small child: one foot up, then the other foot onto the same step, and the trailing leg did not lift over the step. |
| [Stairs: step tread by tread, the back leg swinging past the front one](animation/stairs-tread-by-tread-gait.md) | fix | 122i | On walk_demo's stairs the walk clip's own steps (0.8 m, a fixed cadence) landed anywhere on the 0.4 m treads: feet side by side on one tread ("parallel"), a step back down, an early plant on the first stair ("a toddler"), toes up to 19 cm inside a riser, and the body shaking. |
| [The stance leg carries the weight and stays planted](animation/stance-leg-carries-the-weight.md) | fix | 122b, 121 | Feet dragged over the ground on the walking tour. The stance leg must carry the weight and stay planted while the body is pushed from it. |
| [The racket face meets the ball, on the ball's own frame](animation/the-racket-meets-the-ball.md) | fix | 199 | The racket swung past the ball: the stroke was timed to the swing's own clock and posed in body space, so the face was centimetres to half a metre away when the ball left it. |
| [Walk tall: the stance knee is almost straight and the hips lead](animation/walk-tall-with-a-straight-stance-knee.md) | fix | 122c | The procedural walk bent the knees and lowered the body compared with the idle pose. |
| [Weapons strike with their surface: the edge, the face or the point leads](animation/weapons-strike-with-their-surface.md) | fix | 196 | Every weapon says what strikes (edge, face or point) in its combo table; the held blade rolls about its length so that surface leads into the target, a thrust tilts at the nearest hurt box, and a hit with the wrong side (the flat) does wrongScale of the damage and poise. |
| [A clip's blend shape weights play with the clip](animation/clips-carry-blend-shape-weights.md) | technique | F25 | glTF animations with weights channels were skipped, so a face animated with shape keys stayed still. |
| [Locking planted feet in mocap, and a dead zone in IK](animation/foot-locking-and-ik-dead-zones.md) | technique | 121 | Captured feet slid while carrying the weight; after the lock they still slid 3.4 mm. |
| [Limp bodies keep muscle tone: soft knees and elbows, curled fingers](animation/limp-bodies-keep-muscle-tone.md) | technique | 196 | A fallen ragdoll no longer lies like a plank or a rag: every joint keeps 7% of its muscle, springing toward its rest, knees 12 and elbows 15 degrees bent, fingers curled 0.35. |
| [Porting a locomotion system from another engine (ALS mantle)](animation/porting-a-locomotion-system.md) | technique | earlier | ALS-Community's code is MIT but its content is Epic marketplace content. |
| [State machines from data, and HFSM2 next to them](animation/state-machines-from-data.md) | technique | F88 | Data-driven state machines for designers, HFSM2 for code. |
| [Look at the frames, not only the numbers: a better score hid a leg thrown back](animation/look-at-the-frames-not-only-the-numbers.md) | method | 218 | A stair gait change lowered the verifier's twitch count (304 to 180 frames going down) and evened the steps (76% to 82%), yet the trailing leg was held straight back at hip height for several frames: no check covered it, the thigh's 155 degree cone let it pass. |
| [Verify procedural motion frame by frame: which body part broke which rule](animation/verify-procedural-motion-frame-by-frame.md) | method | 218 | Bad poses (a sledge hand off the handle, an arm through the body, both feet ahead) were found by eye, one video at a time, and nothing said which setting caused them. |

### camera (11)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [The camera stays put: what is in the way is cut away round the player](camera/walls-are-cut-away-the-camera-stays.md) | direction | 225 | Kees 2026-11-25 23:21 (PC MVP47: the chase camera pulled in, lifted and swung until it looked straight down): the camera never moves on its own. MVP50 turned CameraRig avoidWalls off and added a see-through circle round the player, but only CB, KD and the starter game set it; every other CameraRig game kept walls in the way. |
| [A lab or test scene films what it is about, with the player parked out of the shot](camera/a-lab-films-its-subject-not-the-player.md) | fix | 182c | Every task 182 clip showed the demo's own player mannequin in front of the camera and the lab people half hidden 5 to 8 m away: the lab used the player's follow camera, and the player stood between it and the row. |
| [Cameras look through see-through fences](camera/cameras-look-through-fences.md) | fix | 199 | The court walls were solid panels with windscreens: they hid play, and the camera's wall check pulled it in front of them. |
| [The chase camera casts a fan of rays round its arm, not one](camera/chase-camera-fans-its-ray.md) | fix | 218, 225 | Chaos Buddies batch 29 and 33: the chase camera went through thin poles and into the cracked pieces round a breach (b33 film about 170 s: two frames inside the wall). Its spring arm cast one ray from the pivot: it passed beside a pole or through a crack between pieces, and the camera's near plane then showed their insides. |
| [A close-up frames the face in the part of the view you can see](camera/close-up-frames-the-visible-part.md) | fix | 137c, 137f | The animal close-up camera sat 2.8x too far back, aimed in front of the body instead of the face, and framed behind the side panel. |
| [First person eyes sit over the chest front and lean out only past -54](camera/first-person-eyes-sit-over-the-chest-front.md) | fix | 229, 225, 224 | Task 229b: looking down at -60 in Chaos Buddies (MVP13/14) and Kreative Destruction (M8) showed only the hands, no body or legs. Moving the eyes back (CB) put the camera in the chest; moving them forward (KD M9) put the feet behind the view's lower edge at -60. |
| [A tour's throw: turn to the target, film it over the shoulder, arm the targets](camera/frame-a-throw-over-the-shoulder.md) | fix | 122h | The walk demo's throw video showed the character from in front and missed the stone and the vases (0 breaks); after Reset the camera swung back to the camp through a dune. |
| [A camera far above sets its own draw distance](camera/overview-sets-its-draw-distance.md) | fix | 162d | The world builder's dungeon was black from above on the PC through three rounds: the camera draws 100 m by default and the overview camera was further than that from most of the dungeon. |
| [A camera tour holds on the thing it came to show, long enough for its still](camera/tours-hold-on-what-they-show.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): shop-clerks.png (KKE_CROWD_VIEW=shops, frame 600) showed no clerk. |
| [A scripted walk goes from doorway to doorway, a body's width off every wall, looking level](camera/walk-cameras-route-round-walls.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): the inside walk's camera passed through a wall's edge in the lobby and, riding the lift, looked up through the floor slabs (task156k-ev-walk-05.png: a ceiling filling the frame). |
| [A free camera feels like a drone when every input sets a wanted speed the camera eases to](camera/free-camera-flies-like-a-drone.md) | technique | 217 | The demos' free camera (an orbit camera in editor controls) started and stopped dead, moved the point it orbits instead of itself, had no up and down on a controller and the same speed at 2 m and at 200 m; Kees found it annoying: it did not feel like a drone. |

### cloth (8)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Cloth must settle calmly: a tiny gap beats endless struggling](cloth/cloth-comes-to-rest.md) | direction | rule, 134 | Contact must not keep rejecting and struggling. As in real life things never quite touch: a tiny gap is fine. Cloth must come to rest under gravity and weight. |
| [The cape does not twitch when sub-steps switch on](cloth/cape-does-not-twitch.md) | fix | 134, 134b, 134c | The cape twitched at random moments, table cloths bubbled at the edges, bed sheets left a gap between layers. |
| [A sleeping body is still an obstacle](cloth/a-sleeping-body-is-still-an-obstacle.md) | technique | earlier | Hair rested on a sheet for 2.5 s, then fell through once the sheet slept. |
| [Making simulated cloth come to rest (the steps)](cloth/making-cloth-come-to-rest.md) | technique | earlier | The steps that made Jolt XPBD cloth plus our self-collision settle. |
| [Sewing cloth panels with a physics engine](cloth/sewing-panels-with-physics.md) | technique | earlier | Two flat panels pulled together along seams round a body. |
| [Why simulated hair looks bald, and three cheap fixes](cloth/why-simulated-hair-looks-bald.md) | technique | earlier | Hair looks bald when too few hairs are drawn, not when the physics is wrong. |
| [Measure what a cache costs to fill before trusting what it saves](cloth/a-cache-costs-to-fill.md) | method | 134c | One search per update for all six sub-steps gave the same cloth but made the bed slower. |
| [A cheaper setting is only as safe as the worst thing you tested](cloth/a-cheaper-setting-is-only-as-safe-as-the-worst-test.md) | method | PF3 | Three passes while still instead of six looked safe until a throw landed. |

### controls (9)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [One interaction system: a white outline, the prompt where you are, a list for several](controls/one-interaction-system.md) | direction | 208 | Each demo showed what you could use its own way (kke_demo's HUD pickup prompt, the walk demo's controls bar, the script buttons' prompt) and nothing marked the thing itself. With the mouse grabbed, menus could not be reached. |
| [Every demo uses the same third-person controls, shown on screen](controls/one-shared-layout.md) | direction | 131 | All demos and games share one layout: left stick walks, click left stick or hold Shift sprints, right stick or mouse moves the camera, L2/right mouse aims, R2/left click shoots or acts (one press = one shot), d-pad or number keys change items. An on-screen prompt bar shows the buttons and lights up when pressed. |
| [Backtick hides the panel, F1 brings the mouse, the editor gives the panels back](controls/panel-keys.md) | direction | 218, 218g | F1 toggled the developer panels, so the mouse had no obvious key and the scenario panel could not be hidden; after F2 (editor) and back, the bottom bar (Rigid body, Performance, Network, Scripts, Lua) stayed for good. |
| [Mini-games start and stop at a button in the world, never with a hidden key](controls/start-stop-in-the-world.md) | direction | 166 | Break-the-targets started on T from anywhere and its results screen had only 'Play again': no way to close it or stop playing. |
| [The shared controls hold one item list; a second items() call replaces the first](controls/one-item-list-swap-it-per-mode.md) | fix | 182 | The physics demo registered two item lists (Material, and the Bodies lab's Case), each with its own `when`. DemoControlsModule keeps only one list, so the second call replaced the first: outside the lab the number keys and item.next did nothing, and check_demo_controls.sh reported the touch button item.next as idle. |
| [Touch buttons come from the prompts and say what they do](controls/touch-buttons-from-prompts.md) | fix | 131b, 131c, 135 | On the phone every demo showed every button a game could use, and the labels were generic ("Next scene" on a shadows button). |
| [A stick and a button work with two fingers at once](controls/touch-stick-and-button.md) | fix | 218 | Kees's phone note (VN35) said only one touch worked at a time: holding the stick stopped the jackhammer button. |
| [A press and a hold on one button clash](controls/press-and-hold-clash.md) | technique | 131 | The crane cab toggled before every rebuild: Y was both 'interact' (press) and 'start again' (hold), and the press fires the moment the hold starts. |
| [A second local player is a second copy of the same player](controls/second-player-is-a-second-module.md) | technique | 179 | The dungeon demo had one player (the starter game's PlayerModule); a friend on a second controller could not play. |

### destruction (25)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Destruction should feel detailed, not be detailed](destruction/feels-detailed-not-is-detailed.md) | direction | rule, 144 | Use cheap tricks such as particle effects where they give the same feeling, instead of thousands of real pieces. Give destruction one parameter that trades performance against look. |
| [A thrown stone is a plain rigid sphere, released from the hand at the throw's fast moment](destruction/a-thrown-stone-is-a-rigid-sphere.md) | fix | 122g | In walk_demo 'throw a stone' played an odd arm movement and no stone flew; Reset left the stones lying. |
| [A charge on a wall throws its pieces out through the wall, not along it](destruction/blast-throws-pieces-out-not-along.md) | fix | 218, 225 | Chaos Buddies: a C4 broke a wall, but its pieces stayed where they were. Thrown straight out from the charge on the wall's face, they went along the wall into each other, the frame and the ground and stopped within 0.1 s. The heap's calming also slowed pieces still flying. |
| [A bullet that goes through a pane breaks it where it hits](destruction/bullets-break-glass.md) | fix | 218, 218c | A bullet went through a glass pane (tracer line on to the floor) and the pane stayed whole, no hole, no shards. |
| [A C4 charge has a blast radius, not only a hole](destruction/c4-blast-reaches-round-it.md) | fix | 218, 218e | A C4 charge cut an oval hole where it sat and hurt nothing else: pieces, crates and balls next to it stood still. |
| [A charge stuck on a wall bursts its whole core both ways, not a puncture](destruction/c4-bursts-its-whole-core.md) | fix | 218, 225 | PC batch 34 (CB, zz_c4): the C4 stuck, fireball and ring, but at most 5 pieces flew: more of a puncture than a burst. Only the bonds its impulse broke let go, and pieces further out got a push that faded to nothing at the edge. |
| [A C4 cuts its core to rubble before it throws it](destruction/c4-cuts-its-core-to-rubble.md) | fix | 218, 225 | Cloud CB film 2026-11-26 (b57, PROOF=c4throw): flash, sparks and the player knocked down, but the C4 on a brick panel (pieces 0.45 m) threw about ten big slabs that lay within a few metres. Kees's 'pieces everywhere' was not there. |
| [A charge on a wall breaks bonds round its core, not its whole radius](destruction/c4-hole-round-the-charge.md) | fix | 218, 225 | CB b36: a C4 stuck about 1 m up a 3 m wall left a hole from the ground to the beam that looked centred far above the charge. |
| [A tool's foot rests on the highest thing under all of it, not under one ray](destruction/chisel-rests-on-top.md) | fix | 189 | The jackhammer's chisel went into the street instead of standing on top of it. It now rests on the highest surface under its whole foot and never sinks below it. |
| [Cutting a piece that turns out not worth cutting must not pop dust it never pushed](destruction/dust-rollback-popped-too-many.md) | fix | 218, 218h | The destruction demo died after many explosions with munmap_chunk(): invalid pointer; the PC's address checking named RigidBreakables::cutChunk, a 12-byte write 12 bytes before a block, in dust.push_back. |
| [A sledgehammer cracks a wall over a few hits, the last bursts it along the swing](destruction/hammer-cracks-then-bursts.md) | fix | 218, 225 | Chaos Buddies batch 30: a blast cracked a wall panel, its pieces stood where they were on the debris layer and the player walked 0.75 m into it. A hammer burst at radius 1 freed fewer than 3 pieces: thrown pieces caught on loose neighbours by friction and stopped in 0.1 s. |
| [A breakable never holds more than 500 bodies](destruction/piece-cap-per-breakable.md) | fix | 218, 218a | One breakable (the demo's house under 150 grenades) grew to 600+ loose bodies with no limit; only the loose single pieces over ALL objects were capped (maxDebris 600). |
| [Walls break where they are hit (real-time fracture)](destruction/real-fracture-where-hit.md) | fix | 144, 144b, 144c | Breaking used pre-cut pieces. Kees sent two papers and asked for objects that split where hit, with crack shapes and pieces that depend on the impact and the material. |
| [Broken pieces are walk-through only while they fall; at rest they are solid](destruction/rubble-at-rest-is-solid.md) | fix | 218 | After a wall broke (destruction demo, Chaos Buddies), the player walked through the pieces: couldn't stand on them, step over them or pick them up, and rays didn't see them. |
| [Rubble settles and goes quiet within seconds](destruction/rubble-goes-quiet.md) | fix | 132, 132b, 132d | After the implosion about 370 rubble bodies stayed awake and made 20 to 60 loud contacts a second for 83 s (2840 impact sounds in two idle minutes). |
| [A sledge's last hit bursts the face back at you; the core goes through](destruction/sledge-face-bursts-back-at-you.md) | fix | 218, 225 | Cloud CB film 2026-11-26 (b57, PROOF=hammer): hits 1-4 grew a visible crack ring, hit 5 threw 104 pieces, but all of them along the swing, through the wall. From the camera behind the hitter the last hit only opened a hole; Kees's 'bursts out' was not seen. |
| [A wall's own thrown pieces and their crumbs are no blow on that wall](destruction/sledge-hole-stays-crack-size.md) | fix | 218, 224 | PC b39: after the 5th sledge hit the hole ran up to the concrete panel's top edge, with an open seam to its right edge. |
| [Jackhammer street holds 60 fps with many loose pieces](destruction/street-holds-60-fps.md) | fix | 132c | The jackhammer street fell to 47-56 fps (18-21 ms) once many pieces were loose, and the breaker was a grey box. |
| [Destruction tools are obvious and physical: real guns, bullets, prompts](destruction/tools-are-obvious-and-physical.md) | fix | 132 | Kees did not know how to set off the grenade or the C4, the guns were not the Synty models, there were no physical bullets, some decals were missing and some stones never broke. |
| [Breakable objects as pieces held by bonds](destruction/bonds-on-a-rigid-engine.md) | technique | F34 | Breakables built as pre-fractured pieces held together by bonds on the rigid physics engine. |
| [Cut a convex piece with planes, not voxels](destruction/cut-convex-pieces-with-planes.md) | technique | earlier | Voxel cutting cost about 25 ms a piece and made crumbs 30% too big. |
| [A hammer cracks the real pieces, deeper on the same spot, and breaks out once through](destruction/hammer-cracks-for-real.md) | technique | 218, 224, 225 | The sledgehammer's cracks were a decal (a crack picture) on a wall that did not change until the 5th hit burst it. |
| [Steel bends where it is hit, stays bent, and gives only when bent far](destruction/steel-bends-at-one-place-and-stays-bent.md) | technique | 27 | Steel beams and columns kink where a big blow lands, hold their own weight bent, and come apart only after being bent past about 55 degrees. |
| [Make things fall when what holds them goes (stress solver)](destruction/stress-solver-makes-things-fall.md) | technique | earlier | A flood fill lets a slab hang off one thin sliver forever. |
| [A scene where the whole ground is one concrete block to break](destruction/whole-ground-breaks.md) | technique | 218, 218f | The destruction demo had a flat sky and nothing big to break: one grenade spot ran out of things to destroy, so the crash was never reached. |

### effects (17)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| ["Reactive" means motion you can see, caused by actions and wind](effects/reactive-means-visible-motion.md) | direction | 96, 96b | A reactive effect shows visible motion caused by what happens: an axe swing throws a gust, a run leaves a wake, the wind drifts it. A static cleared circle round the player is not reactive. |
| [A carried flame rides with its torch; a lying piece is held by its long side](effects/carried-flames-follow-their-torch.md) | fix | 133j | In the dungeon the held torch's flame left a trail of 3-4 soft puffs while he ran, TorchStick_01 showed nothing in the hand, and close-ups needed the free camera by hand. |
| [The crack decal has pale chipped edges, so it shows on a dark wall](effects/crack-decal-shows-on-dark-walls.md) | fix | 218, 225 | PC batch 34 (CB, zz_hammer): sledgehammer hits 1-4 showed dust but no crack growing. The game places the built-in 'crack' decal each hit, but it drew only thin near-black lines: on a dark red panel in shade they vanished. |
| [Fire is a few soft tongues with a hot core, not many dots](effects/fire-is-tongues-not-dots.md) | fix | 203 | Kees: the fire looks like dots. The built-in fire, campfire and torch were 30 to 40 small round glows a second, each fading yellow to red on its own, so up close every one read as a separate dot. |
| [A held flame burns in the basket, moves after the hand, and the bracket stays on the wall](effects/held-flames-burn-in-the-basket.md) | fix | 133k | From 133j's soucouyant run: on the Ornate_01/_02 torches the held flame floated a head's width above or beside the basket (the wall torches looked fine), TorchStick_01 was reported 0.83 m in front of the body, the props close shot was fully black and a grey block filled the hand camera on Ornate_02. |
| [Ground mist from 1.02 ms to 0.26 ms of GPU](effects/mist-costs-a-quarter-ms.md) | fix | 96c | The ground mist cost 1.02 ms of GPU every frame, on every lit draw. |
| [Mist moves heavy, like air pushed by wind, not like water](effects/mist-moves-heavy-not-like-water.md) | fix | 96d | The mist reacted well but sloshed like a liquid. Kees wants a density setting and heavier motion. |
| [Mist reacts: gusts, wakes, wind, and no rings from above](effects/mist-reacts-to-actions-and-wind.md) | fix | 96b | The ground mist was only a clear area round the player, ignored the axe swing and the wind, and showed concentric rings round the camera from above. |
| [Contact shadows run before see-through surfaces draw](effects/see-through-surfaces-and-screen-passes.md) | fix | 147, 147b | Dark speckled marks ran along the back wall of the water scene; later dark dots along the tank lip and a grainy surface close up (147b). |
| [A torch flame wavers side to side as one, even standing still](effects/torch-flame-wavers-at-rest.md) | fix | 218 | Bug 218-22, second half: the carried torch's flame no longer trailed (follow 1, sway lean), but standing still it did not sway side to side; it stood static. |
| [Water spray: soft stretched streaks, no little balls](effects/water-spray-not-balls.md) | fix | 140 | In the water demo's Clear mode the spray showed as small round spheres over the surface. |
| [Trails, ribbons and sorting see-through particles on the GPU](effects/gpu-sorted-particles-and-trails.md) | technique | earlier | Particle trails and ribbons, with see-through particles sorted on the GPU. |
| [A hammer hit sprays chips and dust; a charge flashes, burns and leaves a cloud](effects/hits-crack-charges-flash.md) | technique | 218, 225 | Cracking hits only played a shockwave ring and a C4 the general explosion: no chips off the wall, no flash lighting the scene, no lingering dust where the wall was. |
| [A living sky without a volumetric renderer](effects/living-sky-twinkle-and-cloud-light.md) | technique | earlier | Stars that twinkle and clouds lit by the sun in the flat sky. |
| [Rivers from lake water](effects/rivers-from-lake-water.md) | technique | F87 | Rivers reuse the ocean shader's wave formulas on different geometry. |
| [Volumetric clouds as a second mode; probes dim under cloud shadows](effects/volumetric-clouds-as-a-second-mode.md) | technique | earlier | Volumetric clouds added next to the flat ones, with light probes dimming under cloud shadows. |
| [When simulated water looks like slime, measure before tuning](effects/water-that-looks-like-slime.md) | method | F30 | MLS-MPM water looked like gelatine and rendered as lumps. |

### lighting (9)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Count lights listed against lights reaching per pixel](lighting/count-lights-per-pixel.md) | fix | 133e | The night town cost 2.65 ms of GPU for its lights: from above, a ground pixel walked about 24 lamps to be lit by one. |
| [At night lights[0] is the moon, not the sun](lighting/key-light-is-the-moon-at-night.md) | fix | 133d | The street and flat lamps never came on at night and the shops stayed black: code asked 'how high is lights[0]?' to mean 'is the sun up?', and at night lights[0] is the moon. |
| [Street lamps fade with distance (no hard pools, no dark bands)](lighting/lamps-fade-with-distance.md) | fix | 133f, 133c | Diagonal dark bands crossed the plaza at night, and the dungeon was evenly lit beige: point lights only had a range window (1-(d/r)^4)^2, so they lit their whole range evenly and stopped hard. |
| [The night works together: moon by phase, clouds dim it, lamps on](lighting/night-works-together.md) | fix | 133b | At night the town had a starry sky and a moon but no moonlight, and no street lamps. |
| [A dark level seen from above gets its own mood](lighting/overview-of-a-dark-level-gets-its-own-mood.md) | fix | 162, 162c, 162d, 193, 165b | The world builder's dungeon, watched from above while it filled, was a black screen; walking in, only the player showed, lit from behind. |
| [Lit shops should cast shadows; some shop lights are wrong](lighting/shop-lights-cast-shadows.md) | fix | 133i | The lit shops cast no shadows, and some shop lighting is wrong. Kees left it to us to decide whether point-light shadows for the shop lights are affordable, using the town as a stress test. |
| [Window glass is a thin pane, clear from both sides with the sky reflected, not a body](lighting/window-glass-is-a-thin-pane.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): the town's glass looked frosted and milky from outside up close, clear from inside (showcase/3d-gameplay/task156j/inside-walk.mp4, first seconds). |
| [Make GI instant by caching what the rays hit](lighting/instant-gi-cache-the-hits.md) | technique | earlier | In a static level probe rays hit the same surfaces every sweep; only the light changes. |
| [Shadow rays without ray-tracing hardware](lighting/shadow-rays-without-rt-hardware.md) | technique | F86 | Software ray-traced sun shadows on a GPU with no ray query. |

### sound (7)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Use Kees's recorded sounds, never generated ones](sound/real-recordings-not-generated.md) | direction | 145, 145b | Every game sound comes from Kees's own sound library through named sound events. No new generated (synthesized) sounds. Never use the Silent Hill folder: it is ripped from a commercial game. |
| [A capture run decodes sounds in the frame that asks, not on a worker](sound/a-capture-run-decodes-sounds-in-the-asking-frame.md) | fix | 102d | With KKE_FIXED_DT and KKE_AUDIO=on, recordings were decoded on a worker thread, so a sound (and its caption) started on a different frame each run. |
| [The editor's sound player has a speed field](sound/editor-sound-speed.md) | fix | 218 | Kees asked for a playback speed number in the editor's sound player (drag from 0 to 10, type more), and said Stop deleted the sound. Stop only stops the voice in the Sound window, and nothing there deletes a file; the speed field is new. |
| [Match sound files by whole words and pack kind](sound/match-sound-names-by-whole-words.md) | fix | 145b, 175b | The sound mapper picked wrong files: 'back' in 'feedback', 'ball' in 'fireball', 'iron' in 'environment', and music tracks won the ambience slots on length alone. |
| [The engine reads Ogg Vorbis sound files](sound/ogg-vorbis-decoding.md) | fix | 218 | The engine could not decode an Ogg Vorbis file: the website's behind-wall.ogg had to be converted to WAV by hand. |
| [Music can start part way into a segment, every layer at the same point](sound/music-can-start-part-way-in.md) | technique | F39 | Adaptive music could only enter a segment at its start, so a loaded game or a boss that comes back began the song again. |
| [Route every sound through a named event](sound/route-sounds-through-events.md) | technique | 145 | Swapping synthesized sounds for recordings needed almost no demo changes, because sound calls were already in a few central places. |

### world (46)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A city feels lived in: varied buildings, a suburb, physical items](world/city-feels-lived-in.md) | direction | 156, 157, 31b | Every building looked the same and there was no suburban area. Shelves were one model with the items baked in. Kees wants varied shapes and sizes, a suburb, and individual physical shelf items you can grab, Skyrim/Fallout style. |
| [Each world technique in its place, one world made of layers](world/each-technique-in-its-place.md) | direction | 163, 164, 165, 162, 156 | Many world algorithms (voxels, marching cubes, dual contouring, clipmaps, WFC, dungeons, FEMFX) each do one thing well; used side by side they give seams and a world that does not hang together. |
| [Generators run from one command and output markers; a theme picks the meshes](world/generators-emit-markers-not-meshes.md) | direction | 170, 171, 172, 173, 174 | Kees wants cities, dungeons and levels made by sending one command that runs a generator script, shown live in a World Blueprint editor view. |
| [Placed kit pieces read as one surface, with no visible seams](world/no-seams-between-placed-pieces.md) | direction | 156, 162 | In the generated town the joins between placed wall pieces showed as seams. |
| [Each kind of generated place has its own rule set on the same algorithm](world/rules-per-kind-of-generation.md) | direction | 156, 162 | The generated town placed pieces badly: stairs in front of a wall, stores without a roof. |
| [A terrain tile never ends in cut sides](world/a-terrain-tile-never-ends-in-cut-sides.md) | fix | 165b | The worlds demo's land scene showed its 256 m terrain tile as a floating block, its cut sides and skirts hanging over the sky (Kees, PC run of 165). |
| [An editor never writes into the source tree; shipped data is read, the user's file wins](world/an-editor-writes-where-the-user-keeps-things.md) | fix | 158 | The city plans editor wrote city-<seed>-b<unit>.json into demos/crowd_demo/data/blueprints whenever that folder existed. |
| [Generated buildings need circulation: hallways, stairs or lifts to every floor](world/buildings-need-circulation.md) | fix | 156i, 156 | The generated buildings had boxes of rooms but no hallways, stairs or lifts to every floor: a kitchen opened only off a bedroom, a corner building had no stair at all, and its top floor could not be reached. |
| [Two people never stand inside each other](world/citizens-never-overlap.md) | fix | 133i | Two shop clerks stood next to each other, clipping each other. |
| [A room's clutter model is scaled to its 0.5 m cell when it is bigger than its rule](world/clutter-fits-its-cell.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): 'furniture size: SM_Prop_Plant_02 is 0.72 x 0.71 m, its rule says 0.45 x 0.45' (the one of 30 still off). |
| [From above a town is its roofs, so each district gets its own roof colour](world/district-roofs-read-from-above.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): the overview with and without the district kits (KKE_TOWN_DISTRICT_KITS=0) still barely differed. |
| [Give each district its own paints, and put flats on the office towers](world/districts-read-from-above-and-house-people.md) | fix | 156j | PC batch 22 (156i): the overview with and without the district kits looked the same (the kits differ in detail, not at a distance), and the office row housed nobody: 942 households against 1262. |
| [A mission dungeon's side rooms count as forks in its stats](world/dungeon-side-rooms-are-forks.md) | fix | 172 | Hard grammar dungeons (kke gen dungeon --tier hard --mission grammar) showed side rooms on the map but their stats said forks 0. |
| [Plan furniture at its model's own size, measured before the plans are drawn](world/furniture-plans-take-the-models-own-size.md) | fix | 156j | PC batch 22: eight town furniture models were off their rules by more than 12 cm (POLYGON Office's Desk_02 is a 1.96 x 1.96 m corner desk against a 1.40 x 0.70 rule, Desk_01 1.96 x 0.88, the cabinets fit only turned, the plant, water cooler, drawers and Town's Plant_02). Rug_01, fitted by one even scale, left its 1.8 x 1.2 m spot short at 1.45 x 1.20. |
| [A generated town dresses its kit in C++, from one shared dresser](world/generated-towns-dress-their-kit-in-cpp.md) | fix | 165b | The worlds demo's city scene drew its buildings as coloured boxes and hit the per-script limit (this script already has 2000 models) 814 times in the 4 x 4 block town. |
| [Draw a pack's glass see-through instead of leaving it out](world/glass-is-drawn-see-through.md) | fix | 156j | The town's kit pieces dropped their glass parts (models draw no see-through glass), so the office lobbies and the top floors' glass sides read as empty air with frames floating in it (PC batch 22, 156i); every window was an open hole. |
| [The ground sits a little under the pieces placed on it](world/ground-sits-under-placed-pieces.md) | fix | 162, 162b | In the world builder's town the grass plane and the road and pavement tiles were at the same height; seen from above the whole block was striped with crawling triangles. |
| [Interiors and counters stand inside their buildings](world/interiors-inside-their-rooms.md) | fix | 133 | Shop interiors and counters stood outside the buildings, and some prefab buildings had no windows or floors and looked wrong from afar. |
| [A modular wall piece two modules wide is swapped or fitted to one, never placed as it is](world/kit-pieces-fit-one-module.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): on the office towers' upper floors, dark window frames floated outside the glass, the walls between read as open glass, and frames stuck out past the corners (task156k-ev-walk-04/06/07). |
| [A lift wall stands on its doorway, faces its landing; its car has doors of its own](world/lift-walls-stand-on-their-doorway.md) | fix | 156k | PC run 2026-11-15 21:20 (156j): lift-door.png showed an open, empty shaft and no door leaves; in the walk the camera looked out through the car's open front at the floors going by. |
| [A lift's doors slide open for whoever stands at them, and its car rides with its rider](world/lifts-open-ride-and-shut.md) | fix | 156j | PC batch 22 (156i): the lift doors never opened, so the interior walk passed through them and spent about 8 s in a dark close-up in the shaft; the car stayed at the foot while the camera rose past it; lift-door.png showed no door (its camera stood on the shaft's side of a wall that faced either way). |
| [Markers made before the dress stage need the layout's cell size](world/markers-in-metres-before-dress.md) | fix | 210 | Doorway and rule-book markers made before the dress stage sat a quarter of the way to the middle (cell size 1 instead of 4 m). |
| [Place pieces by the part that matters, measured on the vertices](world/place-by-the-part-that-matters.md) | fix | 133h | In the dungeon, feet and props sank into the floor tiles, and the torch flame sat beside the torch: every piece was placed by its box. |
| [Take a room's furniture from one named pack, and fit each model to its real footprint](world/room-furniture-from-one-pack-at-real-size.md) | fix | 156g | 14 town furniture models were over 12 cm off their rule (a rug 5.86 m long, a laundry bin 1 m wide). Six were another pack's model of the same name: by bare name the first pack wins, so the rugs and stool were POLYGON Dungeon's, the drawers Heist's. The rest were POLYGON Town's own, some bigger than real. |
| [Tag a pack once: generators ask for pieces by role and tag, on the kit's own grid](world/tag-a-kit-once-every-generator-asks-by-role.md) | fix | 171 | The dungeon generator named its pieces by file and assumed a 4 m cell; POLYGON_Dungeon's walls and tiles are 5 m, so walls overlapped a metre at every corner. The rule book's keys and gates were placed before the cell was set, on a 1 m grid. The town named its street pieces by file too. |
| [One-sided wall pieces get their backs, so rooms are walled from inside](world/walls-seen-from-inside.md) | fix | 218, 218d | Inside the town's buildings (the lift, the flats) the walls were not drawn: from inside you saw straight out; from just outside you saw the inside. |
| [A living town is a schedule, not a brain](world/a-living-town-is-a-schedule.md) | technique | earlier | 3,000 people should look like they live in a town without thinking every frame. |
| [Drawing a million animated people](world/a-million-animated-people.md) | technique | earlier | A person is 32 bytes on the GPU, not an object. |
| [Vary buildings with a grammar on the modular kit's grid, from one seed](world/buildings-from-a-grammar-on-the-kit-grid.md) | technique | 156b | Every shops block was the same ring of twelve 5 x 5 m shops, one roofline a block, and there was no suburb. Now each block is cut into lots of their own widths, depths and heights, and the town's south edge is a suburb of detached houses with pitched roofs, gardens, fences and hedges. |
| [Streamed cells in front of the camera load before the ones behind it](world/cells-in-front-load-first.md) | technique | F78 | Streaming loaded by distance only, so a fast turn showed an empty far cell while a near cell behind the player loaded first. |
| [Draw a crowd from a few shared poses](world/crowds-from-shared-poses.md) | technique | F73 | 300 walkers drawn from a few shared poses instead of one skeleton each. |
| [Check the dependency graph before it ships; name the soft lock in plain words](world/dependency-graph-names-the-soft-lock.md) | technique | 211 | Rule books (195) check a generated grid, not the puzzle side: which goals, keys, locks, puzzles, fights and rooms need which. A small key used up on the wrong door, a key behind its own door or a co-op button the goal needs went unnoticed. |
| [Dress rooms and gardens with WFC on the floor the furniture left free](world/dress-rooms-with-wfc-on-the-free-floor.md) | technique | 156d | The town's rooms had their furniture and nothing else, and the gardens were bare lawn: tidy, but nobody lived there. |
| [Generate a dungeon in layers and keep it only when the dep graph passes](world/dungeon-rule-book-layers.md) | technique | 210 | A dungeon of a chosen size (easy 3-5 rooms to epic 20) with sections, forks that meet again and no bare dead ends, that can always be finished. |
| [Every dungeon can be finished: a rule book checks every state; broken ones are made again](world/every-dungeon-can-be-finished.md) | technique | 195 | In wfc_demo seed 162 the player stood in the middle of the dungeon, walled in. No generator promised a start, an end and a way between them, and nothing stopped a used-up item (a bomb on the wrong wall) from stranding a player. |
| [Split houses and flats into rooms by growing them on the kit's grid, doors as a tree](world/floor-plans-grown-on-the-kit-grid.md) | technique | 156c, 156e | Every storey of a house or a flat was one big room with a few pieces of furniture in it. Now each house has a hall, living room, kitchen, bedrooms and a bathroom, with inside walls, doorways and a stair behind the front door; the flats over the wider shops have their own street door, a stair core with a landing on every floor and a flat off it; every room gets furniture of its kind. |
| [Creatures over nav links, and your own node-graph blocks](world/nav-links-and-own-blocks.md) | technique | earlier | Walking stops at the nav mesh's edge, so creatures move over a link by time; games add their own graph blocks. |
| [One command makes a world: generators are bricks of one shape](world/one-command-makes-a-world.md) | technique | 170 | Each procedural world (the town, the WFC dungeon) was code inside its own demo, started its own way with its own settings, so making a level meant hand-crafting it or re-explaining a generator every time. |
| [One scene file per algorithm, built through a context that takes it all away again](world/one-scene-per-algorithm-one-file.md) | technique | 165 | Kees wanted one demo that holds every world-building algorithm, a scene per algorithm with several small demos in each, whose code later becomes the docs examples and the base for the engine's API. |
| [Own rules per kind of generation as data, hard checks that reject bad results](world/rules-per-kind-and-checks-that-reject.md) | technique | 156e | The procedural town set a stair in front of a wall, showed stores without a roof (the plans camera left the walls off) and furniture half through walls. Every number of the city, shops, flats, houses and interiors was a literal inside the generators, and nothing checked the result. |
| [world.stream with scenes = true loads cells as scenes on worker threads](world/streaming-cells-that-are-scenes.md) | technique | F64 | Streaming scenes needed a load and unload function of boilerplate in every game, and a game that forgot scene.loadAsync stalled the frame. |
| [Terrain holes that match physics, and layers via a control map](world/terrain-holes-and-control-maps.md) | technique | F76 | Drawn terrain holes must match collision holes exactly. |
| [The town's inside walls keep hand edits when the town is made again](world/town-hand-edits-survive-regenerate.md) | technique | 158 | Hand edits to a house's inside walls (a wall out, a doorway in) are laid over its floor plan every time the town of that seed is built |
| [Voxels only where the heightfield can't, and chunks that meet bit for bit](world/voxels-only-where-the-heightfield-cannot.md) | technique | 164 | Kees wanted caves, overhangs and diggable ground as a first, simple voxel feature, with 0.5 m cells by default and a 0.25 m example to see the difference. |
| [Wave Function Collapse builds worlds from kit pieces](world/wfc-builds-from-kit-pieces.md) | technique | 162 | Kees wants dungeons, town blocks, rooms and clutter made from Synty kit pieces, different every seed, without hand-placing them. |
| [Wild animals that read as alive](world/wild-animals-that-read-as-alive.md) | technique | earlier | A few hundred animals round a town with a day, a reason for each move, grazing and kills. |

### assets (17)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [The model cache kept texture paths of the folder a file was first loaded from](assets/a-cached-model-keeps-no-resolved-path.md) | fix | 196c | A dungeon run from the source tree looked for its wall textures in an old export folder (12 'Dungeons_Texture.psd not found' warnings) and drew untextured walls. |
| [A model name in many packs: ASSETS.md picks the pack, and textures come along](assets/a-name-in-many-packs-names-its-pack.md) | fix | 223c | gather_assets.py took the first pack with a matching name (SM_Prop_Crate_01 is in 15 Synty packs), silently, and copied models without their textures (tech debt TD-24). |
| [Exports ran on stand-in blocks: their packs are in the runtime folder](assets/an-exports-packs-are-in-its-runtime-folder.md) | fix | 196c | Five exported games logged 'asset catalog: 0 assets' while their folders held the pack models; the dungeon ran on plain blocks. |
| [Store weapons render grey: find renamed textures by their words, bake ID-mask colours](assets/bake-id-mask-materials-and-find-renamed-textures.md) | fix | 202b | The Polytope swords rendered plain grey in the spar. The FBX names 'PT_Medieval_Weapons_Texture_01_mask.png' in the author's old folder; the pack ships 'PT_Weapons_Texture_01_mask.png' in another, and that file is only an ID mask: the colours live in the material. |
| [POLYGON City's office files are a quarter of the tower; four turned copies make it](assets/city-offices-are-quarter-pieces.md) | fix | 156h, 162b | The world builder's and the town's offices stood as two loose glass walls meeting at a right angle. Each POLYGON_City_SourceFiles office file (SM_Bld_OfficeSquare_01, SM_Bld_OfficeOld_Large_01, their Base, Floor and Roof) holds one quarter: two walls and a corner, from the pivot out to +x and -z, the pivot at the tower's middle. |
| [A model finds its pack's Textures folder however deep it sits](assets/find-a-packs-textures-from-deep-in-it.md) | fix | 221 | Demos with Synty models logged 'texture not found': the FBX names the artist's drive (U:\Dropbox\SyntyStudios\...), and the loader only looked beside the model and one folder up, while a Synty pack keeps models in Models/<kind>/ and images in Textures/ (and Textures/<kind>/) at its root. |
| [Find a pack's model by its name, numbers and variant letters included](assets/find-pack-models-by-name-with-their-variant-letters.md) | fix | 202 | After 175b the sparring hall still showed the Synty sword: Polytope's meshes are named PT_Sword_01_a (_b, _c), and unity:<pack>/PT_Sword only accepted digits after the name. |
| [Draw imported assets by the source engine's rules](assets/follow-the-source-engines-rules.md) | fix | 137, 137b, 137d, 137e | Unity animals missed faces close up, the tiger had the wrong texture, and animal clips tore meshes: our renderer and importer did not follow Unity's rules. |
| [A missing Synty texture gets its pack atlas, not any image named texture](assets/missing-synty-texture-gets-its-atlas.md) | fix | 156, 224 | POLYGON_Shops' Generic SM_Bld_Base_* walls name PolygonShops_Walls_Texture_01.psd (never shipped); the name lookups matched on 'texture' and '01' and picked Generic_Water_Texture.png: walls drawn with water. |
| [Modular wall pieces map their tiling texture so the pattern runs on over the joints](assets/modular-walls-continue-their-pattern.md) | fix | 156f | The procedural town's walls showed a seam at every placed piece: each kit wall (2.5 m wide, 3 m high) maps its tiling brick or plaster on its own, so the pattern restarts at every joint and storey. |
| [Lua and C++ find a model through one list of places](assets/one-lookup-for-asset-paths.md) | fix | rule | models.load in Lua missed a model in a scripts folder kept somewhere else and refused scripts/... paths, while the engine's loadAsset found both. |
| [One variable names the asset root for a build on another disk](assets/one-variable-names-the-asset-root.md) | fix | rule | KKE_ASSET_ROOT names the folder that holds assets/, so a program built on another disk finds every asset kind without a symlink. |
| [Read every material list of a pack, one-line slots too, before calling an image missing](assets/read-every-material-list-in-the-pack.md) | fix | 156g | The Shops walls stayed plain brick colour though their brick images were installed. The pack keeps its lists one folder down (Shops/, Generic/) and the catalog read only the root; and building packs write a slot on one line, 'Slot: Mat (ImageName)' without extension, or '(Uses custom shader)'. |
| [A Synty material that names no image must not fall back to the shared atlas](assets/synty-material-names-pick-their-texture.md) | fix | 156b, 156c, 156e, 156g | POLYGON Shops' upper walls drew dark with orange and yellow bands. The material list gives them a tiling brick image, but a wall with a window or door is one part of several slots (its frame on the atlas), and the plain wall lists its brick twice; the catalog left every part of more than one slot to the shared atlas, whose UVs are not the brick's. |
| [Look up optional files on their own, across every folder](assets/look-up-optional-files-on-their-own.md) | method | 138 | A search returned the first folder that exists; later lookups of single files inherited it even when the file was elsewhere. |
| [Probe the real asset before guessing its convention](assets/probe-before-guessing-asset-conventions.md) | method | earlier | Synty trees rendered as stacked atlas boxes because the material convention was guessed. |
| [Test with the same assets as the target machine](assets/test-with-the-target-asset-set.md) | method | 121b, 46c | The cloud said the ledge hands were inside the wall in 2 frames, the PC said 380: the cloud's Mixamo copy was missing one clip. |

### editor (30)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Every demo and game opens in the editor, with its effects, sounds, scripts and events](editor/every-demo-opens-in-the-editor.md) | fix | 158 | Kees could not open a demo in the editor and see how it was made: particle effects, where they sit and when they emit or finish, sounds, scripts and events were not listed. |
| [The inspector shows what drives a thing](editor/inspector-shows-what-drives-it.md) | fix | 158 | A character's inspector showed only where it stands and its file; its animations, state machine and scripts were in other panels with nothing pointing there. The Output log looked like plain text, not a console. |
| [Editor layouts are stored as shares and refitted to the window](editor/layout-as-shares.md) | fix | 149, 150 | An editor layout saved on a 3840-wide screen left a game view of about 190 px at 1900 wide. |
| [LOD panel reads the levels the GPU picked - work them out from the view that drew](editor/lod-panel-reads-gpu-levels.md) | fix | 158 | After Fly away the PC's lod-near and lod-far pictures showed the same bars (61% full, 39% L3); the panel never followed the camera. |
| [Play means the editor steps aside](editor/play-means-the-editor-steps-aside.md) | fix | 158 | Kees opened a game in the editor, saw 'running' and could not tell how to play it on its own or how to get the editor out of the way. |
| [Proof pictures fill the frame - fit the box's corners, not its sphere](editor/proof-pictures-fill-the-frame.md) | fix | 158 | The PC's editor proof pictures showed a small level in the middle (generated.png), a dark scene view (events.png), unreadable piled-up LOD labels from above, and the tooltip audit missed controls in docked panels behind a tab. |
| [Editor run commands that toggle a saved pref give different pictures per machine](editor/run-toggles-need-absolute-switches.md) | fix | 158 | KKE_EDITOR_RUN=scene.blueprint toggled the saved blueprint pref, so on a machine where it was already on the 158-9 pictures showed the normal view |
| [Systems list themselves so the editor can show every demo](editor/systems-list-themselves.md) | fix | 158 | Every demo opened in the editor (F2), but the scene tree showed only models and lights. Effects, sounds, scripts, events, cloth, water and melting blocks were invisible, and the demo's own panel covered the scene view. |
| [The scene tree shows where the picked thing is, in groups](editor/tree-shows-where-it-is.md) | fix | 158 | Picking something in the scene view left the tree where it was (Kees had to search a long list); there were no groups to file things in; icons overlapped the collapse arrows, the cube icon lost its left side and long names ran under the eye button. |
| [The editor camera zooms by the real distance, and F works anywhere](editor/zoom-follows-what-you-look-at.md) | fix | 158 | Zoomed far out, the wheel barely moved the camera back in (it felt stuck); F only framed the pick while the mouse was over the scene view; the console was hard to read and its lines could not be copied; a pick from the scene did not put its row in the middle of the tree; the top level's guide line ran through its children's arrows and dashes ended at different gaps before icons. |
| [Data-driven picture blocks, and stale objects after a killed build](editor/data-driven-picture-blocks.md) | technique | earlier | Visual scripting blocks described by data; a killed build left stale objects. |
| [Dependencies window - the graph lays itself out, checks live and fixes in a click](editor/dependency-view-lays-itself-out.md) | technique | 214, 211, 158 | A kke::dep graph had only a terminal report and Graphviz text, so a maker could not see or fix a soft lock while editing, and a child could not use it at all. |
| [Events graph - who runs each hook event and who listens, as wires](editor/events-graph-who-runs-who-listens.md) | technique | 158 | The editor listed events and their listeners one at a time in the inspector, but not who runs them, so a script's own event chain (Think runs Door, Door runs Alarm) could not be followed. |
| [Tooltips everywhere - ImGui's item hooks list every control drawn without one](editor/every-control-has-a-tooltip.md) | technique | 158 | Nothing checked that every editor control had a tooltip; a grep for SetTooltip cannot tell which widget a tip belongs to, and new panels kept adding bare sliders, fields and tabs. |
| [Generated by - a generated piece says what made it and why it is there](editor/generated-pieces-tell-their-story.md) | technique | 158 | A generated level's pieces were anonymous in the editor; nothing said why a wall stood where it stood or how to make the same world again. |
| [Editor handles over a running game without the game noticing](editor/handles-over-a-running-game.md) | technique | earlier | Pick, drag handles and fly a free camera while gameplay never sees the editor's input. |
| [Interactions - tags, grab points with a hand shape, sit areas and use zones per asset](editor/interactions-per-asset.md) | technique | 158 | Scripts guessed where a hand holds a thing (player.hold's grip fraction), where to sit and where to stand to use it, and had no way to ask what a thing is (a pickup, garbage, sittable). |
| [Building a level - drag in, land on surfaces, see it from above](editor/level-builder-places-and-keeps.md) | technique | 158 | The editor could move what a game placed but not add anything; there was no list of models to pick from and no way to see a level from above or the sides. |
| [LOD panel - the levels of detail live, with each copy's level written over it](editor/lod-panel-shows-levels-live.md) | technique | 125, 158 | The automatic levels of detail could only be tuned in the settings file and checked with KKE_LOD_DUMP, so nobody could see which copy dropped to which level or what a bias change did. |
| [Name colours by their job; a theme is a table](editor/name-colours-by-their-job.md) | technique | themes | Four editor themes needed no change in any of the 12 panel files. |
| [A node graph editor in Dear ImGui without a node library](editor/node-graph-without-a-library.md) | technique | earlier | Graphs on a canvas with pan, zoom, undo and the checker's findings. |
| [One building model - 2D plan and 3D view edit one blueprint; edits survive regenerating](editor/one-building-model.md) | technique | 158 | The generators gave only kit placements. Nothing said which wall stood where as an idea, so a wall taken out by hand came back the moment the level was made again, and the 2D plans only showed model boxes. |
| [Prefabs - a model that brings its own light, flame, sound and handles](editor/prefabs-carry-their-parts.md) | technique | 158 | Every torch in a level needed its light, flame and sound placed by hand next to it, and scripts guessed where a hand holds a sword or a muzzle flash starts. |
| [Feed a Problems panel from spdlog without touching call sites](editor/problems-panel-from-spdlog.md) | technique | earlier | Every warning and error shown in an editor panel, counted and deduplicated. |
| [Pick a thing in the editor and see what it is made of, and change it live](editor/show-what-it-is-made-of.md) | technique | 220 | In the destruction demo you could not tell what anything was made of, nor how strong it was, without reading code. |
| [Surfaces - see a model's materials and faces, swap its texture per copy or per asset](editor/surfaces-faces-and-textures.md) | technique | 158 | The editor could not say what a model is painted with or which way its faces point, and recolouring a wall meant another file or a script line. |
| [Tags per copy - one generated piece can be garbage while its asset is not](editor/tags-per-copy.md) | technique | 158 | Tags were per asset only, so every crate in a level had the same tags; a generator could not be told "this one goes in the bin" and its rules could not read tags while placing. |
| [The UI tab - a game's RmlUi pages on a real screen, picked, moved and saved](editor/ui-tab-shows-how-a-page-is-built.md) | technique | 158 | Nothing in the editor showed the game's UI. The menus and demo panel were RML strings inside C++, the starter's card was RML inside a Lua script, and there was no way to see how RML, RCSS and Lua fit together or to change a page without editing code. |
| [World Blueprint - graph, grid and 3D of one generated world, picked and edited together](editor/world-blueprint-three-panes.md) | technique | 174 | A generated world could be seen only as pieces in the scene or as a printed map; its room graph, its walls and its colliders and navmesh were never seen together, and nothing showed it being built stage by stage. |
| [A UI that copies a row must rebuild what can change behind it](editor/rebuild-what-can-change-behind-a-copy.md) | method | 128 | The Inspector title kept the mood name from when the row was picked. |

### ui (8)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A node's words under its shape need room in the row pitch](ui/a-circles-words-need-their-own-row-height.md) | fix | 209f | In the Game process window the labels of circles one above the other overlapped (collect 5 coin, area exit). |
| [A HUD word is a key, and a unit belongs inside its sentence](ui/a-hud-word-is-a-key-and-a-unit-is-part-of-its-sentence.md) | fix | rule | The showcase HUD showed Standing m/s 0.0 in Hebrew: English literals, and the unit apart from the number. |
| [The demos' help panel stays small: under half the screen width](ui/help-panel-stays-small.md) | fix | 196 | The shared demo help bar took about 90% of the screen width; now it is 46% (440 to 820 dp, 92% on phones) with 15/12/12 px text, and the health bars are RmlUi over the fighters and in the HUD corners. |
| [Game prompts stay readable over developer panels, and panels start out of the middle](ui/prompts-stay-clear-of-dev-panels.md) | fix | 166c | On soucouyant the KKE Showcase panel sat across the middle of the screen in every kke_demo still, over 'E Start target practice', even after 166b drew the prompt again over covering panels. |
| [Every scene has a name in the demo's bottom bar](ui/scene-bar-names.md) | fix | 218 | The destruction demo's bottom bar said "Breach a house" on the concrete slab scene, because the list of scene names had 7 entries for 8 scenes. |
| [The tap that skips the intro does not reach the game](ui/tap-that-skips-the-intro.md) | fix | 218, 218i | On the phone, tapping to skip the intro of a demo left its menu useless. |
| [A tool lists the words a game shows and the languages that lack them](ui/finding-untranslated-words.md) | technique | F84 | Translators had no way to know which words of a game still lacked a translation, or whether a translation had lost a {placeholder}. |
| [One list drives the settings menu, the scripts and the tests](ui/one-list-drives-the-settings-menu.md) | technique | earlier | A settings menu written row by row drifts: saved but never shown, untranslated rows. |

### performance (37)

### performance (38)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A setter called with its current value must cost nothing](performance/a-setter-with-the-same-value-costs-nothing.md) | fix | 148 | The living town jumped 2 ms on every 16th frame. |
| [A start never looks frozen: a moving load screen, slow work on a worker thread](performance/a-start-never-looks-frozen.md) | fix | 217 | The town demo showed the intro's last frame (or nothing) for many seconds while it built, with the window not answering; Kees thought the PC or the command had frozen and cancelled starts that only needed time. |
| [A point light's shadow faces cull a short list gathered once per light](performance/cull-once-per-light-not-per-face.md) | fix | 148c | The living town's night street missed 60 fps (p95 19.4 ms) although its GPU took only 13.9 ms: recording the shadow passes took 10 ms of CPU. Each of the 24 point-shadow faces (4 lamps or shops x 6) walked all ~53,000 copies of the town and tested each box against its frustum. |
| [Decode sounds off the frame, and name every part of a long frame](performance/decode-sounds-off-the-frame.md) | fix | 162e | After 162d the world builder still had 60 to 110 ms frames at each new layout on the PC (Scripts.update, once Audio.update 73.7 ms), plus ~50 ms frames where no listed part was over 0.3 ms. |
| [Flat-shaded levels of detail pick each corner's closest normal](performance/flat-shaded-lods-pick-the-closest-normal.md) | fix | 194b | After task 194 the crowd town (./kke demo crowd, 51k rigid copies) fell from 134 to 33-39 fps on the RX 9070 XT: GPU 6.5 -> 21 ms, about 3x the triangles. |
| [Free GPU things after the frames that still use them](performance/free-gpu-things-after-the-frames-that-use-them.md) | fix | 165b | Switching between the worlds demo's voxel, marching and dual small demos logged 20 Vulkan validation errors (vkDestroyBuffer and vkDestroyPipeline "currently in use by VkCommandBuffer"). |
| [Clamp a depth-pyramid fetch with sizes you computed, not textureSize()](performance/gpu-occlusion-edge-clamp.md) | fix | PF7 | With GPU occlusion on, wall pieces and lamp posts at the right and bottom edges of the crowd town were missing. |
| [A hidden developer panel must cost nothing: the Performance panel was built every frame](performance/hidden-panels-cost-nothing.md) | fix | 225 | A cloud profile of a CB match showed the Performance panel (Stats.renderUi) at 0.32 ms and 359 allocations a frame, as much as the game's own player, while nobody could see it: hidden panels still run ImGui's frame, and the panel kept allocation counting and the shading-rate readback on. |

| [A breakable's piece hulls are found again by key, not by their points](performance/hulls-by-key.md) | fix | 225 | CB soak 2026-11-26: a sledge hit cost about 14 ms even when it threw nothing; 4.7 ms was rebuilding the house body. The compound path copied, hashed and compared every piece's points (1 300 pieces of ~1 200 points) to find each hull again, and kept a copy of all of them for good (up to 65 536 hulls), which fits the soak's memory climbing early and then staying flat. |
| [Levels of detail never collapse across a hard edge](performance/lod-never-collapses-across-hard-edges.md) | fix | 194 | Every Synty asset (worst in the dungeon top view) showed a faceted triangle look, odd shading and shadows and LOD pops. The automatic levels simplified by shape only, so a far triangle got the normal and palette UV of another face. |
| [Long work mid-game goes behind the load screen; the start logs where its time went](performance/long-work-mid-game-goes-behind-the-load-screen.md) | fix | 217b | Tab between the crowd town and the plane froze the picture for 1-4 s when the island had to be made again (erosion, some 20,000 trees), which looks like a hang. The start took about 3 s to the first picture, with no way to see which step. |
| [Make what is made on first use while the game loads](performance/make-first-use-things-while-loading.md) | fix | 162f | After 162e the world builder had one hitch left in 60 s on the PC: 53 ms on the first fill, all in 'lua: wfc place' (Scripts.update 51.3). Later fills were smooth. |
| [A hit, a blast and the frame's mesh pass only look at the pieces they can change](performance/only-look-at-what-a-hit-reaches.md) | fix | 225 | CB soak 2026-11-26: a sledge hit ~14 ms, a C4 3-9 ms, breakables.update 7.7 ms a frame. A hit worked out every piece's box from its corners (3.4 ms) and looked at every corner before the crack distance; a blast ran bond damage on every piece of every house, also far out of reach (pistol shots too); every frame looked at all 3 700 pieces for a few loose stones. |
| [Draw a shadow caster only where it covers a texel, and keep the far cascade](performance/shadow-casters-sized-to-the-cascade.md) | fix | PF6, PF8 | Sun shadows cost 7.29 ms in biomes and 5.13 ms in cloth_hair; every caster went into all four cascades every frame. |
| [Spawn many soft bodies a few parts a frame, and make each shape once](performance/spawn-many-soft-bodies-over-frames.md) | fix | 182c | Setting up 8 lab people (104 FEMFX objects, 43k tets) in one frame stopped it for 81 ms on soucouyant (194 ms in the cloud); then all 43k tets settled awake together (14 ms a step) and fell asleep in the same step (46 ms in the cloud). |
| [Work streamed a little each frame takes what a 60 fps frame has left, not a fixed share](performance/streamed-work-takes-what-the-frame-has-left.md) | fix | 217b | The town went up behind the menu with a fixed 6 ms a frame. At 21-24 fps that is a small part of each 45 ms frame, so the build took 4-8 s; on a fast frame the same 6 ms leaves time unused. |
| [Take a level down in one call, build it up over frames](performance/take-a-level-down-in-one-call.md) | fix | 162d | Every new layout in the world builder cost one frame of 28 to 150 ms on the PC (Scripts.update), shown as 0 to 2 fps. |
| [Uploads never wait for the GPU queue: a fence per upload, staging kept until done](performance/uploads-never-wait-for-the-gpu-queue.md) | fix | 217b | The crowd town streamed in behind the menu in 4-8 s where it builds in 0.3 s at once, and the menu ran at 21-24 fps meanwhile: every new device-local buffer (each mesh part, each level of detail) waited twice for the whole graphics queue (Buffer::createDeviceLocal, 522 waits in one start). In a running frame each wait costs what the GPU still has to draw. |
| [The weight solve stops at 1% of gravity: the same breaks, fewer iterations](performance/weight-solve-stops-at-one-percent.md) | fix | 225 | Cloud CB c4throw 2026-11-26 with a per-phase timer in RigidBreakables::step: every breakables step over 6 ms was the weight solve, nothing else (contacts, splits, settling, debris all under 0.2 ms). The four houses' start solves ran 3.5 s, and each house re-check after a single cracked bond took about 70 steps, its conjugate gradients crawling to 0.2% of g. |
| [The weight solvers share one budget a frame, the objects taking turns](performance/weight-solves-share-one-budget-a-frame.md) | fix | 225 | CB 2026-11-26: after a C4 the frames took 17-25 ms in the cloud in ScriptBreakables::update, all of it the weight solvers. Each CB house (1 477 pieces, 3 800 bonds) ran 64 conjugate-gradient iterations a step, for about 45 steps after every change: at the match start, after one cracked bond and after the blast. |
| [Time the wait for SDL's joystick lock apart, so a slow pump is named right](performance/a-wait-for-a-lock-is-not-the-window-system.md) | technique | PF6d | Window::pollEvents takes and lets go of SDL_LockJoysticks before SDL_PumpEvents (only with the pad thread) and reports the wait as 'events: pad lock'. |
| [Far heads simulate their hair less](performance/hair-lod.md) | technique | PF12b | Every head's hair cost the same physics whether it was 2 m or 40 m from the camera (16 heads: 5.6 ms a step in the cloud). |
| [Looking up an action by name builds no string](performance/input-lookup-string-view.md) | technique | 120 | Every held("jump") built a std::string from the literal just to look it up. |
| [Lua's generational collector can be switched on](performance/lua-generational-collector.md) | technique | 109 | Scripts that make a small table every frame spent their time in Lua's incremental collector. |
| [Soft bodies cost almost nothing until hit, and only the part that is hit wakes](performance/soft-bodies-wake-only-where-hit.md) | technique | 182 | One FEM muscle cage per body part (11 per person, inner nodes pinned on the bone), each its own FEMFX object. A part sleeps when everything in it has moved slower than 4 cm/s for 0.4 s; a hit wakes only the part it touches. FEMFX never sleeps a pinned object hanging in the air by itself, so the lab puts it to sleep (FmCreateSleepingIsland). |
| [The weight solver does one pass where it did three](performance/stress-solver-fused-passes.md) | technique | PF4b | The solver that works out how weight flows through a structure (lava station, collapsing buildings) took 1.35-1.58 ms an iteration on a 40,000 bond block in the cloud. |
| [Texture streaming driven by shader feedback](performance/texture-streaming-with-shader-feedback.md) | technique | F61 | Textures stream by what the shaders actually sample. |
| [The cheapest work is the work nobody needs](performance/the-cheapest-work-is-unneeded-work.md) | technique | PF2d | Voice chat cleaned the microphone every frame even offline, where nobody heard it. |
| [Threads may look, one thread decides](performance/threads-may-look-one-thread-decides.md) | technique | PF3 | Untangling cloth cannot simply be split over threads because each step changes what the next sees. |
| [Variable-rate shading with a shading-rate image](performance/variable-rate-shading.md) | technique | F06, 148d | VK_KHR_fragment_shading_rate runs the fragment shader once per 2x2 or 4x4 pixels in chosen tiles. |
| [Virtual texturing a layered terrain](performance/virtual-texturing-terrain.md) | technique | F09 | A layered terrain drawn through a virtual texture. |
| [Solve the weight for the pieces' moves, not the bonds' forces: 312 slow steps become 17](performance/weight-solve-in-node-space.md) | technique | 225 | CB c4throw in the cloud, weight solve at 1% of g: 312 breakables steps over 6 ms, 16 003 iterations. The bond form solves every bond's force; a house carries its weight many ways, so a solve cannot start from the last one and every re-check after a crack starts from nothing. |
| [Work out what changed, not everything again](performance/work-out-what-changed.md) | technique | PF2b | The tennis arms asked for all 66 bones after every small IK step. |
| [A slower ray cast can be the library's, so test it alone](performance/box2d-ray-cast-slower.md) | method | 102b | After the Box2D 3.2 update 1000 ray casts took 18% longer; it was not clear whether our wrapper or the library caused it. |
| [A capture says who allocates](performance/count-allocations-per-module.md) | method | 111 | Nobody knew how many heap allocations a frame makes or which system makes them. |
| [Find a frame-time gap with the profiler, not by guessing](performance/find-a-frame-gap-with-the-profiler.md) | method | earlier | Ray-traced shadows ran 25 fps slower, yet the shadow pass took 0.1-0.2 ms. |
| [Find out what runs before making it faster](performance/find-out-what-runs-first.md) | method | PF4 | Lua was the suspect for a 29% cost; timers showed it was not involved. |
| [Rank against the budget, not against each other](performance/rank-against-the-budget.md) | method | PF1 | Systems ranked by share of the frame point at the wrong work. |
| [When every mode slows by the same amount, look at the work they share](performance/when-every-mode-slows-look-at-shared-work.md) | method | 133g | A CPU cost looked like shadows, but 'shadows off' slowed by the same 0.37 ms. |

### physics (16)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Cut wood stays the same model; each piece is classed by its volume](physics/cut-pieces-are-classed-by-volume.md) | direction | 180, 144 | A tree is cut where it is hit, falls by gravity, its branches snap off, and the same model is cut into pieces that become items by their measured volume. |
| [A stiff FEM blade held at the grip follows the hand, it does not trail like a rope](physics/a-held-blade-follows-its-hand.md) | fix | 182 | The soft-body lab's steel sword, its grip vertices kinematic and driven by the hand, trailed the swing by up to 1.5 m: the point stayed put while the grip moved, and swung after it like a rope. Raising Young's modulus from 3e8 to 2e11 changed nothing. |
| [A scripted hand gives when its blade meets a shield, or the shield shatters](physics/a-kinematic-hand-is-not-infinitely-strong.md) | fix | 182 | The lab's wooden shield shattered into ~150 pieces on the first sword hit, at any fracture threshold up to 1e6 Pa: the hand was kinematic, so it drove the blade on into the board as if the arm were a machine, and the stress went everywhere. |
| [Bullets fly, hit both physics worlds, push with their momentum and stay stuck](physics/bullets-hit-push-and-stick.md) | fix | 188, 166b | kke_demo's bullets were a ray with a cosmetic spark beside it: they left the gun but never landed on the wall. FEMFX objects were hit by a 23 kg iron ball at 30 m/s (~90x a rifle round's momentum). One-sided surfaces (ground, open meshes) let every bullet through. |
| [Hits add up on FEMFX breakables, so several rounds break a plank](physics/hits-add-up-on-femfx-breakables.md) | fix | 188b | One rifle round pushed the FEMFX plank and stone walls on the range but never broke them, and neither did the tenth: FEMFX only breaks a border while its stress is over the threshold, and keeps no memory of earlier hits. Jolt breakables already wore (kke::PieceWear). |
| [Level panel ramps and steps collide as themselves, not as their box](physics/level-ramps-exact-hulls.md) | fix | G45 | blockout.boxes gave a wedge, a cylinder or stairs as the box round it: a ball lay still on top of a ramp, a player walked on air beside a post. |
| [Every 2D thing takes its id from one counter, so remove never hits the wrong kind](physics/one-id-space-for-2d.md) | fix | G19, 234 | The 2D kit: twod.remove(arrowBody) took away the hero's sprite. Bodies (World2D) counted their own ids from 1, like sprites, so the arrow's body and the hero's sprite had the same number; and remove never removed a body at all. |
| [A bounding box is only as good as its fit](physics/a-box-is-only-as-good-as-its-fit.md) | technique | PF2c | Too-big boxes made the broad phase say 'maybe' too often. |
| [A net catches the ball like a pocket and drops it](physics/a-net-catches-like-a-pocket.md) | technique | 199 | The net was a box: the ball bounced off it like a wall. |
| [Add up in the same order (GPU determinism)](physics/add-up-in-the-same-order.md) | technique | PF2 | Thousands of GPU threads adding floats into one grid gave different results each run. |
| [Deterministic games and baked data](physics/determinism-and-baked-data.md) | technique | earlier | Same inputs give the same game; baked data stays identical between machines. |
| [Collision layers follow the editor's picker and change while the game runs](physics/layers-change-while-it-runs.md) | technique | G43 | The editor's layer picker only reached a prefab copy's body when it was made, brushes had no layers, and a script could not change a body's layers. |
| [Metal plates fold along a crease and tear where they stretch most](physics/metal-folds-and-tears.md) | technique | 220 | Steel and aluminium plates only dimpled: no crease from a big blow, and nothing ever tore, so steel and aluminium looked alike and Kevlar never frayed. |
| [Count what the player hears and sees, not internal events](physics/count-what-the-player-notices.md) | method | 132d | A test wanted the rubble heap to fall asleep exactly twice; GCC 16 put it to sleep three times before the second blast. |
| [A NaN slips through every float range check](physics/nan-slips-through-range-checks.md) | method | 124, 124b | A NaN particle's grid index ran far outside the grid and killed the program. |
| [A walk-over-rubble test must cross a lying piece, or it proves nothing](physics/walk-tests-must-cross-the-pile.md) | method | 225 | The first walker test for CB bug 1.36 walked at the hole, stopped at the wall and passed with feet at 0.00: no piece was ever under it. |

### platforms (22)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A dialog tool's exit code says which button, not whether it showed](platforms/a-closed-dialog-was-still-shown.md) | fix | 107d | Closing the old-CPU zenity box with the window X or Esc showed the same message a second time, from kdialog. |
| [A destructor that can fail must not throw while an error unwinds](platforms/a-destructor-must-not-throw-while-unwinding.md) | fix | rule | Where the window could not present (Windows session 0), the game crashed in ~LogoIntro instead of leaving with the error. |
| [The package's art guard lets tag files through by rule, not by loosening it](platforms/let-tag-files-through-the-art-guard.md) | fix | 171 | After task 171, package.sh refused every package. Its paid-art guard matches any path with "polygon" or "/SourceFiles/" in it, and the new kit tag files are named after their packs (runtime/assets/kits/POLYGON_Dungeon.kit.json, POLYGON_City_SourceFiles.kit.json). The play folder stayed on an old build. |
| [Code in .preinit_array can't use getenv(): read the envp it is given](platforms/preinit-has-no-environment.md) | fix | 107c | The start-up CPU check ran from .preinit_array, but getenv() found nothing there, so KKE_PRETEND_OLD_CPU and the desktop window never worked. |
| [Debug info is compressed and the Windows download is stripped](platforms/smaller-debug-info.md) | fix | 218, 218b | Every demo was about 700 MB (the whole bin/ about 28 GB, packaging ran out of disk) and the Windows download kept its symbols. |
| [A Windows drive letter is a path to RmlUi, not a URL protocol](platforms/windows-drive-letters-are-not-protocols.md) | fix | rule | RmlUi logged Malformed protocol identifier for every path starting with C:/ on Windows, 25 times per run. |
| [Windows: a game in a folder with an accented letter lost its model and its log](platforms/windows-programs-read-utf8-names.md) | fix | 223 | An exported Windows game named Tom's Café Game drew its player as a box and wrote no log; the same files under a plain name worked. |
| [2D lights, shadows, and reading level and sprite editors' files](platforms/2d-lights-shadows-and-editor-formats.md) | technique | F19 | Per-pixel 2D lights with normal maps and soft shadows, and loading level and sprite editor formats. |
| [Screen readers on Android, RTL text in the tree, flowing water](platforms/android-talkback-rtl-flow.md) | technique | F85 | TalkBack for a game that draws everything itself, right-to-left text, and flowing water. |
| [Crash dumps, world text and screen readers](platforms/crash-dumps-world-text-screen-readers.md) | technique | F85 | Testing Windows crash handlers without Windows, and screen readers for world text. |
| [x86 SIMD physics in the browser, and checking it is right](platforms/femfx-in-the-browser.md) | technique | G11 | FEMFX's x86 intrinsics ported to WebAssembly through SIMDe. |
| [Putting an OpenGL / GLES tier beside a Vulkan engine](platforms/gl-tier-beside-vulkan.md) | technique | P4 | An OpenGL/GLES renderer tier next to the Vulkan one. |
| [Porting x86 SIMD to ARM, and a store build with no menus](platforms/simd-port-and-store-builds.md) | technique | earlier | FEMFX on a phone and a tennis store bundle. |
| [VR eyes off-screen, HUD as a layer, passthrough by alpha](platforms/vr-eyes-off-screen-and-layers.md) | technique | F20 | VR eyes rendered into images at the headset's size, the HUD as its own layer. |
| [Making a Vulkan engine start on macOS and iOS](platforms/vulkan-on-apple-moltenvk.md) | technique | P3 | MoltenVK is hidden unless the instance asks for portability enumeration. |
| [A web game that starts fast, keeps its saves and plays sound](platforms/web-download-saves-sound.md) | technique | P5 | Download size, saves that survive and sound that plays in the browser. |
| [Putting a desktop engine in a browser (Emscripten, WebGL2)](platforms/web-export-asyncify-and-webgl.md) | technique | P5 | The starter game built for the browser with Asyncify and WebGL2. |
| [A program started only to probe still writes to the terminal](platforms/a-probe-process-still-writes-to-the-terminal.md) | method | 141 | Checking whether spd-say exists printed its banner in the terminal. |
| [A test that fails only on Windows is usually a real Windows bug](platforms/a-windows-only-failure-is-usually-a-real-bug.md) | method | 139 | 9 of 11 Windows-only failures were engine bugs players would hit (moods never saved, emoji never shown). |
| [Run the CPU check before any AVX2 code, not just before main()](platforms/cpu-check-before-any-avx2-code.md) | method | 107, 152 | A priority-101 constructor still died on an old CPU inside a shared library's start-up code. |
| [Testing OpenXR without a headset (Monado, headless)](platforms/openxr-headless-monado.md) | method | F20 | VR tested in the cloud with Monado headless and lavapipe. |
| [Look at a demo at phone shape before it goes on the phone](platforms/phone-view-check.md) | method | 135 | On Kees's upright phone the settings panel covered half the Physics demo. |

### libraries (22)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A checker only believes a test it can see](libraries/a-checker-believes-only-a-test-it-can-see.md) | technique | 6 | clang-tidy's optional check follows paths only through code it can see. |
| [A float in printf is already a double](libraries/a-float-in-printf-is-a-double.md) | technique | 5 | clang's -Wdouble-promotion flags printf of floats. |
| [Isometric Tiled maps load and draw from the top row down](libraries/isometric-tiled-maps-load.md) | technique | F19 | twod.tiled refused every Tiled map that was not orthogonal, so isometric art could not be used. |
| [A library can change a rule of the language users write](libraries/a-language-update-changes-user-scripts.md) | method | 102 | Lua 5.5 made the loop variable read-only and added new syntax; the checker's own parser stopped at it. |
| [A newer compiler is a free code review](libraries/a-newer-compiler-is-a-free-review.md) | method | 102, 117 | Seven dead fields went unnoticed through three compilers until NDK r29 warned. |
| [A number can only answer the question it measures](libraries/a-number-answers-only-its-question.md) | method | 102 | The new noise network removed 20 dB more hum, which says nothing about how a voice sounds. |
| [Small regular updates keep the big ones from piling up](libraries/boring-updates-are-the-goal.md) | method | 102 | GoogleTest moved three versions with one line and one test run. |
| [When you cannot run something, change as little as you can and say so](libraries/change-little-when-you-cannot-run-it.md) | method | 102 | The NDK update could not be built in the cloud. |
| [Change one thing at a time when measuring a compiler](libraries/change-one-thing-at-a-time.md) | method | 117 | 'Build on the new machine with the new compiler' measures machine, settings and compiler at once. |
| [A pin protects you only while its source still updates](libraries/check-a-pinned-tag-exists.md) | method | 102 | A lint job pinned to v9 kept working while the registry behind it had been frozen for months. |
| [For text-in, positions-out libraries compare the output](libraries/compare-the-output-not-screenshots.md) | method | 102 | HarfBuzz and SPIRV-Cross updates were checked by comparing what they produce for every input. |
| [When a value changes its home, list every reader and writer](libraries/list-every-reader-when-a-value-moves.md) | method | 102 | A half-ported FSR shader still compiled and ran; only a pixel-by-pixel comparison showed 18 white pixels. |
| [Look at what you ship, not only at what you call](libraries/look-at-what-you-ship.md) | method | 102 | A Steam Audio update needed no code change but its library grew from 21 to 40 MB. |
| ["Low risk" is a guess made before reading](libraries/low-risk-is-a-guess.md) | method | 102 | Three of fourteen 'low risk' updates were not what the table said. |
| [Measure the compiler switch, not only the feature](libraries/measure-the-switch-not-the-feature.md) | method | 117 | Each new C++ feature looked like a small win, but the reflection switch doubled compile time for every file and C++26 changed std::to_string(float). |
| [Prove a warning fix changed nothing by comparing machine code](libraries/prove-a-warning-fix-changed-nothing.md) | method | 5b | Hundreds of static_casts for -Wsign-conversion should not change behaviour. |
| [After a UI library update run every code path that talks to it](libraries/run-every-path-that-talks-to-the-library.md) | method | 102 | ImGui 1.93 passed compile and unit tests but drew black boxes on a hand-made draw path and had a helper that called itself. |
| [Same name does not mean same thing](libraries/same-name-not-same-thing.md) | method | 102 | Font Awesome's icon names survived, but the file format changed and a line height inside the file made every icon 4% bigger. |
| [After a library update check the settings you pass to it](libraries/settings-you-pass-need-checking-too.md) | method | 102 | fmt 12 set FMT_CONSTEVAL itself after our setting, so our switch silently stopped switching. |
| [Test a bot's config with the bot's own dry-run mode](libraries/test-the-tool-with-the-tool.md) | method | 102 | Renovate's config could only be tried on the real server, out of reach. |
| [For a translator library, test the translation](libraries/test-the-translation.md) | method | 102 | SPIRV-Cross took 21 months and 7000 changed lines. |
| [Write the tests on the old version before updating a library](libraries/write-tests-on-the-old-version-first.md) | method | 102 | Box2D listed about fifteen changes that compile but behave differently. |

### network (10)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A body put somewhere else jumps there on the clients, not slides](network/a-body-put-somewhere-jumps-there.md) | fix | rule | physics.setPosition (fd3cd03ff, review 2026-11-26) moves a server body at once, but clients drew server bodies between two snapshots and slid it from the old place to the new one across the gap. Players already had a teleport check (a flag or more than 8 m); bodies had none. |
| [A joiner that builds the host's level gets the host's breaks and start again](network/a-joiner-that-rebuilds-gets-the-breaks-again.md) | fix | 181b | With the host on the wfc layout, a joiner (drawn layout) built the host's dungeon itself, but a crate the host broke before the join stayed whole on the joiner (checksums 0e185f1a against e88e472c, and an error "won't follow the host's breaks"); and the joiner stood 12 m from the host, where its own start had been, inside the host's level. |
| [A test tone is paced like a microphone, not sent in one burst](network/a-test-tone-is-paced-like-a-microphone.md) | fix | PF2e | KKE_VOICE_TONE made the tone per game frame, so a slow frame sent a burst bigger than the 25-frame jitter buffer. |
| [A friend's torch always gets a light, and its flame goes on after the hand](network/friends-torch-needs-a-light-to-borrow.md) | fix | 181b | In the 181 PC run the friend's torch flame did not show on the host's screen. In the cloud the host's log said "Friend carries a torch (flame on, light MISSING)" in the wfc layout, and the flame trailed beside the torch, not on it. |
| [The hot potato never stays with a player who is already out](network/hot-potato-no-dead-holder.md) | fix | 218, 218j | Online, a player who had just gone out could still be given the bomb. |
| [Co-op bodies are solid to each other, and a joiner steps aside before anyone sees it](network/nobody-stands-in-anybody.md) | fix | 181b | In the 181 PC run the host's and the friend's bodies overlapped for a moment where the joiner came in. Jolt's virtual characters don't collide with each other unless asked, so two players could also walk straight through each other. |
| [A friend online is your own player, driven by the network](network/friends-body-is-your-player-driven-by-the-wire.md) | technique | 181 | The dungeon demo had local split-screen co-op (179) but no online play; a friend on another PC could not join, and nothing said whose lamps, door, crates or sword hits were real. |
| [Replays of online games: record the wire, not the world](network/replays-tape-the-wire.md) | technique | F54 | Online replays record the network messages, not the world state. |
| [Rollback netcode on a real connection](network/rollback-on-a-real-connection.md) | technique | F55 | Rollback netcode tested over a real connection. |
| [Browser players in the same game over WebSocket](network/websocket-cross-play.md) | technique | F59 | A second transport (WebSocket) for browser players, same protocol. |

### testing (28)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [A video never goes out with stand-in poses or missing assets](testing/no-stand-in-poses-in-videos.md) | direction | 46c | Before any capture goes to Kees, read the run log for stand-in or missing-asset warnings and re-record if there are any. |
| [Before/after speed videos show the fps counter on both sides](testing/speed-videos-show-fps.md) | direction | rule, 15k | A video for a speed-only change shows the fps counter on screen in both the before and the after clip. |
| [Visual work is done only after Kees's look-OK; motion needs a video](testing/visual-work-needs-kees-look.md) | direction | rule | Anything visual waits for Kees's look-OK; anything that moves needs a real-GPU video from soucouyant. All proof goes under the showcase folder with its exact full path. |
| [A fixed-step benchmark counts game seconds, so it measures the part of the game play does](testing/harness-measures-the-same-game.md) | fix | 159b | After 159, walk_demo under profile.sh (KKE_FIXED_DT=60) still ran about 20% slower than in play (307.8 against 384.1 fps; record 2.68 against 2.12 ms, simulate 0.16 against 0.06 ms). |
| [Test-harness shortcuts must cost what play costs](testing/harness-work-matches-play.md) | fix | 159, 162c | Under the test harness the live light probes relit 64 probes a frame on the main thread, every frame; walk_demo showed 46.8 fps in harness profiles and videos against 423 fps in play. |
| [A measurement must not include the measuring](testing/measurement-must-not-include-the-measuring.md) | fix | 15k | The fps counter in recordings measured the camera, not the game: a frame also saved its picture. |
| [Numbers in data files read in any spelling; a bad one names file and line](testing/numbers-in-any-spelling.md) | fix | 160 | An effect file with opacity 0.900000 got opacity 0: the YAML reader keeps a number that would not write back with the same spelling as text (so version 1.10 stays '1.10'), and the reader tested is_number() and quietly used its default. Ten other readers did the same. |
| [A recording runs without vsync so the fps readout is true](testing/recording-without-vsync.md) | fix | 15k | A recorded clip's on-screen fps read 63 where the benchmark measures 168, because recordings ran with vsync on and the readout counted the wait for the display. |
| [Test a run the way the person starts it: an automatic mode skips the title menu](testing/run-it-the-way-the-person-runs-it.md) | fix | 201 | Kees ran `KKE_OPTION_SPAR=auto ./kke demo dungeon` and waited 2-3 minutes for a fight that started in under a second in every test run. |
| [Under vsync, the p95 of frame intervals is not what the screen shows](testing/vsync-p95-is-not-what-the-screen-shows.md) | fix | 148d, 148c | The night street's bench said p95 19.5 ms (over 16.7) for weeks. A soucouyant trace showed every GPU frame at 14.2 ms (max 14.55) and the slow intervals always paired with a 13.8 ms one: 13.8 + 19.5 = two refreshes. The screen got a new picture at every refresh (1 repeat in 119 frames). |
| [A checker's 0 means nothing until you have seen it say 1](testing/a-checker-zero-means-nothing.md) | method | earlier | A validation tool reported 0 problems on one machine and 45 on another. |
| [A fact written in many places, or a rule about repo files, gets a small CI check](testing/a-fact-written-in-many-places-gets-a-check.md) | method | 102e, 102f | check_cpp_standard.py makes the docs and website name the standard CMake builds with (C++20; they said C++17). check_no_addresses.py fails on a private network address in workflow and config files. |
| [A local copy in place of a download hides the steps after it](testing/a-local-shortcut-hides-later-steps.md) | method | 102h | The cloud used a local model copy, so the packaging step's folder never existed there. |
| [An effect that reacts needs proof that it was reached](testing/a-reactive-effect-needs-proof-it-was-reached.md) | method | 96 | The mist's tests passed but the clip showed mist ignoring the player: Lua had no player position. |
| [The release script checks citations and licences; "ported from" needs a source](testing/a-release-build-checks-citations-too.md) | method | 60c | tools/ci/strict_release.sh now ends with check_credits.py --release (pending list must be empty) and check_licences.py. "ported from", "adapted from", "translated from" and "reimplementation of" are technique words in check_credits.py. |
| [A table stays true only if a machine can rebuild it](testing/a-table-stays-true-if-a-script-writes-it.md) | method | 34b | A hand-written demo audit is out of date at the next commit. |
| [A test you have never seen fail has not proven it can](testing/a-test-you-never-saw-fail.md) | method | 102 | A Tracy update connected fine but delivered zero zones. |
| [A before/after video with a big fps gap says why next to it](testing/before-after-fps-name-the-cause.md) | method | 190, 132b, 132c | In the jackhammer street's before/after video the fps was very low on one side and very high on the other, and nothing said why. |
| [Check a data format against every tool that will read it](testing/check-a-format-with-every-reader.md) | method | 155 | The lessons' front matter passed our own parser, but PyYAML (which the docs site uses) read an unquoted 'on' as true. |
| [Check the docs against the code, mechanically](testing/check-the-docs-against-the-code.md) | method | earlier | API docs for hundreds of functions can read well and be wrong. |
| [Count a chaotic pile where the cause was, not across the whole object](testing/count-a-chaotic-pile-where-the-cause-was.md) | method | 107c | The Lua brick-wall blast test failed on the low-end (no AVX2) build: 6 bricks thrown out of 64 where it wanted an eighth of the wall (8). |
| [Measure the symptom before guessing the cause](testing/measure-before-guessing.md) | method | 121, 134, 133c, 144c, PF4 | Most of Kees's look bugs had a different cause than the first guess: arm flips were ground-speed spikes, the cape twitch was sub-step skinning, the dark dungeon was the light's law, the missing crater was a steel column. |
| [Rule out the cheap cause first: reverse the walk and compare](testing/rule-out-the-cheap-cause-first.md) | method | 146 | The suspect was walk order; the real failure was a libclang without its builtin headers. |
| [Run Renovate's validator and a dry run; a bad key made it ignore the whole config](testing/run-the-bot-yourself-before-trusting-its-config.md) | method | 102i, 102h | .github/renovate.json had dependencyDashboard as an object; Renovate wants a boolean and reports the whole file invalid. Fixed, and CI runs renovate-config-validator. |
| [Bugs hide in the configuration nobody ran](testing/run-the-other-configuration.md) | method | 102g | RNNoise broke on non-x86 targets and a hair warning only showed in the strict optimised build. |
| [When a scripted action does nothing, test it alone in a tiny scene](testing/test-a-scripted-action-alone.md) | method | 133c | The tour's strike at the crates did nothing; the blast was fine, the character faced the wrong way. |
| [Unit tests pass, the real game still finds the gaps](testing/unit-tests-pass-real-game-finds-gaps.md) | method | earlier | LOD cross-fades, impostors and streaming passed their tests and still had gaps in a real game. |
| [Prove backtracking with a tile set that traps plain WFC](testing/wfc-prove-backtracking-with-a-trap.md) | method | 162 | A test must show that backtracking solves what plain Wave Function Collapse cannot, not only that it does no harm. |

### process (20)

| Lesson | Kind | Tasks | What |
|---|---|---|---|
| [Documentation and readability beat line count](process/docs-for-everyone.md) | direction | rule, 58, 60 | A big, well-documented, research-based code base is fine; never cut lines just to have fewer. Docs serve AIs, beginners and kids, and veteran C++ developers. The engine handles the complexity, not the user. |
| [Every demo shows its feature and every engine system](process/every-demo-shows-everything.md) | direction | rule, 34b | A demo showcases its own feature but also shows the whole engine working together: real animations (never stand-in poses), volumetric clouds and the living sky, destruction, sound and so on, at 60+ fps, every effect tunable, with Kees's real sounds and the Synty assets. Every demo opens and is editable in the editor. |
| [Learn from sources, write our own, cite every one](process/learn-reimplement-cite.md) | direction | rule, 60 | Learn the idea and reimplement it; never copy code from closed or copyleft sources. Cite every borrowed idea in the code and on the sources page. FOSS libraries only by default; closed ones as optional modules. |
| [The engine is Lego bricks: modules a game picks](process/modular-lego-bricks.md) | direction | rule | The engine is built from modules that fit together however a developer wants, like Lego bricks or microservices. Defaults are Vulkan and the most cross-platform open libraries; other platforms and closed vendor libraries are optional modules. |
| ["Move it to the bottom" means good enough for now](process/move-to-bottom-means-good-enough.md) | direction | rule | When Kees moves an area to the bottom of the list, it is good enough for now. No new rounds or follow-ups there until everything above is done; new findings become lines under the existing item. |
| [A download shipped this PC's screenshots, saves and settings: pack by allow-list](process/downloads-ship-an-allow-list.md) | fix | 223 | The batch 60 editor download had 17 test screenshots, four save files, editor_cloth.json and a settings.json in runtime/; b52 Linux exports packed saves their own check run wrote. |
| [A callback that keeps a reference outlives what it points at](process/a-callback-that-keeps-a-reference.md) | technique | PF6b, 15f | Load options held lambdas that looked up a local catalog that was gone when used. |
| [A game diagram runs as tokens that move only on the fixed tick](process/a-diagram-runs-as-tokens-on-a-fixed-tick.md) | technique | 209 | kke::ProcessRun plays a checked process diagram: tokens wait on events, pass through steps, split and join at gateways, and its whole state saves to JSON. |
| ["Can this game be finished" is a bounded search of token states](process/a-game-that-cannot-be-finished-is-a-state-search.md) | technique | 209 | The process validator proves a diagram can always reach an end by exploring every marking of tokens, not by walking the drawing. |
| [A kids' menu is a small state machine fed six inputs, so a test can play it](process/a-kids-menu-is-a-state-machine-of-six-inputs.md) | technique | 209 | kke::KidsMenu decides what the goal menu shows and what up, down, left, right, accept and back do; a game draws its view() table and feeds it presses. |
| [Game processes hear zones by themselves and everything else by one call](process/a-zone-is-an-area-event-the-rest-is-a-signal.md) | technique | 209 | The process.* Lua API loads a checked diagram, ticks it with the game, turns a player entering a zone into an Area event, and takes every other event as process.signal. |
| [A borrowed idea names its source where it is used](process/borrowed-ideas-name-their-source.md) | technique | rule | Ideas learned from papers, talks and repositories were credited in some files and not in others, with no way to see which. |
| [The Process window, the kids' menu and the tests all edit through one class](process/edit-a-diagram-through-one-class.md) | technique | 209 | kke::ProcessEdit is the only way a game process diagram is changed: add, join, remove, set, undo, check, save; the window only draws it. |
| [Crash reports are grouped by reason and the first game frames, not by address](process/grouping-crash-reports.md) | technique | F68 | Players' crash reports arrived one by one, so ten reports of one bug looked like ten bugs. |
| [An override switch should say whose choice it replaces](process/an-override-says-whose-choice-it-replaces.md) | method | 138b | KKE_MOOD swallowed the person's own picks in the editor and left undo steps that did nothing. |
| [Before changing a setting's value, check how every reader parses it](process/check-every-reader-of-a-setting.md) | method | 104 | Making relative KKE_* paths absolute also turned KKE_NET_REPLAY=0 into a path, which reads as 'on'. |
| [Check what the engine already does before writing code](process/check-what-exists-before-building.md) | method | earlier | Getting tennis playable on the phone mostly needed what already existed. |
| [Check which build a screenshot came from before fixing it](process/check-which-build-a-screenshot-came-from.md) | method | 136 | Kees's phone picture came from an old one-game APK whose bug was already fixed. |
| [Removing a demo: every place its name lives](process/remove-a-demo.md) | method | 192 | Removing synty_demo took 30 files, not one folder; its name sat in CI loops, packaging, the APK filter, benchmarks, engine pack lists and docs. |
| [The last one to write wins](process/the-last-one-to-write-wins.md) | method | 15c | KKE_WINDOW opened 1280x720, then the saved settings resized the window. |

<!-- LESSONS-INDEX-END -->
