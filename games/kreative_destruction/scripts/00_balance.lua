-- 00_balance.lua: every number that decides how the game plays (docs/SPEC.md "Progression",
-- docs/DECISIONS.md D-39..D-42). Change one and save: the game reloads with it.
-- Loaded first (scripts load in name order), so the other scripts read shared.balance.

local B = {}

-- The tools. power is what the shop shows (1 = the claw hammer). A swing breaks the bonds
-- within `radius` metres of where the head lands with `impulse` newton-seconds, times your
-- strength's bonus (B.strengthBonus); `push` throws the loose pieces off (m/s). `every` is the
-- seconds between swings, `hitAt` when in the swing the head lands, `reach` how far from your
-- chest it lands at most. `steel`: false = it bounces off steel (sparks, nothing breaks).
-- One-handed tools swing with `clip` and are held at `grip` (of the handle's length, from its
-- end). `twoHands` tools (D-43) are held at `grip` by the right hand and at `support` by the
-- left (the end of the handle) and swing level (player.swing), the hips turning into it.
-- SMALL AND BIG TOOLS (Kees 14 Dec 15:13: "small tools can have the regular running animation"; "if the tool is bigger
-- than one hand, then it's probably a heavy tool, so it should be held in a particular way"): a tool that is neither
-- `twoHands` nor `big` is small: it rides the hand where the idle, walk and run clips swing it (player.hold{armSwing}),
-- no held-still carry pose. `big = true` marks a one-handed tool that is still too big for that (the hand breaker,
-- held like a gun; the grinder): it keeps its own hold. KHY_OPTION_SMALL_TOOL_SWING=0: every tool held still, as before.
-- The base numbers are a third under the measured hits of D-37, because the starting strength
-- of 10 adds half (x1.5): a new player's claw hammer hits as D-37's 3,000 / 0.3 m.
--
-- D-46 (Kees 15:58: "take a 180 cm, 90 kg person, the max force it can generate, as the base"):
-- every tool's blow is its head's momentum (headMass kg x headSpeed m/s) for that reference person
-- at strength 10, times B.impulsePerMomentum, the engine's bond units (calibrated so the claw stays
-- the D-37 hit). headSpeed: a nail-driving claw hammer (0.57 kg head) lands at about 2 m/s
-- (Buchanan et al. 2016, Clinical Biomechanics 38:22-28); a full demolition swing is several times
-- that. The demolition speeds (claw 6 m/s, sledge 9 m/s) are ESTIMATES until a measured
-- sledgehammer swing is found (asked as KD-13); 0.57 kg is a 20 oz head, 4.5 kg a 10 lb sledge.
B.body = { height = 1.80, mass = 90 }
B.impulsePerMomentum = 800 / (0.57 * 6.0)
-- How a hit feels (Kees 2026-11-29: "the hits don't sound or feel impactful ... screen shakes to indicate force,
-- impact frames"): the engine's impact.hit (docs/IMPACT.md) with these kinds. Each amount is at force 1; a swing's force
-- is impactForce below (the tool's power, the charge, how much broke). Tune by feel: shake 0..1, hit_stop in real
-- seconds (the game almost stops so the blow lands), lines 0..1 (speed lines), sound a layer under the material's own.
-- Loose pieces fall at gravity times this (breakable.gravity; Kees 2026-12-05: "feel less floaty"). At 1 a plank off the
-- 2.4 m roof falls in 0.70 s; at 1.6 in 0.55 s (sqrt(2h/g)). ESTIMATE by feel, not measured in play yet.
B.pieceGravity = 1.6
-- G298 (Kees 2026-12-03: "small pieces stay hanging in the air"): rubble sleeps only with something under it, and a piece
-- left asleep in the air is woken and falls (breakable.supportedSleep). KHY_OPTION_SUPPORTED_SLEEP=0: as before.
B.supportedSleep = not (khy and khy.option and khy.option("supported_sleep") == "0")
B.impact = {
  kinds = {
    -- kick: degrees the view jolts back off the face hit (engine impact kick, KD 2026-12-05 game feel), fov_punch:
    -- degrees wider at its peak. ESTIMATES by feel: a hammer a twitch, the sledge a shove, C4 a slam.
    hammer = { shake = 0.35, shake_seconds = 0.22, hit_stop = 0.06, hit_stop_from = 0.35, lines = 0.45, sound = "weapon.hit",
               kick = 0.8, kick_seconds = 0.14 },
    sledge = { shake = 0.75, shake_seconds = 0.35, hit_stop = 0.1, hit_stop_from = 0.3, lines = 0.6, sound = "weapon.hit",
               kick = 2.2, kick_seconds = 0.24, fov_punch = 2.0 },
    breaker = { shake = 0.12, shake_seconds = 0.12, hit_stop = 0, lines = 0, sound = false },
    ring = { shake = 0.15, shake_seconds = 0.15, hit_stop = 0.04, hit_stop_from = 0.5, lines = 0, sound = "weapon.clash",
             kick = 1.2, kick_seconds = 0.12 }, -- off steel: a short sharp jolt back, more than the hammer's into wood
    plank = { shake = 0.3, shake_seconds = 0.25, hit_stop = 0.07, hit_stop_from = 0.2, lines = 0.35, sound = "break.wood",
              kick = 0.6, kick_seconds = 0.18 },
    c4 = { shake = 1.0, shake_seconds = 0.8, hit_stop = 0.12, hit_stop_from = 0.1, lines = 0.9, lines_seconds = 0.45, flash = 40, flash_range = 14, sound = false,
           kick = 3.0, kick_seconds = 0.4, fov_punch = 4.0 },
  },
  -- What the hit lands on (Kees 2026-12-01: "hitting a cement wall giving out a little dust, it actually making contact
  -- and a mini bounce since hitting things that are hard actually give feedback"). hard: x the hit's force for the shake
  -- and hit-stop (a hard wall stops the blow, cardboard lets it through); dust: a puff of the material's dust off the
  -- face, along its normal (fx "hit_dust", size x force; 0 none), every hit, even one that breaks nothing; ping: a few
  -- sparks where steel meets something this hard (0..1); rebound: the share of the wind-up the swing bounces back off
  -- it (player.rebound, ENGINE: the mini bounce off a hard face). Each is for a blow that breaks nothing: what breaks takes the
  -- blow (`give` broken pieces = half of the hardness gone).
  materials = {
    concrete = { rebound = 0.35, hard = 1.5, dust = 1.0, ping = 0.35, dustColor = Vec(0.72, 0.71, 0.68) },
    stone = { rebound = 0.3, hard = 1.4, dust = 0.9, ping = 0.3, dustColor = Vec(0.66, 0.64, 0.6) },
    brick = { rebound = 0.25, hard = 1.3, dust = 0.9, ping = 0.2, dustColor = Vec(0.7, 0.45, 0.36) },
    steel = { rebound = 0.45, hard = 1.6, dust = 0, ping = 0 }, -- steel rings and sparks already (kind "ring")
    wood = { rebound = 0.1, hard = 0.9, dust = 0.35, ping = 0, dustColor = Vec(0.74, 0.62, 0.46) },
    glass = { rebound = 0, hard = 0.6, dust = 0, ping = 0 },
    cardboard = { rebound = 0, hard = 0.45, dust = 0.25, ping = 0, dustColor = Vec(0.62, 0.5, 0.36) },
  },
  give = 60,
}
-- Carrying a piece (carry.lua, CarryModule; Kees 2026-11-30): hold = where it sits in front of the body, live through
-- carry.tune: ahead (m from the body's middle to its near side), chestUp (m from the feet to its middle), chestFollow (0..1,
-- how much of the chest's bob in the walk and run it goes with: 1 keeps the arms still), guard (N·s: lighter bumps break
-- neither a held piece nor what it bumps; BUILD 2026-11-30, the plank that split out of the hands on the hut), holdStiff (1/s
-- it settles there), turnRate (rad/s it swings round when you turn), caughtAt (m pushed off before it drops). throw = the
-- hold-to-aim throw: speed min..max m/s over charge_s s of holding, up (the way up added to the facing), dots on the arc.
B.carry = {
  -- followMax: m/s its place may carry the piece along; a grip change jumps further than that and is not given to the
  -- piece as a speed (Kees 2026-12-06: pieces flew away when the grip changed)
  -- chestFollow 1 (Kees 2026-12-15 23:16: "when holding a piece the arms should not bend in when you walk ... static
  -- related to the body"): the piece goes with the chest, so the arms keep their pose. KHY_OPTION_CARRY_STILL=0: 0 (before).
  hold = { ahead = 0.28, chestUp = 1.12, chestFollow = (khy and khy.option and khy.option("carry_still") == "0") and 0 or 1, guard = 60, underUp = 0.15, holdStiff = 20, turnRate = 7, caughtAt = 0.3, followMax = 5,
           oneSide = 0.30, oneHandY = 0.80, oneAhead = 0.05 },
  -- One hand or two (carry.lua handsFor; Kees 2026-11-30): one if its thickest side a hand closes round is at most wrap m
  -- and its next side at most handSized m, and it is short (a brick) under oneHandKg (+ perStrength a strength point)
  -- or long (longFrom m, a lath, a pipe) under longKg; anything else in both arms. One hand: it hangs at the right side
  -- by its top edge (hold.oneSide m out, the palm at oneHandY m, oneAhead m ahead).
  grab = { wrap = 0.12, handSized = 0.3, oneHandKg = 20, perStrength = 1, longFrom = 0.8, longKg = 10 },
  -- The throw (Kees 2026-11-30 11:47, "a skill shot, like a grenade"): hold Throw. Let go before tap s: it is just let
  -- go (dropped). Held longer: a soft lob of lob m/s in front of you, then it charges over charge_s like a bow up to
  -- the fastest you can throw it: energy J (+ perStrength J a strength point) into its weight, v = sqrt(2E / kg).
  -- Never further than range m (on flat ground from where it is held), unless you have the Super throw skill
  -- (superRange). The charge ring round the crosshair fills as it charges (no sweet spot); the arc grows with it.
  -- up: how far up the throw goes for each metre forward. assist: m round the skip a throw is steered in (0 = off);
  -- overRim: m over its rim.
  -- energy 250 -> 400 J, range 5 -> 7 m (Kees 2026-12-06: "throws need more force" to clear the skip's rim);
  -- line: the arc drawn as a line (false: dots)
  throw = { tap = 0.05, lob = 2.0, charge_s = 1.2, energy = 400, perStrength = 25, range = 7, superRange = 25, line = true,
            up = 1.6, dots = 40, step = 0.04, assist = 0, overRim = 0.5, -- assist off (Kees 11:49: getting them in is the skill)
            -- Kees 2026-12-01 ("straighter the longer you hold"): aimed with Aim, the way up goes from `up` at a tap to
            -- upFull at a full charge, the camera's pitch added
            upFull = 0.35 },
  -- Place (Aim, then X to switch to place): no further than reach m from the body (a green box shows where)
  place = { reach = 2.2 },
  -- Kees 16 Dec 00:22, like CB's crate throw (carry.lua; KHY_OPTION_CB_THROW=0: the throw above): lands startM m ahead just
  -- past the tap, fullM m at a full charge after charge_s s, leaving at `angle` degrees
  cbThrow = { startM = 2, fullM = 5, charge_s = 0.6, angle = 42 },
  -- the pick-up ray from the camera through the crosshair: aimRay m long; a piece counts when the point it hit is within
  -- aimReach m of your body's middle (KHY_OPTION_AIM_RAY=old: 6 m, the piece's middle within 2.2 m of the chest)
  aimRay = 12, aimReach = 1.5,
  -- A dunk: a throw that comes down in the skip from at least `from` m (watched `watch` s); the words take turns
  dunk = { from = 2.0, watch = 4, show = 1.6, words = { "DUNK!", "SWISH!", "NOTHING BUT SKIP!", "FROM DOWNTOWN!" }, sound = "ui.toggle_on" },
}
-- Carrying slows you by load (M4c, carry_load.lua): a piece under `free` of your carry limit costs nothing; from there
-- the walk goes down evenly to `atLimit` x your speed with a piece at the limit. `ease` s to go to the new speed.
B.carryLoad = { free = 0.25, atLimit = 0.55, ease = 0.3 }
-- The wheelbarrow (wheelbarrow.lua, KD CartModule; Kees 2026-12-01 "a cart you push, with a ramp up to the skip, place
-- things into it"). One body: a tray (floor and four sides), two legs and a wheel. Sizes in m in its own space (z toward
-- the wheel, y up), as CartModule::Shape: the floor's middle floorY over the ground on its legs, the handles' ends (the
-- grips) gripX either side, gripY up, gripAt along. Pushed: Use by the grips (within reach m) takes them; they go to
-- handleUp m over your feet and handleAhead m ahead, the barrow turning toward where you face at most turn degrees a
-- second, its wheel on the ground; you walk at slow x your speed. Hold Fire to tip it: the grips go up to tipUp m.
-- Use again, Drop or Jump lets go.
-- The grips are the Synty SM_Prop_Wheelbarrow_01's own (G335, Kees n89 "the hands are not on the handles"): its grip
-- pieces' middles are 0.36 m either side, 0.835 m up and 1.47 m behind the model's origin (0.82 behind the cart's), read
-- from the FBX's vertices; at 0.55 up the drawn handles rose 0.3 m over the hands once lifted. Lifted to handleUp 1.0 the
-- legs come about 0.1 m off the ground.
-- Tipping (G304, the ramp into the pickup's bed): with those grips a tip to 1.5 m only leaned the tray 33-47 degrees and
-- the load lay against its upright front. The model's front leans out 0.29 m over its 0.25 m height (FBX), so frontLean
-- 0.29; tipped the tray is slick (tipFriction, the shake that empties it; 0.1 left the load resting on the leaned front
-- at full tip on Kees's PC, n103: that face slopes only ~19 degrees then), the grips go to tipUp 1.75 m and up to
-- tipReach m forward, so it turns over its wheel instead of rolling back off the tailgate.
B.cart = {
  shape = { tray = Vec(0.66, 0.03, 0.90), side = 0.34, wall = 0.025, floorY = 0.52, trayAhead = 0.0, wheelR = 0.19,
            wheelAhead = 0.62, legsX = 0.22, legsAt = -0.30, gripX = 0.36, gripY = 0.835, gripAt = -0.82, density = 300,
            friction = 0.8, frontLean = 0.29, tipFriction = 0.02 },
  -- G335: the hands' target at full tip stands handleAhead + tipReach = 1.0 m ahead of the feet and 1.75 m up, past an
  -- arm's reach from a standing shoulder (~0.65 m): the body must lean into it (engine, HARD). tipReach 0.15 (he steps
  -- up instead) brought the hands to 6-13 cm but 0 of 3 boards into the skip on the walkway's deck, where the deck's edge
  -- stops his feet (BUILD 8c2c8d126): back to 0.6.
  handleUp = 1.0, handleAhead = 0.42, tipUp = 1.75, tipReach = 0.6, turn = 180, slow = 0.8, reach = 1.1,
  -- The ramp beside the skip's long side: up to its rim (+ over m), a deck landing m along it and deckWide m out at the
  -- top, the slope width m wide rising slope m per m
  -- top. at = "end" (K5, Kees 2026-12-03): a plank walkway square out from the skip's short end instead: a deck endDeck m
  -- deep, gap m off the skip, boards `board` m wide `slit` apart, `plank` m thick; the skip's panel moves to its long side.
  -- landings (G344, Kees n89): the slope in flights with a flat landing and a 90 degree turn between each (0: one straight);
  -- turn: which way the flights turn at a landing, 1 = toward the end's outward side, -1 = the other way (site: away
  -- from the front fence, which the outward turn ran into). landingSize: each landing m square, room to turn the barrow
  -- with yourself behind it (a flight's width is too small: the feet walked off its side in the turn).
  ramp = { at = "end", over = 0.05, landing = 3.0, deckWide = 2.2, width = 1.3, slope = 0.42, color = Vec(0.42, 0.33, 0.24),
           endDeck = 2.0, landings = 1, landingSize = 2.6, turn = -1, lip = 0.35, gap = 0.03, board = 0.2, slit = 0.02, plank = 0.04 },
}
-- A tool this strong (power) breaks the wood round a steel fitting it hits instead of ringing off (tools.lua land)
B.heavyTool = 3
-- force 0..1 of a swing that landed: power share + the charge's force + what broke
function B.impactForce(t, rel, broken)
  local f = (0.25 + 0.15 * (t.power or 1)) * (rel and rel.force or 1) + math.min(0.3, (broken or 0) / 300)
  return math.max(0, math.min(1, f))
end
B.tools = {
  -- Kees 2026-12-06 12:20: "my normal hammer is now a claw hammer, so I can pull out nails ... you'll see the nails
  -- physically, but you can't pull them out because you got a basic hammer. If you got 10 bucks ... suddenly you have
  -- your claw hammer". The claw is the first buy; the basic hammer (below, made from it) is the starter.
  { id = "claw", name = "Claw hammer", model = "SM_Tool_Hammer_Claw", price = 10, power = 1,
    headMass = 0.57, headSpeed = 6.0, impulse = 800, radius = 0.22, push = 1, every = 0.6, hitAt = 0.35, reach = 1.6, stamina = 2,
    -- M3f (user 2026-12-04): a claw hammer comes down from over the shoulder (UAL2 Sword_Regular_C, the "top" blow),
    -- the right arm only (strikeMask: the head and legs keep walking), the body turned to what the crosshair is on.
    -- Sword_Attack: the fallback for a body without UAL2.
    steel = false, clip = { "Sword_Regular_C", "Sword_Attack" }, strikeMask = { "clavicle_r" }, grip = 0.12, shake = 0.0,
    pullsNails = "claw", -- alt fire: the claw on a nail (nails.lua, B.nails)
    low = true, restTilt = 110, -- at rest: the arm hanging, the head forward and down (Kees G124); the swing is the clip's, unchanged
    holster = { slot = "hip", swing = true, spring = 22, damping = 2.5, maxAngle = 40, out = 0.09, tiltOut = 10 },
    -- The charged swing (Kees 2026-11-28, khy/ChargedStrike.h): hold fire to wind up further, let go to strike. force,
    -- radius: shares of push and radius above; damage (force, x sweet_bonus in the sweet spot) of impulse. ESTIMATES by feel.
    charge = { max_s = 0.9, wind_back = 1, sweet = { 0.8, 1 }, sweet_over_s = 0.25, sweet_bonus = 1.5,
               force = { 0.6, 1.4 }, radius = { 0.8, 1.25 }, tap_s = 0.12 }, -- carrying, it hangs in the toolbelt on the right hip and swings like keys (Kees 2026-11-28); no holster: on the back
    about = "One hand, quick. Knocks planks loose, and its claw pulls nails (alt fire on a nail)." },
  { id = "sledge", name = "Sledgehammer", model = "SM_Tool_Hammer_Sledge", price = 150, power = 4, impact = "sledge",
    -- Kees 2026-11-25 ("underwhelming, almost like the regular hammer"): more force alone broke no more
    -- (151 bonds at 4x or 10x, the hit's area is what limits it), so the sledge reaches wider (radius 0.9 m)
    -- and throws what it frees (push 22 m/s; 16 often only split the planks): one hit opens a hole with pieces up to tens of kg (cloud,
    -- one hit each on the hut's back wall: the sledge freed 59 kg, biggest 19 kg; the claw 2 kg). smash: x the head's momentum.
    headMass = 4.5, headSpeed = 9.0, impulse = 20000, smash = 4, radius = 0.9, push = 22, every = 1.3, hitAt = 0.6, reach = 1.9, stamina = 6,
    steel = false, twoHands = true, grip = 0.3, support = 0.06, shake = 0.15,
    -- The charged swing (as the claw's): wind_extra / twist_extra: the wind-up goes that share further back, the
    -- shoulders that share further round, at a full charge.
    charge = { max_s = 1.3, wind_back = 1, sweet = { 0.8, 1 }, sweet_over_s = 0.3, sweet_bonus = 1.5,
               force = { 0.6, 1.5 }, radius = { 0.75, 1.3 }, tap_s = 0.12, wind_extra = 0, twist_extra = 0 },
    about = "Two hands, slow, about 4 times the claw hammer's blow: a hit bursts a wall open. Costs more stamina." },
  -- Kees 2026-11-26 (the mini demo): more tools, cheap to add. kind "breaker": hold fire, it hits where you
  -- aim every `every` s (no swing); kind "c4": fire sticks a charge where you aim (up to `charges`), alt
  -- fire sets them all off after a beep. steel = true: it cuts steel (the grinder); a hammer only rings off it.
  -- The breakers' and the grinder's numbers are ESTIMATES tuned by feel, not measured.
  -- Kees 2026-11-29: the crowbar pries whole planks off (pry.lua, alt fire), both hands on it (interactions.json grips).
  { id = "crowbar", name = "Crowbar", model = "SM_Tool_Crowbar_01", price = 60, power = 1, pries = true, -- alt fire: pry (pry.lua)
    headMass = 1.5, headSpeed = 5.0, impulse = 1400, radius = 0.35, push = 4, every = 0.8, hitAt = 0.5, reach = 1.7, stamina = 2,
    steel = false, twoHands = true, grip = 0.25, support = 0.06, shake = 0.05,
    about = "Two hands. Wedge it under a plank where it's nailed on and pry the whole plank off, nails and all." },
  -- Kees 2026-11-29 ("other fastenings"): the impact driver backs the roof's screws out (alt fire held on a screw,
  -- nails.lua); it is no hammer, so its blow is weak. Grip and rest numbers are ESTIMATES (look on the PC).
  { id = "driver", name = "Impact driver", model = "SM_Tool_Impact_Driver_01", price = 90, power = 0.5, pullsNails = "driver",
    headMass = 1.2, headSpeed = 3.0, impulse = 500, radius = 0.2, push = 1, every = 0.7, hitAt = 0.35, reach = 1.4, stamina = 1,
    steel = false, clip = "Sword_Attack", grip = 0.05, shake = 0.0, low = true, restTilt = 90,
    about = "One hand. Backs screws out (alt fire on a screw): the roof comes apart plank by plank." },
  -- K7 (Kees 2026-12-03): a vacuum cleaner, bought in the shop (Kees 2026-12-06: "about 40 dollars", after the claw's splinters annoy you): hold fire and the small pieces in front of its
  -- nozzle swirl in (vacuum.lua, B.vacuum); its bag holds about 20 kg; standing by the skip it empties, and pays.
  { id = "vacuum", name = "Site vacuum", model = "SM_Prop_Vacuum_01", price = 40, power = 0.2, kind = "vacuum",
    headMass = 1.0, headSpeed = 2.0, impulse = 150, radius = 0.3, push = 0.3, every = 0.5, hitAt = 0.3, reach = 1.4, stamina = 0,
    steel = false, twoHands = true, grip = 0.5, support = 0.3, shake = 0.0, low = true, restTilt = 150,
    about = "Hold the trigger: small pieces and dust in front of it swirl into the bag (up to 20 kg). Stand by the skip to empty it and get paid." },
  { id = "breaker", name = "Hand breaker", model = "SM_Tool_Concrete_Breaker_Hand_01", price = 300, power = 2, kind = "breaker",
    headMass = 1.0, headSpeed = 4.0, impulse = 2500, radius = 0.25, push = 2, every = 0.12, hitAt = 0, reach = 1.6, stamina = 0.6,
    steel = false, grip = 0.15, shake = 0.04, big = true,
    about = "Held like a gun: hold the trigger and it chips brick and concrete where you aim, a bite at a time." },
  { id = "jackhammer", name = "Jackhammer", model = "SM_Tool_Concrete_Breaker_Jackhammer_01", price = 600, power = 3, kind = "breaker",
    headMass = 3.0, headSpeed = 5.0, impulse = 7000, radius = 0.4, push = 3, every = 0.15, hitAt = 0, reach = 1.9, stamina = 1,
    steel = false, twoHands = true, grip = 0.3, support = 0.06, shake = 0.08,
    about = "The big one, both hands: hold fire and it pounds floors and slabs to rubble." },
  { id = "grinder", name = "Steel saw (grinder)", model = "SM_Tool_Angle_Grinder_01", price = 400, power = 1, kind = "breaker",
    headMass = 0.5, headSpeed = 3.0, impulse = 3000, radius = 0.15, push = 0, every = 0.25, hitAt = 0, reach = 1.5, stamina = 0.8,
    steel = true, grip = 0.1, shake = 0.02, big = true,
    about = "Cuts steel: hold the trigger on a post or a beam and it comes loose (brick or wood only slowly). Pick it up and sell it: steel pays best." },
  { id = "c4", name = "C4", model = "SM_Prop_C4_01", price = 800, power = 6, kind = "c4", charges = 4,
    headMass = 0.6, headSpeed = 0, impulse = 90000, radius = 2.0, push = 14, every = 0.5, hitAt = 0, reach = 2.0, stamina = 0,
    steel = false, grip = 0.05, shake = 0.5,
    about = "Fire sticks a charge where you aim (up to 4), alt fire sets them all off. Stand back." },
}

-- The basic hammer you start with (Kees 2026-12-06): the claw hammer's swing, no claw. Aimed at a nail it says the
-- claw hammer pulls it (nails.lua, B.nails.needClaw).
do
  local claw = B.tools[1]
  local hammer = {}
  for k, v in pairs(claw) do hammer[k] = v end
  hammer.id, hammer.name, hammer.model, hammer.price = "hammer", "Hammer", "SM_Item_Hammer_01", 0
  hammer.pullsNails, hammer.seesNails = nil, true
  hammer.about = "One hand, quick. Knocks planks loose. It can't pull nails: that takes a claw hammer."
  table.insert(B.tools, 2, hammer) -- (after the claw: B.tools[1] stays the claw for the tests)
end

-- Tools are physical (Kees 2026-12-06 15:43 and 16:08, G313/G314; scripts/loadout.lua): what you own hangs on the
-- base's tool wall, and you carry at most `belt` small tools on your belt and `back` big ones on your back (the
-- magnet is always on you and doesn't count). E on a tool on the wall takes it if there is room; E on the wall with a
-- tool in your hands hangs it back. `onBack`: the big tools (the rest go on the belt). Slots: where each is drawn,
-- m (right, up, forward) from the hips (belt) or the upper back (back), and turned `tilt` degrees from hanging
-- straight down. Editor: Game settings > loadout.
B.loadout = {
  belt = 4, back = 2,
  onBack = { sledge = true, vacuum = true, breaker = true, jackhammer = true },
  beltSlots = { { 0.19, -0.04, 0.06 }, { 0.17, -0.04, -0.10 }, { -0.19, -0.04, 0.08 }, { 0.0, -0.02, -0.17 } },
  backSlots = { { 0.10, 0.10, -0.17, 25 }, { -0.10, 0.10, -0.17, -25 } },
  scale = 1.0,
}

-- The shop (M7, scripts/shop.lua): every tool above with a price is for sale; these show greyed,
-- "coming later", so you can see what the game grows into. Change a name or the line about it here.
B.shopLater = {
  { name = "Excavator", about = "Drive it in and tear the whole house down (later)." },
}
-- How close (metres) you stand to the base's computer to use it, when the level's shop_computer has no range.
B.shopRange = 1.8

-- Strength makes every swing harder: power x (1 + strength / 20) (docs/SPEC.md).
B.strengthBonus = function(strength) return 1 + strength / 20 end
-- Speed makes swings come quicker: the wait x 1 / (1 + speed / 150).
B.speedBonus = function(speed) return 1 + speed / 150 end

-- The stats a new player starts with, and the stamina bar (50 + 5 per point).
-- A two-handed swing at a stance this close (m) and this square (degrees) to how you stand is swung from where you stand:
-- no step or turn between hits (BUILD 29: the sledge stepped and turned on its own between hits). 0 = always step.
B.swingStay = { stay = 0.4, turn = 25 }
-- carry.lua: a piece further than this (m, flat from the feet to its middle) is walked up to before it is picked up.
-- Loose props (Kees 2026-11-30: "every prop needs collision in its own shape and must be interactable and destructible"):
-- these level props are real physics objects (breakable.box with the model): their collision is the model's own shape
-- (its triangles voxelized into pieces), their weight its real volume x the material's density, they topple, break
-- by their material and can be picked up when light enough. `like` is the material it starts from; `shell` m makes it
-- hollow (a plastic cone is a 4 mm skin, not a block of plastic); `density` kg/m^3 overrides (a bin bag of rubbish).
-- Only props at yaw 0 or 180 (breakable.box has no turn yet: ENGINE ask); the others stay as they were.
B.props = {
  loose = {
    SM_Prop_Cone_01 = { like = "plastic", shell = 0.004 },
    SM_Prop_Sign_01 = { like = "plastic", shell = 0.004 },
    SM_Prop_Pallet_01 = { like = "wood" },
    SM_Prop_Sawhorse_01 = { like = "wood" },
    SM_Item_Clipboard_01 = { like = "plastic" },
    -- Kees 16 Dec 00:22: "the trash bag must not break like wood": it stays a fixed prop (not a breakable box) unless
    -- KHY_OPTION_BAG_LOOSE=1 (before)
    SM_Prop_TrashBag_01 = (khy and khy.option and khy.option("bag_loose") == "1") and { like = "cardboard", density = 150 } or nil,
    SM_Prop_Rubble_Concrete_02 = { like = "concrete" },
    SM_Prop_Rubble_Concrete_03 = { like = "concrete" },
    SM_Prop_Rubble_Concrete_01 = { like = "concrete" },
    SM_Prop_Barrier_Plastic_01 = { like = "plastic", shell = 0.005 },
    SM_Prop_TireStack_01 = { like = "plastic", density = 400 }, -- rubber tyres, hollow in the middle
  },
}
B.carryReach = 0.55
B.carryWalkUpTurnS = 2.2 -- s: a walk-up still turning (feet settling) this long takes the piece anyway (G599)
B.start = { money = 0, xp = 0, level = 1, strength = 10, speed = 10, stamina = 10 }
B.staminaMax = function(stamina) return 50 + 5 * stamina end
B.staminaRefill = 12 -- per second while you don't swing (1 s after the last swing)

-- Money (D-08, SPEC "Progression"): a delivered piece pays mass (kg) x its material's price ($/kg)
-- x a size bonus: the longest side from 0.3 m (x1) to 2 m (x3), bigger pays more. Dust (under 5 cm) pays nothing.
B.price = { wood = 0.30, brick = 0.20, concrete = 0.10, steel = 1.00, glass = 0.05, stone = 0.10, drywall = 0.08, roofing = 0.30, frame = 0.30, furniture = 0.30, appliance = 1.00 }
B.sizeBonus = function(longest) return 1 + 2 * math.max(0, math.min(1, (longest - 0.3) / 1.7)) end
B.dustSize = 0.05
-- K7 (Kees 2026-12-03): pieces lighter than this can't be picked up by hand, only vacuumed (vacuum.lua).
B.handMinKg = 0.1
-- The vacuum cleaner (vacuum.lua, K7). reach m in front of the nozzle, cone: cos of its half angle; pieces up to `size` m
-- long and `mass` kg; `pull` m/s toward the nozzle and `swirl` m/s round it (the vortex); within `mouth` m it is in the
-- bag; the bag holds `bag` kg; by the skip within `emptyNear` m it empties. ESTIMATES by feel.
B.vacuum = { reach = 2.6, cone = 0.6, size = 0.45, mass = 3.0, pull = 7.0, swirl = 2.5, mouth = 0.45, bag = 10, emptyNear = 1.6, every = 0.05 } -- bag kg: 10, upgrades 20, 30 (Kees 2026-12-06 12:41)
-- The job (scripts/job.lua, SPEC M9), phase 1: this much of the hut no longer standing (by volume).
B.jobDoneAt = 0.9
B.jobRecycledAt = 0.75 -- phase 2 (Kees 2026-12-14: "destroying and recycling, it's 2 phases"): this share of the house paid out at the skip or a yard bin, or swept up as dust, before the job is done (job.lua)
-- G431 (Kees 8 Dec 10:34 / 11:33): every house shows how much of it is down; medals at bronze 50%, silver 75%, gold 90%,
-- and gold counts as done (debris and lost pieces make 100% unreliable). Each house: its shared.structures key, its
-- name on the sign over it, the sign's height (m over its origin). Medals are saved per house (S.medals).
B.houses = {
  bannerSeconds = 3.5, -- how long the medal banner stays up top
  medals = { { at = 0.5, name = "Bronze", color = "#d08a4a" }, { at = 0.75, name = "Silver", color = "#d8dce4" },
             { at = 0.9, name = "Gold", color = "#ffd84a" } },
  -- tutorial (Kees 2026-12-15 23:16: "this is a tutorial level ... the medals will not count for that, and the hut
  -- either"): no medal banner or medal for it, its sign only says how much is destroyed and thrown away (job.lua).
  list = { { key = "hut", name = "The shed", signUp = 4.2, kind = "shed", tutorial = true },
           { key = "meteorHouse", name = "The house", signUp = 7.0, kind = "house", tutorial = true } },
}
-- G432 (townmap.lua, M or the notebook's button): the blueprint of the town. width/height dp of the drawing, margin m
-- round the buildings, maxParts drawn at most, range m from you a building may stand to be drawn; advice: what to bring, by a house's `kind` in B.houses.list (a villa is
-- sturdier and needs more than a row house). ESTIMATES: tune after you play.
B.townMap = { width = 720, height = 460, margin = 12, maxParts = 900, range = 150,
  advice = { shed = "Claw hammer, crowbar: thin planks and nails",
             house = "Sledge, crowbar, breaker: brick, beams, a roof",
             row = "Sledge, crowbar: brick walls, light roof beams",
             semi = "Sledge, crowbar, breaker: brick, a concrete floor, a bigger roof",
             villa = "Jackhammer, grinder, C4: concrete, steel, many rooms",
             default = "Sledge and crowbar to start" } }
-- What the skip pays for one piece, in whole cents ($0 for dust). skip.lua pays this; carry.lua offers no
-- pick-up for a piece that would pay $0.00 (a crumb or a 0.01 kg splinter).
B.payFor = function(mass, material, longest)
  if longest < B.dustSize then return 0 end
  local dollars = mass * (B.price[material] or B.price.stone) * B.sizeBonus(longest)
  return math.floor(dollars * 100 + 0.5) / 100
end
-- Prices (G317, Kees 2026-12-06 16:08 agreed: yard levels $500 to $40k, about $60k in all; vehicles $2k to $30k, they
-- "should cost a lot"). The 28 h pacing target earns about $128k (GDD section 8): tools $2,450 + yard $60k + vehicles
-- $55.5k = $118k, so the last vehicle or yard level lands near the 28 h mark. The yard (in-order worker's yard.lua,
-- level entities `yardlevel` / vehicle catalogue) reads these as "balance", like the bins read B.price. ESTIMATES.
B.yardLevels = {
  { level = 2, cost = 500, adds = "split bins: wood and metal pay apart" },
  { level = 3, cost = 1000, adds = "garage 2" },
  { level = 4, cost = 1500, adds = "tool shed slot 4, a second claw" },
  { level = 5, cost = 2000, adds = "split bins: stone and glass" },
  { level = 6, cost = 2500, adds = "garage 3" },
  { level = 7, cost = 3000, adds = "tool shed slot 5, second copies of the crowbar and sledge" },
  { level = 8, cost = 3500, adds = "garage 4" },
  { level = 9, cost = 6000, adds = "tool shed slot 6, the bins pay 10% more" },
  { level = 10, cost = 40000, adds = "auto sorter: drive in, tip, everything sorted and paid" },
}
-- The yard (yard.lua, levels/yard.level.json): `offset` is added to every position in that file (it sits past the
-- town, off the land, on its own ground); `townPickup` is where your pickup is parked on the town's road (pos, bed "w h d").
-- `pickup`: your drivable pickup (pickup.lua): the model, where it is parked and which way it faces, its open bed (bed m
-- long from the tail at `rear` m in the model's space, its floor's top `bedFloor` m up, sides `bedWall` m high,
-- `halfWidth` m), `door` (m ahead of the middle: where E gets in), `capacity` kg (the sign), `ramp` (the planks at the
-- tailgate: rising `slope` m per m, `width` m, each plank `plank` m wide, `gap` m off the tailgate, `over` m above it). `road`: the road's strips
-- from the town to the yard (from, to, width m); the pickup parks behind the town's road, clear of the skip's walkway.
-- `verge`: plain ground under the road and the yard (corners from, to; its top `top` m), so off the road you drive on
-- dirt, not off the world; `fallBack` m under it the pickup is put back where it was last on the road.
-- G451 parked vehicles: a vehicle nobody drives or drags that stands still (under `speed` m/s) for `seconds` goes to
-- sleep (vehicle.park): no wheels, engine or tyres stepped and not redrawn, so it costs nothing (phone). A hit, a push,
-- the barrow running up its ramp, a driver or the drawbar picked up wakes it by itself.
B.park = { seconds = 1.5, speed = 0.05 }
-- G449 a load in the bed: while you drive, what lies in the pickup's bed and the hitched aanhanger's rides as one load
-- (vehicle.load: no contacts, so a full bed costs what one body does, phone). It goes loose again when the bed leans
-- past `tip` degrees or a crash changes its speed faster than `jolt` m/s^2 (it spills), and when you get out (so you
-- can pick it up or tip it at the skip). on = false: the pieces ride loose, as before.
B.load = { on = true, tip = 25, jolt = 12 }
-- G439 speed bumps (drempels) on the road out of town 1 (speedbumps.lua; Kees 8 Dec 11:17: "the load bounces out, a
-- cargo cap as an upgrade"): `at` each bump's middle on the road, yaw the way you drive over it (degrees), width m
-- across. Two wedges `height` m high, `length` m long in all, `lift` m over the ground (on the road's tiles). Over
-- safeKmh a carried load is shaken loose: it jumps `kick` m/s up and lags `lag` m/s back, scaled from 0 at safeKmh to
-- all at fullKmh; what lands back in the bed rides as one load again after `settle` s. net: the cargo net at the yard's
-- repair bay (price $, offset m from the bay). ESTIMATES (tune after you play; the phone cost: tests/speedbumps.lua).
-- G426 the first morning at home (home.lua; Kees 8 Dec: "wake up in bed in first person, walk to the closet, walk out of
-- the house, start the first job"): the room `at` (far from the town, its own floor), size m, door x m from its middle,
-- the bed and wardrobe models (pack), the lamp's intensity, the wake shot's seconds (the ceiling, sitting up, looking),
-- the dark going out the door (fade s) and the lines. ESTIMATES (words, places).
B.home = { at = Vec(-300, 40, -300), size = Vec(5.5, 2.6, 4.5), doorX = 1.4, pack = "POLYGON_Town", bed = "SM_Prop_Bed_Single_01",
           wardrobe = "SM_Prop_Wardrobe_01", lamp = 8, eye = 1.62, fade = 0.6, seconds = { ceiling = 2.0, sitUp = 1.2, look = 1.0 },
           lines = { wake = "07:00. Your first day on the new job.", dress = "Work clothes first.", wardrobe = "Get dressed",
                     dressed = "Overalls on. Boots on. (Pick your look later.)", door = "Go to work" } }
-- G427 Leo shows you the yard (yard_intro.lua; LIST 13 Dec): at `level` (after the foreman left the first house) the first
-- time you are at the yard. Where he stands (m from where you come in: across, -, ahead), the way he faces (degrees from facing you), his
-- model and what he wears, the clips, how near you talk (reach m), the s a line stays, the call and the lines (the last
-- one hands you `helmet`). G661: givesPickup (Leo, not the foreman, gives you the pickup: you are taken to the yard
-- toYardSeconds after the foreman has gone), helmetLine/keysLine (the line that hands each over), pickupAt (m from Leo:
-- across, -, ahead) and pickupTurn, worn (its paint until the paint stand: rust-brown body, dull grey trim), leaveAt (m:
-- Leo goes once you are this far or drive off). ESTIMATES (words, colours).
B.yardIntro = { level = 2, givesPickup = true, toYardSeconds = 3, helmetLine = 5, keysLine = 6, pickupAt = Vec(4.0, 0, 0),
                pickupTurn = 0, worn = { main = Vec(0.45, 0.32, 0.24), secondary = Vec(0.36, 0.35, 0.33) }, leaveAt = 20, offset = Vec(0.4, 0, 2.6), turn = 0, model = "SK_Chr_Builder_Male_01", helmet = "SM_Chr_Attach_Helmet_01",
                wear = { { model = "SM_Chr_Attach_Helmet_01", bone = "head" }, { model = "SM_Chr_Attach_Beard_Grey_01", bone = "head" } },
                idleClips = { "Idle_Loop" }, talkClips = { "Idle_Talking_Loop", "Idle_Loop" }, reach = 2.8, lineSeconds = 5,
                call = "Hey, kid! Over here!",
                lines = { "Remember me? Leo, from your first house. Wisdom is not for sale... but this yard needs a boss.",
                          "We're short on staff. So it's yours to run.",
                          "Run it alone, or bring your friends along. Organize it however you want.",
                          "Sort the scrap into the bins, crush it, and it pays. The trucks are in the garages.",
                          "Oh, and here's your helmet. I forgot to give you that.",
                          "And these are the keys to that old pickup. It has seen better days... fix it up as you go. You'll be at this a long time: our gift to you.",
                          "The wheelbarrow's already on it. Grab your tools at the base and go knock down your first house. See you, kid." } }
-- G444 the mini loader's bucket (miniloader.lua): size (across, wall height, depth m), plate thickness, colour; how far
-- ahead of the loader's middle it is (aheadStandIn: on the pickup's body standing in; 1.7 sat in the loader's own nose
-- and held it still, BUILD 13 Dec); how low and high the arms take
-- its floor's underside (m over the ground: low -0.05 leaves its top flush with the ground so rubble slides in, high
-- clears the container's sides at about 2.4 m), raiseSeconds bottom to top; the curl (degrees): scoop on the ground (the
-- lip a little down), hold while carrying, dump at the top with fire held, curlSpeed deg/s; tip: past this the load falls
-- out; scoopUnder (arm 0..1) and scoopEvery s for scooping. ESTIMATES.
-- G445 the mini digger (town 1, level 1's part; the big excavator is level 3): driven as the fleet's trucks (fleet.lua),
-- on tracks (vehicle.spawn tracks: B.certificates.vehicles["Mini digger"]). Its tools (minidigger.lua): fire held works
-- the tool, aim switches it. tip: where the arm's end is at rest, m in its own axes (right, up, forward); each tool:
-- model, every s between strikes, reach m from the tip along `down` degrees below forward, radius, impulse, push (as a
-- hand tool's breakable.blast), swing degrees (the bucket's curl, the breaker's tilt), jab m (the breaker's chisel goes
-- in and out), turn degrees about its own up (if the model faces the wrong way). ESTIMATES: tune on the PC film.
B.miniDigger = { kind = "Mini digger", tip = Vec(0, 1.0, 2.7), order = { "bucket", "breaker" },
                 tools = {
                   bucket = { name = "Bucket", model = "SM_Veh_Excavator_02_Bucket_01", every = 1.1, reach = 1.8, down = 30,
                              radius = 0.7, impulse = 26000, push = 5, swing = 110, turn = 0 },
                   breaker = { name = "Breaker", model = "SK_Veh_Excavator_02_Breaker_01", every = 0.18, reach = 1.9, down = 25,
                               radius = 0.35, impulse = 9000, push = 2, swing = 65, jab = 0.22, turn = 0 },
                 } }
-- G445 rest: the level 3 excavator (Synty SK_Veh_Excavator_01, 10.5 m arm and all, 3.5 m wide): the mini digger's tools
-- bigger, and three more. kind: what a tool does (minidigger.lua): bucket, breaker, ripper (rake m of bites `step` apart,
-- down the face from where the tooth hooked in), bore (the auger and the drill: in where it touched, `depth` m deeper each
-- bite up to `deepest`, the tool shown `show` m in, `turns` a second); scale: the tool model's size (the mini digger's
-- attachments are its kit's, made for a 1.2 m wide machine). level: the yard's level that sells it (the catalogue's
-- garage bays come in a later round). The ripper and the drill have no model in POLYGON_Construction: they borrow the
-- breaker's (a single shank) until one is made. ESTIMATES: tune on the PC film.
B.excavator = { kind = "Excavator", level = 3, tip = Vec(0, 1.8, 6.2), fxScale = 1.8,
                order = { "bucket", "ripper", "breaker", "auger", "drill" },
                tools = {
                  bucket = { name = "Bucket", model = "SM_Veh_Excavator_01_Bucket_02", every = 1.6, reach = 3.2, down = 30,
                             radius = 1.4, impulse = 90000, push = 6, swing = 110, turn = 0 },
                  ripper = { kind = "ripper", name = "Ripper", model = "SK_Veh_Excavator_02_Breaker_01", scale = 2.4, every = 1.4,
                             reach = 3.0, down = 20, rake = 2.0, step = 0.4, radius = 0.45, impulse = 40000, push = 3, swing = 45, turn = 0 },
                  breaker = { name = "Breaker", model = "SK_Veh_Excavator_02_Breaker_01", scale = 2.4, every = 0.22, reach = 3.2, down = 25,
                              radius = 0.6, impulse = 30000, push = 2, swing = 65, jab = 0.45, turn = 0 },
                  auger = { kind = "bore", name = "Auger", model = "SK_Veh_Excavator_02_Auger_01", scale = 2.2, every = 0.5, reach = 3.4,
                            down = 35, depth = 0.25, deepest = 2.0, show = 1.2, turns = 1.5, radius = 0.45, impulse = 22000, push = 1, turn = 0 },
                  drill = { kind = "bore", name = "Rock drill", model = "SK_Veh_Excavator_02_Breaker_01", scale = 1.6, every = 0.2, reach = 3.2,
                            down = 10, depth = 0.12, deepest = 2.4, show = 0.8, turns = 6, radius = 0.18, impulse = 14000, push = 0.5, turn = 0 },
                } }
-- every digger minidigger.lua runs
B.diggers = { B.miniDigger, B.excavator }
-- G446 the roller (design: "drive it over a wooden house and it is flat in one go"): driven as the fleet's trucks, on
-- undrawn wheels under its drum and back wheels (vehicle.spawn tracks). roller.lua: while it rolls forward faster than
-- minSpeed m/s, every `every` s it looks `reach` m ahead of its front end (`ahead` m from its middle) at each of
-- `heights` m, across `width` m (`across` looks); what it meets that is one of `crushes` (a material family) takes a blast
-- (radius, impulse, push): the walls go under the drum and what they held comes down. ESTIMATES: tune on the PC film.
-- house: the test's wooden house (roller.lua shared.roller.woodenHouse): m, its boards' chunk m.
B.roller = { kind = "Roller", ahead = 2.9, reach = 1.4, width = 2.6, across = 4, heights = { 0.15, 0.4, 1.2, 2.0, 2.8 }, keep = 1.0,
             minSpeed = 0.3, every = 0.15, radius = 0.6, impulse = 40000, push = 1.5, crushes = { wood = true },
             house = { width = 6.0, depth = 5.0, height = 2.6, wall = 0.12, panel = 1.0, roof = 0.08, chunk = 0.4 } }
B.miniLoader = { kind = "Mini loader", size = Vec(1.7, 0.6, 0.8), thick = 0.06, color = Vec(0.95, 0.72, 0.1), ahead = 2.4,
                 aheadStandIn = 3.3, low = -0.05, high = 2.9, raiseSeconds = 2.2, scoop = 2, hold = -8, dump = 60,
                 curlSpeed = 70, tip = 40, scoopUnder = 0.15, scoopEvery = 0.2 }
-- G447 the level 3 wheel loader and bulldozer (miniloader.lua runs every machine in B.loaders the same way; level: the
-- yard's level that sells it, the catalogue's garage bays come in a later round). The wheel loader: the mini loader's
-- bucket, bigger and higher, `capacity` kg when the catalogue has no row for it. The bulldozer: its "bucket" is the
-- blade, wide, low and shallow, scoops = false (nothing rides in it: it shoves), fire lifts it up to `high` m, aim lowers.
-- The bucket and the blade are drawn as plain boxes until the kit's SM_Veh_Loader_01_Bucket is hung on the arms (a later
-- round). ESTIMATES from the kit's bounds: tune on the PC film.
B.wheelLoader = { kind = "Wheel loader", level = 3, size = Vec(2.8, 0.9, 1.3), thick = 0.08, color = Vec(0.95, 0.72, 0.1),
                  ahead = 5.0, aheadStandIn = 3.6, low = -0.05, high = 3.8, raiseSeconds = 3.0, scoop = 2, hold = -8, dump = 60,
                  curlSpeed = 60, tip = 40, scoopUnder = 0.15, scoopEvery = 0.2, capacity = 3000 }
B.bulldozer = { kind = "Bulldozer", level = 3, size = Vec(4.0, 1.3, 0.35), thick = 0.12, color = Vec(0.95, 0.72, 0.1),
                ahead = 4.2, aheadStandIn = 3.6, low = 0.0, high = 0.8, raiseSeconds = 1.5, scoop = 0, hold = 0, dump = 0,
                curlSpeed = 30, tip = 80, scoopUnder = 0.15, scoopEvery = 0.2, scoops = false }
-- every machine miniloader.lua runs
B.loaders = { B.miniLoader, B.wheelLoader, B.bulldozer }
-- on = false until the phone physics cost is measured (G439 ships only at <= 2 ms there); KHY_OPTION_SPEED_BUMPS=1 turns them on.
-- (G439, BUILD a96545f02: the pickup tops out near 63 km/h, so at fullKmh 70 no bump ever gave the whole kick: full at 60)
B.speedBumps = { on = false, height = 0.08, length = 0.9, lift = 0.05, safeKmh = 30, fullKmh = 60, kick = 3.5, lag = 4, settle = 1.0,
                 color = Vec(0.92, 0.75, 0.1),
                 at = { { pos = Vec(262, 0, 14), yaw = 90, width = 8 }, { pos = Vec(284, 0, 52), yaw = 0, width = 8 } },
                 net = { price = 250, offset = Vec(-3.0, 1.0, 1.2) } }
-- G448 your company's colours (Kees 8 Dec 11:42: "3 colours plus basic decals, no big system"): the scheme painted on
-- your pickup and aanhanger (vehicle.paint on the paint slots model_cuts.json cuts: the pickup's body = main, its
-- bumpers, sills and roof bar = secondary; the aanhanger's sides = main, its rims and frame = secondary). `paint` the
-- scheme a new game starts with ("own": the models' own colours); the paint stand at the yard (the "paintshop" in
-- levels/yard.level.json) goes to the next scheme for `cost` $ (ESTIMATE). Each scheme: key, name, main, secondary,
-- tertiary (a model without that slot keeps its own), decal (a picture; none yet).
B.company = { paint = "own", cost = 0,
              schemes = {
                { key = "own", name = "Factory colours" },
                { key = "kreative", name = "Kreative orange", main = Vec(0.93, 0.42, 0.06), secondary = Vec(0.12, 0.12, 0.13) },
                { key = "site", name = "Site yellow", main = Vec(0.95, 0.74, 0.08), secondary = Vec(0.16, 0.16, 0.17) },
                { key = "blue", name = "Company blue", main = Vec(0.12, 0.3, 0.78), secondary = Vec(0.92, 0.92, 0.9) },
                { key = "white", name = "Plain white", main = Vec(0.9, 0.9, 0.88), secondary = Vec(0.32, 0.33, 0.35) },
              } }
B.yard = { offset = Vec(300, 0, 180), townPickup = { pos = Vec(184, 0, 9), bed = Vec(2, 0.2, 3) },
           pickup = { model = "SK_Veh_Pickup_01", pos = Vec(184, 0, 7.8), yaw = 90, -- on the town road at the kerb (Kees 13 Dec)
                      bed = 2.2, rear = -3.3, bedFloor = 0.95,
                      bedWall = 0.4, halfWidth = 1.05, door = 0.3, capacity = 500, mass = 1800,
                      -- Kees 16 Dec 00:22 (pickup.lua, KHY_OPTION_TRUCK_CB): get in within `reach` m of its box (front m
                      -- ahead of its middle) looking within lookDeg of it; set back on its wheels after flipS s on its side;
                      -- arcadeGrip (1/s): CB's no-slide, no-spin handling (the engine option from the CB final patch)
                      front = 2.2, reach = 1.5, lookDeg = 60, flipS = 2.0, arcadeGrip = 12,
                      ramp = { slope = 0.42, width = 1.2, plank = 0.32, gap = 0.05, over = 0.02 },
                      -- the chase camera while driving (Kees via coordinator 9 Dec: the cab took a third of the view,
                      -- driving games show about a fifth): m behind, m over the seat
                      camera = { distance = 7.0, height = 2.0 } },
           -- The aanhanger (G435, Kees 2026-12-08 11:33/11:42: your first unlock, after the pickup; bought more than once,
           -- each one a debris loader or a vehicle loader). The flat Synty trailer made a debris loader: its ramps stowed
           -- (hide), sides drawn round its deck (bedColor) so a load lies in it. It hitches to the pickup's tow ball (the
           -- "hitch" shapes in the editor's Interactions, each model's own space). cost $, capacity kg, mass kg; bed m
           -- from its back, bedFloor its deck's top, bedWall its sides' height, bedWidth inside them; halfWidth/rear (m from
           -- its origin, the drawbar's tip) for what counts as in it. Sizes from SK_Veh_Trailer_01 (body 6.5 m long with
           -- its drawbar, 0.2..0.89 m high, cloud n118); cost and capacity ESTIMATES (tune after you play).
           trailer = { model = "SK_Veh_Trailer_01", kind = "debris", cost = 600, capacity = 350, mass = 450, bed = 4.4,
                       bedFloor = 0.86, bedWall = 0.45, bedWidth = 2.1, bedColor = Vec(0.6, 0.62, 0.64), bedRim = Vec(0.78, 0.8, 0.82),
                       bedSkirt = 0.16, hide = { "Ramp" },
                       -- its ramp (G490, Kees 8 Dec 19:31 "always give it a ramp", for the barrow and vehicles): a board
                       -- stowed under the deck that slides out and down while the tailgate folds onto it. length/width/
                       -- thick m, time s to come down, its colour
                       ramp = { length = 2.6, width = 1.7, thick = 0.06, time = 1.6, color = Vec(0.42, 0.43, 0.45) },
                       -- walked by its drawbar (G488): the hands' place (m ahead, m up), the pull's spring (Hz), how near
                       -- the tow ball E couples (m), how far behind it may fall before you let go (m)
                       drag = { ahead = 0.9, height = 0.75, strength = 3, couple = 0.8, slip = 2.5 },
                       halfWidth = 1.05, rear = -6.4, behind = 1.0,
                       -- The line you buy up (G491, Kees 8 Dec 19:31: "first small with a ramp, then bigger with a ramp,
                       -- then the automatic topple"): the first buy is line[1], each upgrade at its side the next. Each
                       -- size changes only what it names (the rest as above, the big one); small is the same model drawn
                       -- smaller (scale) with every size in it scaled. cost/capacity ESTIMATES (tune after you play).
                       -- kipper: soon = true until its bed tips (not sold yet).
                       line = { "small", "big", "kipper" },
                       sizes = {
                         small = { name = "small aanhanger", scale = 0.7, cost = 350, capacity = 200, mass = 250, bed = 3.08,
                                   bedFloor = 0.6, bedWall = 0.36, bedWidth = 1.47, halfWidth = 0.74, rear = -4.48,
                                   ramp = { length = 1.8, width = 1.2, thick = 0.05, time = 1.4, color = Vec(0.42, 0.43, 0.45) },
                                   drag = { ahead = 0.9, height = 0.55, strength = 3, couple = 0.8, slip = 2.5 } },
                         big = { name = "big aanhanger", cost = 600 },
                         kipper = { name = "kipper", cost = 1400, capacity = 500, tip = true, soon = true },
                       } },
           -- G353: the Synty road tiles down the middle of each road strip (pickup.lua), the strip round them a light verge
           roadTiles = { model = "SM_Env_Road_01", width = 5, lift = 0.03, color = Vec(0.62, 0.62, 0.64) },
           road = { { from = Vec(180, 0, 14), to = Vec(232, 0, 14), width = 6 }, { from = Vec(232, 0, 14), to = Vec(284, 0, 14), width = 8 }, { from = Vec(284, 0, 14), to = Vec(284, 0, 86), width = 8 } },
           verge = { from = Vec(198, 0, -20), to = Vec(370, 0, 150), top = -0.35, fallBack = 15 } }
-- G438 (Kees 8 Dec 11:17: "no fuel: you look after your vehicle; drive into the lake or wreck it and you restore it at
-- the yard"): a pond beside the road to the yard, dug into the verge: lo..hi on the ground, its floor `depth` m under
-- the verge's top, the water `below` m under it, a ramp `ramp` m long down into it from the road side (-z).
B.yard.pond = { lo = Vec(243, 0, 22), hi = Vec(257, 0, 36), depth = 1.8, below = 0.3, ramp = 6 }
-- G711: the same pond in town 1 (the old road's pond above lies under its ground; KHY_OPTION_TOWN_LAYOUT=old keeps it):
-- beside the yard avenue on its +x side, 30 m past its drempel toward the yard (town 1's own space, x across, z along:
-- levels/town1.layout.json; the avenue is x 446..454), its ramp down from the -z side as before (town1.lua)
B.yard.town1Pond = { lo = { 464, 586 }, hi = { 478, 600 }, depth = 1.8, below = 0.3, ramp = 6 }
-- Vehicle damage on your pickup (engine vehicle.damage: crashes dent it and bend wheels, health scales its power, a
-- drowned engine has none; KHY_VEHICLE_DENTS stays off, G598). toughness divides each hit; wade m of water over its
-- middle before it drowns. The yard's repair bay (levels/yard.level.json "repair"): E mends it for `perHealth` $ per
-- whole health (a drowned engine at least `drowned` $); from further than `reach` m it is towed in first for `tow` $.
-- ESTIMATES (tune after you play).
B.care = { on = not (khy and khy.option and khy.option("care") == "0"), toughness = 1.5, wade = 0.6, perHealth = 400, drowned = 150, tow = 100, reach = 14 }
B.vehicles = {
  { kind = "pickup", cost = 0, capacity = 500, about = "starter, stands in garage 1" },
  { kind = "flatbed", cost = 2000, capacity = 900 },
  { kind = "small_tipper", cost = 8000, capacity = 1500, tips = true },
  { kind = "mini_loader", cost = 5000, capacity = 400, about = "scoops rubble, tips it into a container (G444)" },
  { kind = "container_truck", cost = 12000, capacity = 1800, about = "unlocks after B.containerTruck.hauls hauls (G436)" },
  { kind = "mini_excavator", cost = 15000, capacity = 0, about = "digs and grabs; no bed" },
  { kind = "semi_tipper", cost = 30000, capacity = 3000, tips = true },
}
-- G537 vehicle certificates (Kees voice note 10 Dec 17:34): before you can buy a vehicle at the yard's computer you get
-- its certificate, a short tutorial in it (under `minutes`, as often as you like): drive through the gates, then its
-- utility (now: carry a crate in the bed to a spot without losing it; tip / arm steps come when those vehicles drive,
-- G443-G445), then a test (park in the bay). Until then the computer shows it black and turning, named "???".
-- Equipment (tools) needs no certificate, nor a vehicle that costs nothing (the starter pickup).
-- course: where it runs, m from the yard's "certcourse" entity (levels/yard.level.json), facing +x; gates/crateTo/bay
-- points and how near counts (reach m); bayYaw degrees it must face within `bayTurn`, standing (under `still` m/s).
-- vehicles: by the yard catalogue's kind: `model` to drive (else `standIn`, the pickup), `bed`/`bedFloor`/`rear` where
-- the crate goes (the pickup's when left out), the three steps' words. ESTIMATES (tune after you play).
-- G437 (fleet.lua): a truck bought at the yard is a real vehicle you drive, beside the pickup. halfWidth/door: m beside
-- and ahead of its middle where you get in and out (the pickup's when left out); camera: the chase camera while driving
-- (the pickup's when left out); standIn: the body a truck whose own model doesn't drive yet borrows. ESTIMATES.
B.fleet = { halfWidth = 1.25, door = 1.6, standIn = "SK_Veh_Pickup_01" }
-- G436 the container (hook-lift) truck (LIST 13 Dec: "an unlock after about 20-50 pickup hauls, 1-2 t, its own ramp so
-- the wheelbarrow rolls in, unload at the yard"; container.lua). hauls: pickup loads paid out at the yard's bins before
-- the yard's computer offers it (until then a dark silhouette, no price, "N more hauls"); payouts less than `gap` s
-- apart are one haul. Its container's size is B.certificates.vehicles["Container truck"] (bed m long from rear m behind
-- its middle, floor and wall m up). ramp: like the pickup's planks, laid at the container's back while it stands still;
-- dump: m behind the ramp's foot where E "Unload" at the yard puts the load down. ESTIMATES (tune after you play).
B.containerTruck = { kind = "Container truck", hauls = 20, gap = 90, dump = 2.0, reach = 2.4,
                     -- ramp: up to the tailgate's top (the bed has a tailgate, as the pickup's: the barrow stops at its
                     -- edge and tips over it, BUILD 13 Dec: rolled at the floor's height it stuck against it)
                     ramp = { slope = 0.36, width = 1.4, plank = 0.42, gap = 0.05, over = 0.02, toTop = true,
                              lip = 0.4 } } -- m of boards on over the tailgate (the wheel stops over the container)
B.certificates = {
  minutes = 5, standIn = "SK_Veh_Pickup_01", crate = Vec(0.6, 0.59, 0.6), crateKg = 40, crateModel = "POLYGON_Construction/SM_Prop_Crate_01", still = 0.4, turnSwing = 30, noteSeconds = 3.5, turnTime = 4,
  course = { gates = { Vec(8, 0, 0), Vec(16, 0, 3), Vec(24, 0, 0) }, reach = 3.0, crateTo = Vec(34, 0, 0), crateReach = 4.0,
             bay = Vec(42, 0, 0), bayReach = 1.6, bayYaw = 90, bayTurn = 20 },
  steps = { "Drive through the three gates", "Carry the crate in the bed to the orange square", "Park in the bay and stop" },
  vehicles = {
    Flatbed = { model = "SK_Veh_Truck_01", about = "A flat bed for long loads: beams, pipes, a whole wall panel." },
    -- (G305: the tippers' beds, m: bed long at the back, its floor's top, its walls, inside width; trayPart: the model's
    -- parts named with it turn with the tray (the engine logs the part names when none or all match); tail: m from the
    -- truck's origin to its tail, where E tips it. ESTIMATES from the yard entries (bed 2.2 x 3.5 and 2.5 x 7): tune on the
    -- PC. The tilt and its speed are the yard level's vehicle entry's (tilt 90 = a full quarter turn, Kees 14 Dec; tiltSpeed 20), edited in the editor.)
    -- (G305, 18d740028: SK_Veh_Truck_01_DumpTray_01 has no wheel parts, so the pickup stood in and its bed never showed
    -- the tilt. Now the truck drives (SK_Veh_Truck_01, six wheels as the container truck) with the dump tray drawn on it
    -- as its look; lookTips: the look turns up with the tray about the hinge at the bed's back, `tail` m behind the
    -- truck's origin and `bedFloor` m up. ESTIMATES: tune on the PC.)
    -- (G305, BUILD c9a3839a9: the tray stood crosswise and too big. fleet.lua now seats it by sockets: the truck's
    -- "tray_mount" and the tray's "tray_hinge" shapes (interactions.json, the editor), else from the models' bounds:
    -- lookFill = the share of the truck's length the drawn tray takes (a tipper's bed is about two thirds of it; the
    -- engine's bed and width follow the drawn tray), lookFront = "+x"/"-x"/"+z"/"-z" names the tray's front axis if
    -- the guess (the end away from its origin) is wrong, lookScale fixes its size outright.)
    ["Small tipper"] = { model = "SK_Veh_Truck_01", look = "SK_Veh_Truck_01_DumpTray_01", lookTurn = 0, lookTips = true, lookFill = 0.66,
                         about = "Tips its load into the bin by itself.",
                         bed = 3.5, bedFloor = 1.2, bedWall = 0.6, bedWidth = 2.2, trayPart = "Tray", tail = 3.2 },
    ["Semi tipper"] = { model = "SK_Veh_Truck_01_DumpTray_02", about = "The big one: a whole house of rubble in one run.",
                        bed = 7.0, bedFloor = 1.3, bedWall = 0.8, bedWidth = 2.5, trayPart = "Tray", tail = 5.0 },
    -- (G447: level 3; ESTIMATES from the kit's bounds: the loader 9.4 m long and 2.8 m wide on its four wheels, the
    -- bulldozer 8.6 m by 4.5 m on tracks: tune on the PC)
    ["Wheel loader"] = { model = "SK_Veh_Loader_01", mass = 15000, steer = 35, torque = 5000,
                         about = "Level 3: a 3 t bucket on big wheels: scoop a whole room of rubble, tip it into the semi." },
    Bulldozer = { model = "SK_Veh_Bulldozer_01", tracks = { back = -3.0, front = 2.6, gauge = 3.4, radius = 0.55 }, mass = 25000,
                  steer = 30, torque = 9000, about = "Level 3: a blade on tracks: shove rubble heaps and what is left standing." },
    ["Mini loader"] = { model = "SK_Veh_Mini_Loader_01", about = "A bucket on two arms: scoop the rubble, tip it into the container." },
    -- (G445: on tracks, vehicle.spawn's tracks: back/front m along it, gauge between them, radius of the end rollers;
    -- ESTIMATES from the kit's bounds, 4 m long arm and all, 1.18 m wide: tune on the PC)
    -- (G446: its drum and back wheels as undrawn wheels, tracks; ESTIMATES from the kit's 6.5 x 3.7 m: tune on the PC)
    Roller = { model = "SK_Veh_Roller_01", tracks = { back = -3.0, front = 2.8, gauge = 2.8, radius = 0.75 }, mass = 8000, steer = 35,
               torque = 2500, about = "Heavy: drive it over a wooden house and the house is flat." },
    -- (G445 rest: the level 3 excavator; ESTIMATES from the kit's bounds, 3.5 m wide, tracks under the 4.5 m cab body:
    -- tune on the PC)
    Excavator = { model = "SK_Veh_Excavator_01", tracks = { back = -3.2, front = 1.9, gauge = 2.7, radius = 0.5 }, mass = 20000,
                  steer = 30, torque = 7000, about = "Level 3: bucket, ripper, breaker, auger and rock drill on a 20 t machine." },
    ["Mini digger"] = { model = "SK_Veh_Excavator_02", tracks = { back = -0.8, front = 0.95, gauge = 0.9, radius = 0.22 },
                        mass = 1800, steer = 45, torque = 600,
                        about = "On tracks: its bucket digs into a wall, its breaker smashes brick and slabs." },
    -- (look: SK_Veh_Truck_01_DumpsterTray is the hook-lift and container only, no wheels: drawn on the plain truck,
    -- which drives on its six wheels; lookTurn degrees if it doesn't line up; bedColor only without the look's art)
    ["Container truck"] = { model = "SK_Veh_Truck_01", look = "SK_Veh_Truck_01_DumpsterTray", lookTurn = 0,
                            bedColor = Vec(0.18, 0.42, 0.26), bedWidth = 2.1, bed = 4.2, rear = -3.9, bedFloor = 1.15, bedWall = 0.7,
                            halfWidth = 1.1, about = "A 1.8 t container on a hook-lift: the barrow rolls up its own ramp." },
  },
}
-- Any tool breaks any material (G319, Kees 2026-12-06 16:08), the wrong one slower: a light tool on steel or the
-- grinder on anything but steel bites offTool x its force; `hits` blows on one spot (within radius m, at most forget s
-- apart) that break nothing wear it, and the next blow there hits boost x as hard, at least `reach` m wide (a small
-- disc's bite reaches no bond between the wall's chunks). ESTIMATES by feel.
B.anyTool = { offTool = 0.35, hits = 5, boost = 4, reach = 0.3, radius = 0.15, forget = 6 }
-- Salvage (G318, Kees 2026-12-06 16:08): a piece taken off whole with a careful tool (its nails pulled with the claw, or
-- pried off with the crowbar) pays `bonus` x in the skip while it is still that one piece: at least `whole` of its
-- weight (broken up, it pays as scrap).
B.salvage = { bonus = 1.5, whole = 0.9, label = "salvaged" }
-- The carried-item line (G330, Kees 2026-12-06 22:15: "when you pick something up it shows what it is, the material, the
-- kind of debris and how many kg"): what each material is called as debris and which pile it goes on. The yard's own
-- sort map (shared.yard.binFor, levels/yard.level.json "sortmap") wins where it has the material. Names by shape:
-- longer than `longFrom` m and thin (`thinUnder` m) is a `long` name, else a `chunk` name. ESTIMATES (words).
B.debris = {
  longFrom = 0.9, thinUnder = 0.2,
  kinds = {
    wood = { kind = "timber", long = "Plank", chunk = "Wood offcut" }, frame = { kind = "timber", long = "Stud", chunk = "Wood offcut" },
    roofing = { kind = "timber", long = "Roof board", chunk = "Roof piece" }, furniture = { kind = "timber", long = "Board", chunk = "Furniture piece" },
    brick = { kind = "rubble", long = "Brick row", chunk = "Brick" }, concrete = { kind = "rubble", long = "Concrete beam", chunk = "Concrete chunk" },
    stone = { kind = "rubble", long = "Stone slab", chunk = "Stone" }, steel = { kind = "metal", long = "Steel bar", chunk = "Steel piece" },
    appliance = { kind = "metal", long = "Appliance part", chunk = "Appliance part" }, glass = { kind = "glass", long = "Glass pane", chunk = "Glass shard" },
    drywall = { kind = "plasterboard", long = "Plasterboard", chunk = "Plasterboard piece" }, plasterboard = { kind = "plasterboard", long = "Plasterboard", chunk = "Plasterboard piece" },
  },
}
-- XP: 1 per kg delivered (SPEC), plus 1 per 10 bonds broken (tools.lua's ToolHit).
B.xpPerKg = 1
B.xpPerBonds = 0.1 -- 1 XP per 10 bonds broken
-- Levels (SPEC): level n -> n + 1 takes 50 x n^1.5 XP; each level gives 3 points for strength, speed or stamina.
B.xpForLevel = function(n) return math.floor(50 * n ^ 1.5) end
B.pointsPerLevel = 3
B.maxLevel = 100
-- Speed makes you walk and run faster: x (1 + speed / 100), against the start's speed of 10.
B.walkBonus = function(speed) return (1 + speed / 100) / (1 + B.start.speed / 100) end

-- The blow from the head's momentum (D-46); `impulse` above is only the fallback for a tool without a head.
for _, t in ipairs(B.tools) do
  if t.headMass and t.headSpeed then t.impulse = t.headMass * t.headSpeed * B.impulsePerMomentum * (t.smash or 1) end
end

-- Kees 2026-11-28 (the release): how the site looks. A day and night clock with the site's light posts (level entities
-- "light_post") switching on at dusk, clouds, and the ground and the land round the site as a textured terrain
-- (look.lua). Every number is here or on the level's entities; nothing about it lives in the engine.
-- The site's lamps come on over this many real seconds from the Dusk event, not in one frame (BUILD 7 Dec: the ground's
-- brightness jumped 52 -> 93 the frame the clock reached sunset). 0 = at once, as before.
B.lampFade = { seconds = 25 }

B.look = {
  clock = { hour = 16.5, dayLength = 900,     -- the hour a game starts at; real seconds for a whole day (900 = 15 min)
            warmth = 0.45,                    -- how orange dawn and dusk are (1 = engine; BUILD 29: under an orange sun the warm textures went brown)
            nightSaturation = 0.45 },         -- colour left in deep night (1 = engine, none taken; G611: the grass stayed noon-green at night)
  weather = "partly_cloudy",                  -- engine weather (clear, partly_cloudy, overcast, ...): the clouds
  -- Kees 2026-11-29 ("a bit more of a cartoony look"): true = the flattened copies of the textures (color_toon.png
  -- next to each color file, made by tools/toon_textures.py: fewer colours, softer detail, stronger colour).
  toon = true,
  -- How flat (materials.stylize, by picture path; the most specific wins): soften = fine detail gone, levels = brightness
  -- steps, tint = the Synty colour each leans toward. Tuned against the Synty props in the same shot.
  stylize = {
    -- Patterns match the whole path the engine loads (absolute), so they start with *.
    ["*/textures/*"] = { strength = 1, soften = 0.9, levels = 4, step_softness = 0.3, saturation = 1.1, tint_amount = 0.3 },
    ["*/textures/*planks*"] = { strength = 1, soften = 0.8, levels = 4, step_softness = 0.3, saturation = 1.15,
                                     tint = Vec(0.70, 0.49, 0.31), tint_amount = 0.4 },
    ["*/textures/grass_ground/*"] = { strength = 1, soften = 0.9, levels = 3, saturation = 1.2, tint = Vec(0.45, 0.62, 0.28), tint_amount = 0.45 },
    ["*/textures/dirt_aerial_02/*"] = { strength = 1, soften = 0.95, levels = 3, saturation = 1.0, tint = Vec(0.72, 0.52, 0.34), tint_amount = 0.6 },
    -- the shed boards' broken faces and open sides (materials below): fresh sawn wood, light and warm
    ["*/textures/Wood089/*"] = { strength = 1, soften = 0.85, levels = 4, step_softness = 0.3, saturation = 1.0,
                                 tint = Vec(0.85, 0.72, 0.55), tint_amount = 0.25 },
    ["*/textures/tarred_gravel/*"] = { strength = 1, soften = 0.95, levels = 3, saturation = 0.9, tint = Vec(0.36, 0.37, 0.40), tint_amount = 0.5 },
  },
  -- The light in soft bands on the ground and what you break (shading.toon); the Synty props keep theirs.
  toonLight = { bands = 3, softness = 0.35, strength = 0.7, terrain = true, boxes = true, models = false },
  -- The land round the site: flat where the level is (plain, as a share of half the size), hills beyond.
  -- How far the camera draws, m (G492: the engine's 100 m cut the 400 m land's hills off mid-slope). The phone draws
  -- less (visual only: the same game, Kees 8 Dec 11:46).
  viewRange = 280, viewRangePhone = 170,
  terrain = { size = 400, resolution = 257, height = 22, seed = 7, plain = 0.34, rim = 0.4,
    -- Up to four layers (engine terrain; 1 grass, 2 rock on steep slopes, then dirt and asphalt). `texture` =
    -- a picture in the game's folder (e.g. a CC0 photo from ambientCG) repeated every `scale` m; without one the
    -- engine draws a ground pattern from the colour and the name.
    layers = {
      -- The pictures: CC0 (Poly Haven), downloaded into assets/textures/ (docs/CREDITS.md); missing, the pattern.
      { name = "grass", color = Vec(0.30, 0.46, 0.18), scale = 4 }, -- Kees 15 Dec 19:24: as Chaos Buddies draws its ground (engine pattern, its colours); the grass/cliff/dirt pictures looked olive and grey
      { name = "rock", color = Vec(0.46, 0.45, 0.43), scale = 8 },
      { name = "dirt", color = Vec(0.42, 0.36, 0.28), scale = 4 },
      { name = "asphalt", color = Vec(0.20, 0.20, 0.22), scale = 3, roughness = 0.85, texture = "assets/textures/tarred_gravel/color.jpg" },
    },
    -- Which of the level's ground boxes the terrain draws instead (painted with that layer; the box stays, unseen,
    -- for walking on and its sound). Others (paving, kerb) keep their colour.
    paint = { grass = 1, dirt = 3, asphalt = 4 },
    -- Kees 15 Dec 11:00 ("the grass in destruction is just a green colour ... use the terrain's grass texture"): with
    -- town 1 (the town unless KHY_OPTION_TOWN_LAYOUT=old) the land is made round town 1 instead, flat over the whole of it
    -- (its ground x -190..790, z -650..190), so its grass is this textured grass layer, not town1.lua's flat green box (that
    -- box stays, unseen, to walk and drive on). KHY_OPTION_TOWN1_LAND=0: the green box as before (the before picture).
    town1 = { pos = Vec(300, 0, -230), size = 2200, resolution = 513, plain = 0.64 },
    -- Kees 16 Dec 00:22 (look.lua, KHY_OPTION_KD_MOUNTAINS=0: off): CB's ridged mountains past the plain (CB scenery.lua:
    -- ridged, feature 70, roughness 0.55, rim 0.12), higher for KD's bigger land, and the PC's camera range out to them
    mountains = { height = 140, feature = 70, roughness = 0.55, rim = 0.12, viewRange = 900 },
    -- Grass blades on the grass layer (engine terrain.blades; colours linear 0..1, tuned to the grass picture's
    -- toon tint above). false: the bare painted ground.
    blades = { layer = "grass", density = 90, height = 0.28, heightSpread = 0.4, width = 0.05, bend = 0.55, tilt = 0.45,
      clumpSize = 1.4, clumpPull = 0.55, clumpHeight = 0.4, dry = 0.2, translucency = 0.4, wind = 1,
      -- radius 90 m, full density to 24 m then thinning (Kees 2026-12-06 23:05: "the grass is only a patch round the
      -- character", was 40 / 12)
      radius = 90, near = 24, rootColor = Vec(0.13, 0.20, 0.05), tipColor = Vec(0.42, 0.56, 0.17),
      dryColor = Vec(0.60, 0.52, 0.24), pushRadius = 0.6 },
  },
  -- The pictures on what you break (materials.define texture: the outer faces; broken faces show the colour), a
  -- repeat every `size` m. CC0 (Poly Haven, ambientCG) in assets/textures/; a missing file keeps the plain colour.
  materials = {
    wood = { texture = "assets/textures/brown_planks_04/color.jpg", size = 1.2 },
    steel = { texture = "assets/textures/metal_plate_02/color.jpg", size = 1.0 },
    concrete = { texture = "assets/textures/gravel_concrete_03/color.jpg", size = 2.0 },
    brick = { texture = "assets/textures/brick_wall_04/color.jpg", size = 1.5 },
    stone = { texture = "assets/textures/cliff_side/color.jpg", size = 2.0 },
    cardboard = { texture = "assets/textures/Cardboard001/color.png", size = 0.6 },
    -- The shed's materials (building.lua): the shed wears its Synty model outside; this picture is on its broken faces,
    -- the fresh wood or metal inside (they were flat colour, user 2026-12-04). tint: the picture's colour (shed_board's
    -- own colour is the dark shadow between boards, so the tint is given here). The house's roofing, frame and
    -- furniture are "like wood" and already take wood's picture.
    -- Wood089 (ambientCG): fine_grained_wood is a dark stain, (66, 48, 33) on average, and with this tint and the broken
    -- face's shade it came out near (56, 36, 20): the inside boards looked dark and rusty (BUILD's n76 film, 5 Dec).
    -- Wood089 is a plain grey-brown grain, (116, 100, 89), pulled toward fresh pine by its stylize line above.
    -- tint 1: without one a "like" material with its own colour paints the picture that colour (shed_board's is the
    -- near-black between boards).
    shed_board = { texture = "assets/textures/Wood089/color.png", size = 0.6, tint = { 1, 1, 1 } },
    cladding = { texture = "assets/textures/Wood089/color.png", size = 0.6, tint = { 1, 1, 1 } },
    sheet_steel = { texture = "assets/textures/metal_plate_02/color.jpg", size = 1.0 },
  },
  -- A light post's lamp, unless the entity says otherwise (props light_height, color "r g b", intensity, range).
  -- A light post: the tower model, its lamp heads per model (model space: x right, y up, z its front; pitch = degrees
  -- the lens looks down), a glowing lens on each head, the light `aim` m in front of the lens and `drop` m under it.
  -- intensity is the whole post's, shared by its heads. A model without heads gets one at `height`.
  -- [proven] SM_Prop_Floodlights_01's four lenses, measured off the FBX (grey lens faces, normal 0 -0.4 0.9): 0.26 x
  -- 0.16 m, centres x +-0.275, y 3.25 / 3.84, z 0.10 / 0.19, 24 degrees down. (SM_Prop_Light_Portable_01 is only the
  -- 1.2 m tripod; its lamp is another model, so the posts use the tower.)
  -- G611 [proven cloud]: at 24 the pool lit the ground to 115% of noon and the start slab to 60% (the night's exposure,
  -- 2.2, lifts the lamps too), so the grass and slab looked day-bright beside dark walls. At 6 the start view's slab,
  -- grass and walls all sit at 15-42% of noon and the pool under a post stays the brightest ground (CB uses 0.3, G603).
  post = { model = "SM_Prop_Floodlights_01", height = 3.6, color = Vec(1.0, 0.85, 0.62), intensity = 6, range = 20,
           shadows = false, inverseSquare = true, stand = Vec(1.4, 3.9, 3.4), glow = 6, aim = 0.6, drop = 0.2,
           lensOut = 0.012,
           heads = {
             SM_Prop_Floodlights_01 = {
               { pos = Vec(-0.277, 3.249, 0.099), pitch = 24 }, { pos = Vec(0.273, 3.249, 0.099), pitch = 24 },
               { pos = Vec(-0.278, 3.839, 0.192), pitch = 24 }, { pos = Vec(0.273, 3.839, 0.192), pitch = 24 },
             },
           } },
}

-- Kees 2026-11-29: the nails (scripts/nails.lua). The hut's planks are nailed to its posts, studs and beams
-- (hut.lua lists them); a nail head rides its plank's piece. The claw hammer's alt fire puts the claw on the nail under
-- the crosshair and pulls while you hold it, a bar like the swing's: let go in the sweet spot and the nail comes out at
-- once; elsewhere it comes out by the force, full force half of it (a second pull finishes it).
B.nails = {
  model = "models/nail.obj", tint = Vec(0.22, 0.23, 0.26), -- the game's own nail (or a pack's, e.g. "SM_Item_Nail_01")
  -- Kees 2026-11-29 ("where are the nails?"): life-size heads were lost on the boards. Dark steel, half again bigger
  -- than life (headScale), standing out a little (headOut, m, past where the hut puts them: a model hut's drawn faces sit
  -- 3 mm over its boards). The nail the claw or driver would take is marked (highlight).
  headScale = 1.6, headOut = 0.004,
  highlight = { color = Vec(1.0, 0.82, 0.2), ring = 26, label = true }, -- ring: dp across
  length = 0.06,      -- m, how far a nail comes out before it is free
  snap = 0.12,        -- m from where the crosshair lands that the claw finds a nail
  reach = 1.7,        -- m from the chest
  pull = { max_s = 0.8, sweet = { 0.72, 0.9 }, offSweet = 0.5, tilt = 40 }, -- s to full force; the bar's sweet band; full force off it pulls this share; degrees the hammer tips back
  -- While the hands work, the camera over the right shoulder: m back from the nail, to the side, up; s to blend. nil: off.
  focusCam = { back = 0.95, side = 1.15, up = 0.35, blend = 0.35 },
  stand = 0.6, approachMax = 1.5, -- m from the wall you stand to pull: a few steps there and a turn to face it first (at most s)
  -- The hammer itself is put on the nail (player.pin), the hand on its grip: clawPoint is the claw's slot on the model
  -- (SM_Tool_Hammer_Claw, measured off the FBX: the claw's tips reach (0, 0.12, 0.29), the head is at z 0.34), head
  -- up; handOnHandle: z of the hand's grip on the model (interactions.json "handle"); a hand that would be under
  -- startTilt: degrees the handle starts out from the wall (a claw goes under the head at an angle; flat on the wall the
  -- hand was 0.9 m from the shoulder, out of reach). You crouch when the hand would be over armReach m from a standing
  -- shoulder (shoulder m over the feet). pinSeconds: s the tool takes to go on the nail.
  clawPoint = Vec(0, 0.105, 0.305), handOnHandle = -0.04, startTilt = 60, shoulder = 1.4, armReach = 0.62, crouchHand = 0.6,
  -- highRoll: degrees the claw hammer rolls on its side for a nail highSpan m over the shoulder (from highFrom m): the wrist
  -- stays in its range (Kees 2026-11-30); 0 = always head up, as before
  highRoll = 75, highFrom = 0.05, highSpan = 0.4,
  reverseGrip = true, -- the hand turns round the handle for the claw (Kees: "using the back of the hammer you hold it in reverse")
  bowReach = 0.52, maxBow = 30, -- the body bows in when the hand's grip is over bowReach m from the shoulder, at most maxBow degrees
  pinSeconds = 0.25, releaseSeconds = 0.45, -- s onto the nail; s back to the hold after the pull
  needClaw = "Claw hammer needed ($10, shop)", -- aimed at a nail with the basic hammer
  oneClickStrength = 40, -- strength at which a click pulls a nail at once (a skill, later the skill tree)
  pay = 0.02,         -- $ a nail you pull, paid when the toolbelt is emptied into the skip
  collect = { walk = 0.6, emptyNear = 1.6, fly = 6 }, -- m: walk over a loose nail to take it; by the skip within m it empties; m/s magnet pull
  freeSpeed = 1.0,    -- m/s a plank comes away with when its last nail is out
  free = { radius = 0.12, impulse = 800, depth = 0.04 }, -- until the engine frees a plank whole: a small break where each nail was
  pop = { up = 2.2, out = 1.6, spin = 720, life = 1.2 }, -- the pulled nail flies off: m/s up and out, deg/s, s
  updatePerFrame = 40, -- nail heads that look where their piece went each frame (round robin; moving ones every frame)
}

-- The belt magnet (Kees 2026-12-06 11:11 + 12:20, nails.lua): no tool in your hands; it hangs at your hip "like the
-- lanterns at the side of characters in adventure games". Nails and small steel that fall within `radius` m of you
-- (an area you can't see) fly to it and stay stuck (up to `show` drawn). It holds `capacity` kg ("the magnet can pull 5
-- kilos"), each nail `kg` (a 6-8 cm nail weighs about 8-12 g: ESTIMATE); full, empty it at the skip. pieceKg: the
-- heaviest loose steel piece it takes. hang: m out from the hip, up, forward; swing: the lantern spring.
-- The camera fade (engine, CB 2026-12-06; Kees 11:25: walls between the camera and you fade smoothly, no dither; the
-- camera stops only at the ground). amount 0 = solid .. 1 = gone; width: m of the soft circle. Editor: Game settings.
-- width 2.4: CB film (1.2 showed a small hole from inside a wall). Kees 2026-12-06 n89 (G339): "the centre, you should
-- see the character perfectly, 95%, and the rest 80%": amount is the centre's see-through; edge the rest of the faded
-- area (passed once the engine fade takes it: asked of CB; until then the whole circle is `amount`).
-- layers (Kees 2026-12-07, the phone: "items ... should remain completely opaque", the box faded): only what is on these
-- collision layers fades. The house, shed, base and town buildings are on "Walls" (shared.wallLayers); boxes, items,
-- tools, debris, the pickup are not and stay solid. game.json "seeThroughLayers" (the editor's Camera page) names the
-- same layer; a prefab or body is put on it with the editor's layer picker.
-- The paper notes up top (02_hud_notes.lua, Kees 2026-12-07): tap one to bring it forward, tap its coffee ring to tuck it
-- away. Per note: side it tucks to ("left"/"right"), width = its dp across (its padding too), strip = dp of it left showing when tucked, ring = the printed ring's middle in % of the note,
-- ringSize = dp of the ring's tap spot. Where a note sits is the HUD layout's (data-hud). time: s the tuck takes; tuckedOpacity: how solid a tucked note stays.
-- Ground tiles drawn with a pack picture other than their model's own (game.lua tileRow): the Town pack's road FBX
-- names no picture and fell back to the pack's sign atlas (PC n109: flags and "FOR SALE" across the street). The
-- export ships a picture named here (tools/packaging/export_game.py referenced_art).
B.tileTextures = { SM_Env_Road_01 = "assets/synty/POLYGON_Town/Textures/PolygonTown_Road_01.png" }
-- A colour multiplied into those tiles: the Town road picture is a flat grey (69, 69, 69; BUILD n111) that our light
-- draws nearly black, (20, 23, 30) on the phone against the rest of the site's road (76, 78, 81). 2.5 drew it as the
-- rest of the road in a cloud run with a same-grey stand-in (1: 31, 2: 84, 2.5: 107, 4: 161). The first street's tiles
-- lighter grey, like the rest of the site road: Kees 2026-12-08 08:26 picked 2.5x.
B.tileTints = { SM_Env_Road_01 = Vec(2.5, 2.5, 2.5) }
-- World signs (name tags, speech clouds) keep this share of the screen's width clear at the left and right edges
-- (engine sign.clearSides): the tool slots run down the left edge on an upright phone (phone n109: "Foreman" over them).
B.signSides = { 0.1, 0 }
B.hudNotes = { time = 0.35, tuckedOpacity = 0.85,
  money = { side = "left", width = 272, strip = 34, ring = { 82, 22 }, ringSize = 48 },
  order = { side = "right", width = 336, strip = 34, ring = { 82, false }, ringSize = 48 } } -- order's ring height: foreman.lua #card_ring
-- amount 0.99: the middle round you clear (0.95 left 5% of every faded layer, and a wreck's stacked boards, studs and
-- drywall added up to ghost lines, PC n105; exactly 1 drew the middle hazier in the cloud, n114, an engine fault left to
-- the fade's owner); outside 0.5: the rest of the wall in the way half see-through (Kees 2026-12-07 17:37 on the phone:
-- "middle fully clear, the rest about 50%"), as CB's arena. Items stay solid (layers).
B.cameraFade = { on = true, amount = 0.99, edge = 0.8, outside = 0.5, width = 2.4, layers = "Walls" }
B.beltMagnet = {
  model = "models/belt_magnet.obj", scale = 1.6, side = "left",
  radius = 2.0, height = 2.0, every = 0.1, fly = 7, mouth = 0.35, piecePull = 6,
  capacity = 5, kg = { nail = 0.01, screw = 0.008 }, pieceKg = 0.5, show = 80,
  -- (G834, BUILD 97edafbf0 zoom: 0.17 m out from the thigh bone's head (the hip joint, inside the pelvis) and at its
  -- height it hung clear of the hip and low, a gap at the side. The clip on the belt: 0.10 m out (the hip's side), 0.10 m
  -- up (the belt line over the joint), a little behind it so the arm swings in front.)
  -- (G834 r3, BUILD 3edd1a10e: at the hip but below the belt line, the clip ring a little off the body: higher and in)
  hang = { out = 0.08, up = 0.18, forward = -0.05 },
  swing = { spring = 40, damping = 4, drag = 0.6, maxAngle = 35 },
}

-- The crowbar's pry (Kees 2026-11-29, pry.lua): the bar's flat end goes under a wall plank's bottom edge at the joint
-- (the nail) nearest where you aimed, within `snap` m; you stand where the hands are `chest` m in front of you (a few
-- steps there first, at most approachMax s). The bar starts at an angle from straight up that puts the hands near handHeight m (handFromTip:
-- m from the tip to the hands along the bar; between minAngle and maxAngle), and the handle comes down `tilt` degrees with the
-- charge (max_s to full). Let go in `sweet` and the plank comes off whole; elsewhere it is pried offSweet x charge
-- loose (a second pry finishes it). It comes off at `push` m/s out and pushUp up. `tip`: the bar's flat end on the
-- model (SM_Tool_Crowbar_01, measured off the FBX: the bent end reaches (0, 0.10, 0.686)). Under crouchBelow m you crouch.
B.pry = {
  snap = 1.0, chest = 0.15, approachMax = 1.5, handHeight = 1.2, handFromTip = 1.05, minAngle = 15, maxAngle = 115,
  tilt = 20, max_s = 0.9, sweet = { 0.7, 0.9 }, offSweet = 0.5, push = 1.6, pushUp = 0.6, pinSeconds = 0.3,
  tip = Vec(0, 0.09, 0.67), edgeUp = 0.01, into = 0.5, crouchBelow = 0.75,
}

-- Other fastenings (Kees 2026-11-29): what holds each plank (hut.lua's HUT.fastenings says which goes where). A kind's
-- numbers override B.nails' for it. A screw doesn't pull well: the claw and the crowbar only get `claw` of a nail's
-- pull out of it (in their sweet spot `clawSweet` of it), while the impact driver backs it out in `unscrew_s`.
B.fasteners = {
  nail = {}, -- B.nails as it is
  screw = { model = "models/screw.obj", tint = Vec(0.85, 0.68, 0.30), length = 0.05, pay = 0.05,
            claw = 0.3, clawSweet = 0.5, unscrew_s = 0.9, buzz = 0.12, name = "screw",
            -- the impact driver's bit tip on its model (SM_Tool_Impact_Driver_01, measured off the FBX): on the screw
            bitPoint = Vec(0, 0.29, 0.17) },
}

-- Kees 2026-11-29 ("make the scene more interesting", "a lively place"): the site's life (scripts/site_life.lua).
B.life = {
  -- Footprints where you walk on soft ground (the ground's sound material), fading after a while.
  footprints = { on = { Dirt = true, Sand = true, Mud = true, Grass = false }, stride = 0.72, side = 0.11, size = 0.45,
                 color = Vec(0.25, 0.18, 0.12), opacity = 1, life = 45, fade = 10 },
  stepDust = { fx = "dust", scale = 0.18, every = 2 }, -- a little puff every `every` steps on dirt (fx.names() lists effects)
  -- Darker, wetter patches of mud on the dirt (they shine), placed the same each game (seed); level "mud" site_spots too.
  -- decal "mud": the game's assets/decals/mud.png (tools/toon_textures.py makes it from the dirt texture; BUILD's review:
  -- the "splat" in one colour looked like grey paint), times `tint`; without the file the engine's `fallback` in `color`.
  mud = { decal = "mud", tint = Vec(1, 1, 1), fallback = "splat", count = 9, seed = 11, size = { 1.2, 3.2 },
          color = Vec(0.30, 0.22, 0.16), opacity = 0.9, roughness = 0.45 },
  -- Sound beds by the clock (sound library events; with none it is quiet): day and night, and wind always.
  ambience = { day = { { event = "ambience.town_day", volume = 0.35 }, { event = "ambience.meadow_day", volume = 0.25 } },
               night = { { event = "ambience.night_crickets", volume = 0.4 }, { event = "ambience.town_night", volume = 0.25 } },
               always = { { event = "ambience.wind_soft", volume = 0.3 } }, fadeIn = 3 },
}

-- Kees 2026-11-30 (level life: "trees, grass, road, textures, animated birds"): the land round the site
-- (scripts/scenery.lua) and its birds (scripts/site_birds.lua). Synty POLYGON_Town models; without the pack nothing is
-- put down (no grey boxes). Areas are {x0, z0, x1, z1} in metres on the level (the plot's fence is x -15..15, z -13..6;
-- the pavement and street z 9.5..20). Everything is seeded: the same each game.
B.scenery = {
  seed = 5,
  -- "ecology": groves, bushes on their edges, grass in clumps thinning under crowns (scenery.lua); "random": anywhere
  layout = "ecology",
  ecology = { groves = 6, groveRadius = 9, groveApart = 0.75, edgeBushes = 5, clumps = 70, clumpSize = 2.5, crown = 4.0 },
  -- Kees 15 Dec 11:00 ("the trees of the polygon package are pretty bad ... the treehouse tree can be removed ... use the
  -- trees of the terrain demo"): the Nature Biomes meadow trees the crowd island, destruction world and worlds demos
  -- scatter, a "Pack/Name" each (the POLYGON_Town ones and the Kids pack's treehouse tree are gone). Meadow_01 (5.5 MB,
  -- the heaviest) is left out: a woken tree is cut from its model (town1_props.lua). Our own generated trees come later.
  trees = { models = { "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Birch_01", "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Birch_02",
                         "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Birch_03", "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Meadow_02",
                         "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Fruit_01", "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Fruit_02",
                         "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Fruit_03" },
            areas = { { -45, -42, 45, -18 }, { -45, -18, -22, 8 }, { 22, -18, 45, 8 } }, count = 34, apart = 6,
            scale = { 0.85, 1.25 }, trunk = Vec(0.35, 3.0, 0.35) }, -- trunk: the box you bump into (the crown is air)
  -- street trees across the road, every `step` m, gaps left for the neighbourhood's houses later
  avenue = { model = "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Birch_01", z = 22.5, from = -42, to = 42, step = 12, scale = 1.0 },
  bushes = { models = { "SM_Env_Bush_01", "SM_Env_Bush_02", "SM_Env_Bush_03", "SM_Env_Bush_04" },
             -- along the outside of the fence (each line: from, to, `every` m), not in front of the gate
             lines = { { Vec(-16.2, 0, -14.2), Vec(16.2, 0, -14.2) }, { Vec(-16.4, 0, -12), Vec(-16.4, 0, 7) },
                       { Vec(16.4, 0, -12), Vec(16.4, 0, 7) }, { Vec(-16, 0, 7.6), Vec(-4.5, 0, 7.6) }, { Vec(4.5, 0, 7.6), Vec(16, 0, 7.6) } },
             every = 2.6, skip = 0.3, jitter = 0.5, scale = { 0.8, 1.3 } }, -- skip: share of places left empty
  grass = { models = { "SM_Env_Grass_Patch_01", "SM_Env_Grass_Patch_02", "SM_Env_Grass_Patch_03", "SM_Env_Grass_Patch_04" },
            areas = { { -45, -42, 45, -14 }, { -45, -14, -16, 9 }, { 16, -14, 45, 9 }, { -45, 21, 45, 40 } }, count = 260,
            scale = { 0.7, 1.4 } },
  keepOut = { { -21, -10, -16, -2 }, { 16, -6, 21, 1 }, { 17, -15.5, 21, -8.5 } }, -- the containers and the pipe stack
}
B.birds = {
  count = 9, speed = 7, turn = 2.2, scale = 1.0, -- m/s in the air, rad/s they turn
  circle = { radius = 26, height = { 11, 17 } }, -- round the site's middle while flying
  fly = { 12, 30 },         -- s in the air before they come down on the fence
  perch = { 10, 40 },       -- s on the fence before they fly again
  scare = { hit = 18, near = 3.0, all = 9 }, -- a tool hit or a break within `hit` m, or you within `near` m: off they go;
                                              -- `all`: a hit this close sends the whole flock up
  flapSound = "nature.wings_flutter", -- a sound library event when they take off (none: quiet)
}

-- Kees 2026-11-29 (the skill tree: "skills to make things easier but more fun at the same time"; scripts/skills.lua):
-- a skill point each level, spent on K (pad Y). Three branches; `needs` = the skill before it in its branch. Each skill
-- changes how you play, not only a number. `cost` in points.
B.skillPointsPerLevel = 1
B.skillStart = 0 -- points a new game starts with (Kees 15 Dec: none at the start, they are earned: level up first)
B.skills = {
  { id = "quick_hands", branch = "Strength", name = "Quick hands", cost = 1,
    about = "The pull and pry bars fill a third faster, and the driver backs screws out faster." },
  { id = "strong_pull", branch = "Strength", name = "Strong pull", cost = 2, needs = "quick_hands",
    about = "A click pulls a nail straight out. No bar." },
  { id = "pack_mule", branch = "Strength", name = "Pack mule", cost = 2, needs = "strong_pull",
    about = "Carry half as much again." },
  { id = "super_throw", branch = "Strength", name = "Super throw", cost = 3, needs = "pack_mule",
    about = "Throw past the 5 m limit: as far as your strength sends it." },
  { id = "wide_sweet", branch = "Craft", name = "Steady hands", cost = 1,
    about = "Every sweet spot is wider: swings, nails and the crowbar's pry." },
  { id = "lever_master", branch = "Craft", name = "Lever master", cost = 2, needs = "wide_sweet",
    about = "Every pry with the crowbar takes the whole plank off, sweet spot or not." },
  { id = "salvage_eye", branch = "Craft", name = "Salvage eye", cost = 1, needs = "wide_sweet",
    about = "Nail heads shine gold, so you see every one." },
  { id = "careful_hands", branch = "Craft", name = "Careful hands", cost = 2, needs = "lever_master",
    about = "Wood longer than a metre pays half again: whole planks pay." },
  { id = "nail_collector", branch = "Business", name = "Nail collector", cost = 1,
    about = "Pulled nails pay 5 times as much." },
  { id = "haggler", branch = "Business", name = "Haggler", cost = 2, needs = "nail_collector",
    about = "Everything you sell pays 15% more." },
}
B.skillNumbers = { quickHands = 0.67, wideSweet = 0.06, packMule = 1.5, careful = { longest = 1.0, times = 1.5 },
                   nailPay = 5, haggler = 1.15, salvageTint = Vec(1.0, 0.8, 0.2) }

-- M10 (scripts/save.lua): your progress is kept in a save slot, written when something changes (a pay-out, a level, a
-- tool, a skill) and every `every` s; the main menu's "New game" starts over. `keys`: what of shared.state is kept.
-- skipTo: where "New game, tutorial skipped" starts (G322; a Play mode: "town").
-- (Kees 16 Dec 00:22: "spawn in the junkyard": "yard" = the yard's arrive spot; KHY_OPTION_START_YARD=0: the town, before)
B.save = { slot = "progress", every = 60, freshStart = true, skipTo = (khy and khy.option and khy.option("start_yard") == "0") and "town" or "yard", -- freshStart: every launch a new game (testing; false for a release)
           keys = { "money", "xp", "level", "strength", "speed", "stamina", "points", "tools", "tool", "skills",
                    "skillPoints", "tutorial", "tutorialV", "delivered", "hotbar", "introDone", "playerName", "magnet", "foremanGone", "owned", "yardAccess", "vehicles", "yardLevel", "company", "certificates", "medals", "hauls", "cargoNet", "homeDone", "yardIntroDone", "helmet" },
           -- G323 (Kees 2026-12-06 17:10, decided): a fresh start per character. Each character n has its own slot
           -- (slot, or slot_n); the profile carries over: the tutorial done once (tutorialDone), cosmetics, the
           -- character playing. Dev console: kd_character N.
           profile = { slot = "profile", keys = { "tutorialDone", "cosmetics", "character" } } }

shared.balance = B

-- K5 (Kees 2026-12-03): every generated house stands on its own concrete slab, `margin` m past its walls all round
-- ("like 50 cm going outside of the house"), `thick` m; it breaks like the hut's (chunk, smallest, growth: hut.lua).
B.houseSlab = { margin = 0.25, thick = 0.15, chunk = 0.35, material = "concrete", smallest = 0.12, growth = 0.6 }
