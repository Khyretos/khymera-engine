-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- ally.lua: a buddy you build at the computer for 2 crates (items.json "ally") that comes down by parachute
-- onto your pad, then works for your team (2026-12):
--   guard   an enemy near your pad, near the ally, or running off with a crate: it chases and slaps them
--   fetch   else it brings loose crates home to your pad (and now and then steals the top one off theirs)
--   idle    nothing to do: it stands by your pad and tells you about it
-- Hits (slaps, shots, blasts, hammers) knock it back; health_hits of them send it home for good. One ordered ally a team.
-- Team size (Kees 5 Dec "you can set the number of enemies", 8 Dec "the enemy team should always have the same amount
-- of characters as the main team"): the lobby's Team size row (shared.cb.setup.enemies, KHY_OPTION_TEAM_SIZE) is how
-- many are on every team in play. The CPU base gets the rival (rival.lua) and CPUs up to that size; a team with people
-- gets CPU buddies up to it. They work like an ally of their team: guard their pad, slap intruders, carry crates home.
--
-- For the other scripts, in shared.cb:
--   airDrop{model, scale, tint, at, height, speed, yaw, clip, chute, onLand(pos, inst)}  anything that comes by
--                     parachute (allies now, vehicles later): falls from `height` above `at`, chute on top
--   summon(team, kind, at) / canSummon(team, kind)   items.lua, when the yellow crates of an order are broken
--   allies()          -> list of {id, team, pos} of the allies standing now (the rival slaps them too)
--   allyHit(id, push, from, big)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local items = assert(shared.cb.file("items"))
shared.cb = shared.cb or {}
-- (this file loads before arena.lua, "al" < "ar": the bases are looked up when used, not at load)
local bases = setmetatable({}, { __index = function(_, team) return shared.cb.bases and shared.cb.bases[team] end })

local A = items.ally or {}
local SPEED = A.speed or 3.2
local CARRY = ((shared.cb.file("crates") or {}).carry_speed or {})[2] or 0.75
local SLAP_EVERY = A.slap_every_s or 1.4
local SLAP_PUSH = A.slap_push or 6
local SLAP_DAMAGE = A.slap_damage or 4
local K = tune.table("ally", { -- Inspector > Game settings > Ally (Kees 2026-12-06 editor-first)
  SLAP_REACH = 1.5,
  GUARD_PAD_M = 14, -- an enemy this close to our pad gets chased
  GUARD_SELF_M = 6, -- or this close to the ally
  GUARD_CARRY_M = 18, -- or carrying a crate this close
  GIVE_UP_S = 10, -- a chase that long without a slap: back to work
  STEAL_EVERY = 30,
  FETCH_STUCK_S = 6, -- s without getting 0.5 m closer to the crate it is after: it can't reach it
  FETCH_SKIP_S = 40, -- s it then leaves that crate for others
  GRAB_M = 1.1, -- it lifts a crate this near (flat, to the crate's middle)
  CLOSE_IN_M = 2.6, -- where its path ends this near a crate it walks the last steps straight at it (G560)
  TEAM_BACK_S = 8, -- s after a CPU team's last buddy is sent packing until a new one parachutes in
  CPU_KEEP = 1, -- a team with no player on it never has fewer buddies than this: one comes back (G572)
  LOST_FOR_GOOD = 1, -- 1: a buddy sent packing stays gone (G572, Kees 10 Dec 22:21 "a dead body is a lost body"); 0: team buddies come back
  FOLLOW_M = 1.0, -- a follow order: it keeps within this of its spot round you (was 3: Kees 10 Dec 22:00 "five steps behind")
  FOLLOW_BACK_M = 2.0, -- how far behind you its spot is (G556: "about 2 m behind")
  FOLLOW_STOP_M = 0.3, -- once on its way it walks on till this close to its spot, then waits till FOLLOW_M off again
  -- (G556, BUILD 92cc6a0dd: it stopped as soon as it was within FOLLOW_M, 2.8 m from you; 1.0 = the before)
  -- Following, a buddy further than FOLLOW_M off its spot speeds up, to FOLLOW_RUSH x its speed once FOLLOW_RUSH_M further
  -- (13 Dec: the player runs 5 m/s since the run-speed card, a buddy 3.2: at 1x it fell 1.8 m behind every second).
  -- 1.6 x 3.2 = 5.1 m/s: it keeps up with a run; a sprint (8 m/s) still leaves it behind. FOLLOW_RUSH 1 is the before.
  FOLLOW_RUSH = 1.6,
  FOLLOW_RUSH_M = 3.0,
  -- G632 (PC 13 Dec: buddies trailed up to 5.1 m behind a run, asked ~3): with only the rush above a buddy keeps up
  -- once it is ~2.8 m past FOLLOW_M off its spot (3.2 x 1.56 = 5 m/s). FOLLOW_MATCH 1: it also takes your speed (measured
  -- from where you were), plus FOLLOW_MATCH_EXTRA x that share as it falls behind (full at FOLLOW_MATCH_M), up to
  -- FOLLOW_MATCH_MAX x its own speed. 0 is the before (KHY_OPTION_FOLLOW_MATCH=0).
  FOLLOW_MATCH = 1,
  FOLLOW_MATCH_EXTRA = 0.35,
  FOLLOW_MATCH_M = 1.5,
  -- G692 (Kees 13 Dec FOLLOW1: buddies keep up with a sprint, about 2 m back): the share is of the buddy's OWN speed
  -- (kind speed counted; was of the 3.2 base, so a ninja overshot and a regular topped at 2 x 3.2 = 6.4 m/s against an
  -- 8 m/s sprint). 3.0 x 3.2 = 9.6 m/s: a sprint plus 1.6 m/s to close the gap. KHY_OPTION_FOLLOW_SPRINT=0 = the before
  -- (2.0, share of the base speed, jog clip at every pace).
  FOLLOW_MATCH_MAX = 3.0,
  -- the sprint clip (Sprint_Loop) from this many m/s, back to the jog under SPRINT_BACK_MPS (no flicker at the edge):
  -- the jog clip at 8-9.6 m/s plays past the stride RATE_MAX and the feet slide (G692 look)
  SPRINT_FROM_MPS = 6.0,
  SPRINT_BACK_MPS = 5.4,
  -- G692 round 2 (Windows 92cc6a0dd: mean gap 3.78 m regular, 3.64 m ninja on the sprint legs, asked 2.5): the speed match
  -- counted from FOLLOW_M (1 m off its spot), so it settled 1 m+ behind its spot (spot 2 m back = 3+ m), and its nav goal
  -- was refreshed only every 1.5 m the spot moved, so it chased a stale point and slowed at it. 1: while you move faster
  -- than FOLLOW_MOVING_MPS it counts from FOLLOW_STOP_M, never drops under your speed, does not stop on its spot, and
  -- heads for its spot FOLLOW_LEAD_S of your motion ahead, the goal refreshed every FOLLOW_REGOAL_M. 0 = round 1.
  FOLLOW_MOVING = 1,
  FOLLOW_MOVING_MPS = 1.5,
  FOLLOW_LEAD_S = 0.35,
  FOLLOW_REGOAL_M = 0.6,
  -- G692 round 3 (BUILD 0bcb45b9a: sprint legs mean 2.80 / 2.90 m, pass 2.5): the catch-up on top of your speed was the
  -- run's (0.35 x, full at 1.5 m), so it settled ~0.8 m behind its spot. While you move: FOLLOW_MOVING_EXTRA x, full at
  -- FOLLOW_MOVING_MATCH_M off its spot. 0.35 / 1.5 = round 2.
  FOLLOW_MOVING_EXTRA = 1.0,
  FOLLOW_MOVING_MATCH_M = 0.75,
  ATTACK_M = 160, -- an attack order goes after foes this close (PC check 10 Dec: at 60 m it often found none and went raiding)
  TAKE_STUCK_S = 4, -- s a buddy sent for an item may get no metre closer before it says it can't reach it
  PING_ATTACK_M = 18, -- an "attack here" ping (rings.lua): foes this near the ping, else it goes there and waits
  POINT_NEAR_M = 2.2, -- an item or crate this near you is the one you point at (the interaction range)
  POINT_FAR_M = 25, -- or one along your aim up to this far
  TAKE_GIVE_UP_S = 25, -- s a buddy tries to reach an item it was sent for
  HAUL_GIVE_UP_S = 45, -- s a buddy tries to bring you a cart or a vehicle (Kees 10 Dec 16:49)
  HAUL_CART_M = 2.6,   -- it lets go of a cart this near you
  HAUL_CAR_M = 7,      -- it parks a vehicle this near you and gets out
  DRIVE_SPEED = 7,     -- m/s a buddy drives at most
  DRIVE_STUCK_S = 2.5, -- s at under 0.6 m/s while driving: it backs up a moment, turning the other way
  GUN_M = 12, -- a buddy's gun shoots foes this close
  KATANA_REACH = 2.0, -- the ninja's katana (Kees 10 Dec 14:41)
  KATANA_X = 1.5, -- x a slap's damage
  MELEE_X = 2.0, -- a melee weapon in a buddy's hand: x a slap's damage
  TOOL_EVERY_S = 6, -- s between a buddy's throws of its tool (grenade, C4)
  TOOL_MIN_M = 4, -- it throws at foes at least this far
  TOOL_MAX_M = 18, -- and at most this far
  C4_FUSE_S = 2.0, -- s after its C4 sticks it sets it off
  ARM_FIRST = 1, -- 1: sent to attack with no weapon and a free weapon slot, it gets one first (G578); 0: bare hands
  ARM_NEAR_M = 20, -- a weapon lying this near it is the one it takes
  ARM_GIVE_UP_S = 40, -- s it may spend getting one, then it attacks bare-handed
  ARM_HIT_EVERY_S = 0.6, -- s between its slaps on the yellow crates of the weapon it ordered
}, "Buddies")
local FOLLOW_MATCH = khy.option("follow_match") ~= "0" -- (G632: KHY_OPTION_FOLLOW_MATCH=0 = the before)
local FOLLOW_SPRINT = khy.option("follow_sprint") ~= "0" -- (G692: KHY_OPTION_FOLLOW_SPRINT=0 = the before)
local HITS = A.health_hits or 5
-- Buddy kinds (Kees 10 Dec: "we're gonna call them buddies"; regular, ninja, superpower, cyborg, soldier, each with a
-- good side and a bad side): items.json entries with "summon", their "buddy" table says what that kind can and can't do.
--   speed     x the walk speed (ninja 1.35)          wall_walk  goes straight over walls when the way round is shut (ninja)
--   flies     straight over everything, crates too   no_jump    never hops up or down a ledge (cyborg)
--   fists     "super" (x push_x, x damage_x), "laser" (hits from laser_m, cyborg), "none" + gun (shoots, soldier)
--   vehicles  false: never in one (superpower)       badge      its card and head badge (ally_hud.lua BADGE)
-- Loadouts (Kees 10 Dec 14:41: "if they have an inherent weapon, then they should not be able to carry other weapons
-- ... only a tool"; everyone carries crates):
--   inherent      "fists" | "katana" | "laser" | "super" | none (the soldier: no fists, no slap)
--   weapon_slots  weapons it may hold (regular 1, soldier 2, the rest 0)   weapons  what it comes with
--   tool          the tool it comes with (one tool slot each; it throws it: grenade, C4)
local KINDS = {}
for key, it in pairs(items) do
  if type(it) == "table" and it.summon then KINDS[it.summon] = { key = key, item = it, spec = it.buddy or {} } end
end
if not KINDS.ally then KINDS.ally = { key = "ally", item = A, spec = { kind = "regular" } } end
local function specOf(a) return (a and a.spec) or {} end
shared.cb.buddyKinds = function() return KINDS end

local TEAM_NAME = setmetatable({ red = "Red", blue = "Blue", green = "Green", yellow = "Yellow", orange = "Orange", purple = "Purple",
  pink = "Pink", teal = "Teal" },
  { __index = function(_, team) return tostring(team):gsub("^%l", string.upper) end })
if shared.cb and shared.cb.teamName then for team in pairs(TEAM_NAME) do TEAM_NAME[team] = shared.cb.teamName(team) end end
-- The team's own two colours, as the players wear them (Kees 10 Dec 14:39: "the whole idea of having a primary and
-- secondary color is to be able to differentiate your own teammates"; the P1-P4 tags and the buddy mark over the heads
-- tell people from buddies, so no lighter tint). Every kind wears them: its kind shows as a badge (ally_hud.lua).
local function teamColours(team)
  if shared.cb and shared.cb.teamColour then
    local ok, main, trim = pcall(shared.cb.teamColour, team)
    if ok and main then return main, trim or Vec(0.22, 0.22, 0.24) end
  end
  return Vec(0.8, 0.8, 0.8), Vec(0.22, 0.22, 0.24)
end
-- The body's own colour replaced, as the rival's and the players' (a tint multiplies the mannequin's orange and read
-- brown: the blue CPUs came down brown, overview film 2026-12-06); a body without those materials takes it all over.
local function paint(inst, team, _spec)
  if not (inst and team and models.color) then return end
  local main, trim = teamColours(team)
  if pcall(models.color, inst, "M_Main", main) then pcall(models.color, inst, "M_Joints", trim)
  else pcall(models.color, inst, nil, main) end
end

-- ---------------------------------------------------------------- what it says
local LINES = {
  land = { "Reporting for duty!", "Who ordered the muscle?", "I'm here. Nobody panic.", "Did someone say crates?" },
  fetch = { "On it, boss.", "Crates! My one true love.", "Fetching. Again.", "Cardboard? No, wood. Even better." },
  home = { "Delivery!", "Another one for the pile.", "You're welcome." },
  steal = { "Borrowing this. Forever.", "Finders keepers!", "They won't miss it." },
  guard = { "Hey! Off our lawn!", "You picked the wrong base, pal.", "Intruder! Slap mode on!", "Put that down!" },
  slap = { "BAM!", "Learn some manners!", "And stay out!", "Slap delivered." },
  hit = { "Ow! Rude.", "Hey, I'm on a break!", "That's going in my report.", "Not the face!" },
  idle = { "All quiet. Suspiciously quiet.", "Guarding. Very hard.", "I could use a crate to carry, you know." },
  out = { "I'm out! Tell my crates I loved them.", "Calling it a day...", "Ow. OK. Bye." },
  fetchOrder = { "Crates. Got it.", "Fetching, boss!", "On the crate run." },
  attackOrder = { "Charge!", "Going in!", "Time to slap some buddies." },
  defendOrder = { "Holding the fort.", "Nobody gets past me.", "Guarding the pad." },
  followOrder = { "Right behind you.", "Lead the way!", "Sticking with you." },
  stayOrder = { "Not moving an inch.", "Staying put.", "I'll hold right here." },
  cantReach = { "Can't get to that one.", "No way through to it.", "I can't reach it, boss." },
  goOrder = { "Heading there.", "On my way to the spot.", "Moving up!" },
  takeOrder = { "Grabbing it!", "That one? On it.", "Mine now. I mean yours." },
  noItem = { "Grab what? Point at it.", "I don't see anything there.", "Nothing to grab, boss." },
  gotItem = { "Got it. Feels good.", "Locked and loaded.", "Ooh, shiny." },
  cantEquip = { "Can't use this. Bringing it to you.", "Not my style. It's yours.", "My hands are spoken for. Here." },
  dropped = { "Dropped it.", "There you go.", "Down it goes." },
  haulOrder = { "Bringing it over!", "One delivery, coming up.", "I'll get it to you." },
  hauled = { "Here you go.", "Parked. You're welcome.", "Delivered!" },
  noHaul = { "Can't move that one.", "Someone's got it already.", "That's not going anywhere." },
  arm = { "Bare hands? Let me build something first.", "Hold on, getting a weapon.", "One weapon, coming up." },
  noArm = { "No crates for a weapon. Fists it is!", "Can't afford a weapon. Going in anyway." },
}
local function line(kind) local l = LINES[kind]; return l[math.random(#l)] end

-- ---------------------------------------------------------------- models
local body = models.load(A.model or "assets/animations/UAL1_Standard.fbx")
local clips = {}
if body then
  for _, full in ipairs(models.clips(body)) do clips[full:match("[^|]+$")] = full end
  -- (the walk, jog and sprint strides measured now, at load, not on the first step: shared.cb.stepRate)
  if shared.cb and shared.cb.stepRate then
    for _, n in ipairs({ "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" }) do if clips[n] then shared.cb.stepRate(body, clips[n], 1) end end
  end
end
local FRONT = body and models.front(body) or 0
if not body then print("ally: WARNING no buddy model (" .. tostring(A.model or "assets/animations/UAL1_Standard.fbx") .. "): buddies play unseen") end
-- (people's chute, Kees 15 Dec 21:35: "the green parachute is for the characters": data/crates.json
-- parachute_people_model / parachute_people_texture; the crates' own is parachute_model / parachute_texture)
local CRATES = shared.cb.file("crates") or {}
local chute = models.load(CRATES.parachute_people_model or CRATES.parachute_model or "POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true })
-- (the pack's twelve atlases, as crates.lua lists them: this script loads first)
shared.cb.chuteTextures = shared.cb.chuteTextures or { "", "textures/chute_white.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_01_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_02_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_03_C.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_A.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_B.png", "POLYGON_BattleRoyale/Textures/PolygonBattleRoyale_Texture_04_C.png" }
local CHUTE_TEX = tune.text("ally.chuteTexture", CRATES.parachute_people_texture or "", "People's parachute texture",
  "The pack's atlas the people's parachute is drawn with (green, Kees 15 Dec); empty: the model's own", shared.cb.chuteTextures)
local CHUTE_SCALE = chute and shared.cb.fitScale and shared.cb.fitScale(chute, Vec(3.4, 3.0, 3.4), "ally parachute") or 1

local function playOn(inst, name, loop, speed)
  local c = clips[name] or clips.Idle_Loop
  if inst and c then models.play(inst, c, loop ~= false, speed or 1) end
end

-- A standing copy for the buddy card's portrait, one per team (PC check 10 Dec: the buddies are always out fetching, so the
-- real one was drawn mid-run and low in the card): painted as the team's buddies, playing the idle, out of sight under
-- the map; ally_hud.lua draws it with models.portrait and then lets it go (shared.cb.allySitterDone).
local sitters = {}
local markBuddy -- (the buddy kinds' marks, below: the portrait's copy wears its kind's mark too)
local markExtras = {} -- mark -> what goes with it (the cyborg's visor strip)
shared.cb.allySitter = function(team, kind)
  local key = tostring(team) .. "/" .. tostring(kind or "ally")
  local s = sitters[key]
  if s then return s.inst, s.at end
  if not body then return nil end
  local inst = models.spawn(body, { pos = Vec(0, -80, 0), yaw = FRONT })
  if not inst then return nil end
  paint(inst, team, KINDS[kind or "ally"] and KINDS[kind or "ally"].spec)
  playOn(inst, "Idle_Loop", true)
  -- (Kees 15 Dec 22:21: "I do not see the distinct visual feature of the buddies in their portrait": only the buddies in
  -- the world wore them; the portrait is drawn from this copy)
  local mark = markBuddy and markBuddy(inst, kind or "ally") or nil
  sitters[key] = { inst = inst, at = khy.time(), mark = mark }
  return inst, sitters[key].at
end
shared.cb.allySitterDone = function(team, kind)
  local s = sitters[tostring(team) .. "/" .. tostring(kind or "ally")]
  if s and s.mark then
    if markExtras[s.mark] then models.remove(markExtras[s.mark]); markExtras[s.mark] = nil end
    models.remove(s.mark); s.mark = nil
  end
  if s and s.inst then models.remove(s.inst); s.inst = nil end
end

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos.y or 0
end

-- ---------------------------------------------------------------- parachute drops
local drops = {}
local queued = {} -- drops asked for by other scripts: made in this script's own hook (it owns the models then)
-- o.follow(pos) (optional): called every frame with where the drop is (a player coming back in rides the parachute:
-- health.lua); with it, o.model may be nil (only the parachute comes down, the player's own body under it)
local function startDrop(o)
  if not o.model and not o.follow then return nil end
  local at = o.at or Vec(0, 0, 0)
  local floor = groundUnder(at)
  local d = {
    pos = Vec(at.x, floor + (o.height or 28), at.z), floor = floor, speed = o.speed or 3.2, yaw = o.yaw or 0,
    onLand = o.onLand, sway = math.random() * 6, follow = o.follow,
  }
  d.inst = o.model and models.spawn(o.model, { pos = d.pos, yaw = d.yaw, scale = o.scale or 1, tint = o.tint }) or nil
  paint(d.inst, o.team)
  if o.chute ~= false and chute then d.chute = models.spawn(chute, { pos = d.pos + Vec(0, 2.0, 0), scale = CHUTE_SCALE }) end
  if d.chute and models.seeThrough then models.seeThrough(d.chute, false) end -- (G117: the see-through never hides a parachute)
  if d.chute and CHUTE_TEX ~= "" and models.texture then
    local ok, why = pcall(models.texture, d.chute, CHUTE_TEX)
    if not ok or why == false then print("ally: parachute texture " .. CHUTE_TEX .. " not used: " .. tostring(why)); CHUTE_TEX = "" end
  end
  if o.clip and d.inst then playOn(d.inst, o.clip, true) end
  drops[#drops + 1] = d
  return d
end
shared.cb.airDrop = function(o) queued[#queued + 1] = o end
hook.Add("Think", "cb.ally.drops", function(dt)
  while #queued > 0 do
    local o = table.remove(queued, 1)
    if o.start then o.start() else startDrop(o) end
  end
  for i = #drops, 1, -1 do
    local d = drops[i]
    d.pos = d.pos - Vec(0, d.speed * (dt or 0), 0)
    local sway = math.sin(khy.time() * 1.3 + d.sway) * 6
    if d.inst then models.move(d.inst, d.pos, d.yaw + sway) end
    if d.follow then d.follow(d.pos) end
    if d.chute then -- (the shared sway and wind, crates.lua; it also keeps the canopy's fitted size, lost before)
      if shared.cb.swayChute then shared.cb.swayChute(d.chute, d.pos + Vec(0, 2.0, 0), d.sway, CHUTE_SCALE, d.yaw)
      else models.move(d.chute, d.pos + Vec(0, 2.0, 0), sway, CHUTE_SCALE) end
    end
    if d.pos.y <= d.floor then
      table.remove(drops, i)
      if d.chute then models.remove(d.chute) end
      if fx and fx.play then fx.play("confetti", d.pos + Vec(0, 0.6, 0)) end
      if d.onLand then d.onLand(Vec(d.pos.x, d.floor, d.pos.z), d.inst) end
    end
  end
end)

-- ---------------------------------------------------------------- allies
local allies = {}  -- id -> ally record (an ordered ally: ally_<team>; an extra CPU enemy: cpu_<team>_<n>)
local pending = {} -- team -> true while an ordered one is coming down
local backing = {} -- team -> true while a CPU team waits to see if it needs a buddy back (G572)
local foeToAttack -- (below)

-- every other team in play is a foe (four bases: green and yellow too)
local function isFoe(team, other) return other ~= nil and other ~= team end

-- G558 (Kees 10 Dec 22:01: "allies speak in speech bubbles with a pointer to the speaker"): what it says hangs over its
-- head as a speech bubble (the engine sign's "bubble" style, its tail down to it) for SAY_S, a foe's only while you see it
local SAY = tune.table("allySay", {
  BUBBLES = 1, -- 1: speech bubbles over the buddies' heads
  SAY_S = 2.6, -- s a line stays up
  HEIGHT = 2.55, -- m over its feet the bubble's tail points at
}, "Buddy speech")
local function say(a, text)
  a.said, a.saidAt = text, khy.time() -- (also the ally card's bubble: ally_hud.lua)
  if sign and SAY.BUBBLES == 1 and not a.out then
    if not a.bubble then a.bubble = sign.add { pos = a.pos + Vec(0, SAY.HEIGHT, 0), title = text, style = "bubble", reach = 25 }
    else sign.text(a.bubble, text) end
    a.bubbleUntil = khy.time() + SAY.SAY_S
  end
  -- (Kees 10 Dec: no "Blue ally" text over them; ally_hud.lua draws a numbered circle, the card its bubble)
  if not sign or not tune.flag("ally.textSigns", false, "Buddy text signs", "Name and words over each buddy (off: the numbered circle and the card's bubble)") then return end
  local title = a.title
  if not a.sign then a.sign = sign.add { pos = a.pos + Vec(0, 2.3, 0), title = title, text = text, reach = 25 }
  else sign.text(a.sign, title, text) end
  a.saidAt = khy.time()
end

local function play(a, name, speed)
  speed = speed or 1
  if a.playing == name then
    -- (a walk or run's rate kept to its move, shared.cb.stepRate: changed in place, no restart)
    if a.inst and a.rate and math.abs(speed - a.rate) > 0.04 and models.speed then models.speed(a.inst, speed); a.rate = speed end
    return
  end
  a.playing, a.rate = name, speed
  playOn(a.inst, name, true, speed)
end
-- the rate for a walk or run clip moving at `speed` (shared.cb.stepRate, _people.lua)
local function rateFor(name, speed)
  return shared.cb.stepRate and shared.cb.stepRate(body, clips[name], speed) or 1
end

local HOP = tune.table("ally_hop", { -- Inspector > Game settings > Ally hops (Kees 2026-12-06 editor-first)
  HOP_MIN_M = 0.5, -- a ledge it climbs or hops: higher than, at most, how far
  HOP_MAX_M = 2.0,
  HOP_REACH_M = 1.4,
  CLIMB_MPS = 2.5,    -- m/s a ninja goes up a wall (it stops at the foot and climbs, then walks on over the top)
  CLIMB_LOOK_M = 1.0, -- m ahead it reads the height (the highest of three looks), so a wall is seen before it is reached
}, "Buddy hops")
local function flatDist(p, q) local o = p - q; return Vec(o.x, 0, o.z):length() end
-- who a buddy follows or brings things to: a player here, or online a friend on another PC ("net<id>", online.lua)
local function leaderOf(id)
  if not id then return nil end
  return (shared.cb.people and shared.cb.people[id]) or (shared.cb.netPerson and shared.cb.netPerson(id)) or nil
end
-- Its own base's door: shut, it is a wall in the navmesh (rival.lua keeps the red one so), so a path out of or
-- into the base stops short. Then it walks to the door first and opens it (the walk hook below), as you do.
local function doorPoint(a)
  local door, base = shared.cb.door, bases[a.team]
  if not (door and base.door and base.gate) then return nil end
  local dp = door.pos(a.team)
  local inside = flatDist(a.pos, base.centre) < flatDist(dp, base.centre)
  local p = Vec(dp.x, a.pos.y, dp.z) + base.gate.out * (inside and -1.2 or 1.2)
  return nav.nearest(p) or p, door.isOpen(a.team), inside
end
-- is p inside its base (nearer the middle than its door is)?
local function inBase(a, p)
  local door, base = shared.cb.door, bases[a.team]
  if not (door and base.door) then return false end
  return flatDist(p, base.centre) < flatDist(door.pos(a.team), base.centre)
end
local function goTo(a, p)
  if not p then return end
  a.goal, a.pathAt = p, khy.time()
  local path = nav.path(a.pos, p)
  -- its own door shut between it and where it goes: to the door first (only then: going back to the door
  -- for any partial path, a crate up on the middle stage, had it pace outside its own gate; PC test 2026-11-30).
  -- Not only for a partial path: without the rival nobody puts the shut door in the navmesh, so the path runs
  -- straight through it and the ally paced against it (BUILD's PC check 2026-11-30, no rival, 120 s).
  local dp, open, inside = doorPoint(a)
  if dp and not open and inside ~= inBase(a, p) and flatDist(a.pos, dp) > 0.6 then
    local viaDoor, short = nav.path(a.pos, dp)
    if viaDoor and not short then path = viaDoor end
  end
  a.path, a.corner = path, 2
end
local function stop(a) a.path, a.goal, a.approach = nil, nil, nil end
local function facing(a) local r = math.rad(a.yaw); return Vec(math.sin(r), 0, math.cos(r)) end

local function holdAt(a)
  local w = shared.cb.crateSize()
  return a.pos + facing(a) * (w * 0.5 + 0.25) + Vec(0, 1.0, 0)
end
local function dropCrate(a, push)
  if not a.held then return end
  local c = a.held
  a.held = nil
  shared.cb.release(c, holdAt(a), a.yaw, push)
end

local function onPad(team, p)
  local b = bases[team].pad
  return p.x >= b.min.x and p.x <= b.max.x and p.z >= b.min.z and p.z <= b.max.z
end

-- Everyone it may slap: the other teams' people, the rival (blue), the other teams' allies.
local function enemies(a)
  local list = {}
  local function add(person)
    if isFoe(a.team, person.team) then
      list[#list + 1] = { id = person.id, pos = person.pos(), carrying = shared.cb.carriedBy and shared.cb.carriedBy(person.id) and true, kind = "person" }
    end
  end
  if shared.cb.each then shared.cb.each(add) end
  if shared.cb.eachFriend then shared.cb.eachFriend(add) end -- (G1356)
  local r = isFoe(a.team, (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue")) and shared.cb.rival and shared.cb.rival()
  if r and r.pos and r.pos.y > -50 then list[#list + 1] = { id = "rival", pos = r.pos, carrying = r.carrying, kind = "rival" } end
  for _, other in pairs(allies) do
    if isFoe(a.team, other.team) and not other.out then list[#list + 1] = { id = other.id, pos = other.pos, carrying = other.held ~= nil, kind = "ally" } end
  end
  return list
end

local function threat(a)
  local home = bases[a.team].pad.centre
  local best, bestScore
  for _, e in ipairs(enemies(a)) do
    local protected = shared.cb.protectedFor and e.kind ~= "ally" and shared.cb.protectedFor(e.id) > 0
    if not protected and not (shared.cb.outOfBounds and shared.cb.outOfBounds(e.pos)) then
      local dPad, dMe = flatDist(e.pos, home), flatDist(e.pos, a.pos)
      local score = nil
      if dPad < K.GUARD_PAD_M then score = dPad end
      -- whoever hit it, for a few seconds (not just anyone near: it kept slapping the rival it had knocked
      -- down, every 1.4 s for 25 s, a stun-lock)
      if a.grudge == e.id and khy.time() < (a.grudgeUntil or 0) and dMe < K.GUARD_SELF_M then score = math.min(score or 99, dMe) end
      if e.carrying and dMe < K.GUARD_CARRY_M then score = math.min(score or 99, dMe * 0.5) end -- crate thieves first
      if score and (not bestScore or score < bestScore) then best, bestScore = e, score end
    end
  end
  return best
end

-- an attack order's target: the nearest foe that can be slapped (people, the rival, their allies), within ATTACK_M
-- (an "attack here" ping, a.attackAt: the nearest foe to that spot within PING_ATTACK_M of it)
foeToAttack = function(a)
  local best, bestD
  local from, most = a.attackAt or a.pos, a.attackAt and K.PING_ATTACK_M or K.ATTACK_M
  for _, e in ipairs(enemies(a)) do
    local protected = shared.cb.protectedFor and e.kind ~= "ally" and shared.cb.protectedFor(e.id) > 0
    local d = flatDist(e.pos, from)
    if not protected and d < most and not (shared.cb.outOfBounds and shared.cb.outOfBounds(e.pos)) and (not bestD or d < bestD) then
      best, bestD = e, d
    end
  end
  return best
end

local function pickCrate(a)
  local best, bestD, steal, stealD
  for c in pairs(shared.cb.crates or {}) do
    if (c.state == "rest" or c.state == "stack") and not c.build and shared.cb.isTop(c) and not onPad(a.team, c.pos)
      and not (c.claimedBy and c.claimedBy ~= a.id) and khy.time() >= ((a.unreachable or {})[c] or 0) then
      local d = flatDist(c.pos, a.pos)
      local foePad = false
      for team in pairs(shared.cb.bases or {}) do foePad = foePad or (isFoe(a.team, team) and onPad(team, c.pos)) end
      if foePad then
        if not stealD or d < stealD then steal, stealD = c, d end
      elseif not bestD or d < bestD then
        best, bestD = c, d
      end
    end
  end
  if best then return best, false end
  if steal and khy.time() >= (a.nextSteal or 0) then return steal, true end
  return nil
end

-- ---------------------------------------------------------------- loadouts (header above)
local function newGear(sp)
  local g = { weapons = {}, tool = nil, toolLeft = 0 }
  for _, w in ipairs(sp.weapons or {}) do if items[w] then g.weapons[#g.weapons + 1] = w end end
  if sp.tool and items[sp.tool] then g.tool, g.toolLeft = sp.tool, items[sp.tool].count or 1 end
  return g
end
local function gearOf(a) a.gear = a.gear or newGear(specOf(a)); return a.gear end
-- a tool it can use is one it throws (grenade, C4); a weapon only in a free weapon slot
local function canEquip(a, key)
  local it, g = items[key], gearOf(a)
  if not it then return false end
  if it.slot == "tool" then return it.throw_speed ~= nil and (not g.tool or g.tool == key) end
  if it.slot == "weapon" then return #g.weapons < (specOf(a).weapon_slots or 0) end
  return false
end
local function equipBuddy(a, key)
  local it, g = items[key], gearOf(a)
  if it.slot == "tool" then
    if g.tool == key then g.toolLeft = g.toolLeft + (it.count or 1) else g.tool, g.toolLeft = key, it.count or 1 end
  else
    g.weapons[#g.weapons + 1] = key
  end
  print(string.format("ally: %s now has %s", a.id, key))
end
local function gunOf(a)
  for _, w in ipairs(gearOf(a).weapons) do local it = items[w]; if it and it.range_m then return it end end
end
local function meleeOf(a)
  for _, w in ipairs(gearOf(a).weapons) do local it = items[w]; if it and not it.range_m then return it end end
end

-- how near a foe must be for its hit: a fist's reach, the katana's, a laser eye's or a gun's range
local function reachOf(a)
  local sp = specOf(a)
  if sp.fists == "laser" then return sp.laser_m or 9 end
  local gun = gunOf(a)
  if gun then return math.min(gun.range_m or K.GUN_M, K.GUN_M) end
  if sp.inherent == "katana" then return K.KATANA_REACH end
  return K.SLAP_REACH
end
-- in a fist's reach of its foe while the next slap waits: it stands there (G722, BUILD 322e12fe7: between slaps the
-- orange CPU buddy walked on to the foe's own spot and stood inside player 1) -> true when it holds
local function holdClose(a, e)
  if flatDist(e.pos, a.pos) >= math.min(reachOf(a), K.SLAP_REACH) then return false end
  stop(a)
  return true
end
-- A laser eye or a gun (Kees 10 Dec: the cyborg "has like a laser eye instead of fists", the soldier two weapons): a
-- shot along the line to the foe (CbShot: people, the rival, other buddies and the drone on that line are hit)
local function shoot(a, e)
  local sp = specOf(a)
  local from = a.pos + Vec(0, sp.fists == "laser" and 1.65 or 1.3, 0)
  local to = e.pos + Vec(0, 1.1, 0)
  local dir = to - from
  local len = dir:length()
  if len < 0.05 then return end
  dir = dir * (1 / len)
  a.yaw = math.deg(math.atan(dir.x, dir.z))
  local hit = physics.raycast(from + dir * 0.4, dir, len)
  local at = hit and hit.pos or to
  local gun = gunOf(a) or items.pistol or {}
  local damage = sp.fists == "laser" and (sp.laser_damage or SLAP_DAMAGE * 2) or (gun.person or 12)
  local knock = sp.fists == "laser" and SLAP_PUSH or (gun.knock or 4)
  if fx then
    if sp.fists == "laser" then -- a red streak: sparks along the beam
      for k = 1, 6 do fx.play("sparks", from + (at - from) * (k / 6), { scale = 0.25 }) end
    else
      fx.play("sparks", from + dir * 0.5, { scale = 0.35 })
    end
    fx.play("sparks", at, { scale = 0.5 })
  end
  if sp.fists ~= "laser" and shared.cb.gunSound and gun.sound then pcall(shared.cb.gunSound, gun.sound, from, gun.pitch, gun.volume) end
  local c = clips.Pistol_Shoot or clips.Punch_Jab
  if c and a.inst then models.play(a.inst, c, false, 1.2); a.playing = "shoot"; a.busyUntil = khy.time() + 0.35 end
  hook.Run("CbShot", at, dir, damage, a.id, from, knock)
end

local function slap(a, e)
  if specOf(a).fists == "laser" or gunOf(a) then return shoot(a, e) end
  local dir = Vec(e.pos.x - a.pos.x, 0, e.pos.z - a.pos.z)
  dir = dir:length() > 0.01 and dir:normalized() or facing(a)
  a.yaw = math.deg(math.atan(dir.x, dir.z))
  local from = a.pos + Vec(0, 1.1, 0)
  local sp = specOf(a)
  local katana, melee = sp.inherent == "katana", meleeOf(a)
  -- a slap's swing, not a punch (G564; the clip is the rival's tune cpu.slapClip)
  local slapClip = clips[tune.text("cpu.slapClip", "Melee_Hook", "CPU slap clip", "The clip the rival and the buddies swing a slap with (an open-hand sweep; a jab reads as a punch)", nil)]
  local c = (katana or melee) and (clips.Sword_Attack or clips.Melee_Hook or clips.Punch_Cross) or (slapClip or clips.Melee_Hook or clips.Punch_Cross or clips.Punch_Jab)
  if c then models.play(a.inst, c, false, 1.4); a.playing = "slap"; a.busyUntil = khy.time() + 0.45 end
  -- through the slap hook, naming its one target (hits): each script then reacts in its own hook (a script
  -- may only change its own signs and bodies, so calling the rival's functions from here failed)
  -- super fists hit harder, the katana and a melee weapon too
  local x = (sp.damage_x or 1) * (katana and K.KATANA_X or 1) * (melee and K.MELEE_X or 1)
  hook.Run("CbSlap", from, dir, SLAP_PUSH * (sp.push_x or 1), SLAP_DAMAGE * x, math.max(K.SLAP_REACH, reachOf(a)), a.id, { hits = { [e.id] = true } })
  if math.random() < 0.6 then say(a, line("slap")) end
end

-- Its tool (Kees 10 Dec 14:41: the soldier "does not use its tools yet ... 2 weapons and 1 tool"): at a foe between
-- TOOL_MIN_M and TOOL_MAX_M, every TOOL_EVERY_S, thrown on an arc like the rival throws; a grenade goes off where it
-- lands, a C4 sticks and it sets it off C4_FUSE_S later. True when it threw.
local function useTool(a, e)
  local g = gearOf(a)
  local now = khy.time()
  if not g.tool or g.toolLeft <= 0 or now < (a.nextTool or 0) or not shared.cb.throwC4 then return false end
  local flat = flatDist(e.pos, a.pos)
  if flat < K.TOOL_MIN_M or flat > K.TOOL_MAX_M then return false end
  local it = items[g.tool]
  local hand = a.pos + Vec(0, 1.5, 0)
  local to = (e.pos + Vec(0, 0.5, 0)) - hand
  local speed = it.throw_speed or 11
  local t = math.max(0.3, flat / speed)
  local v = Vec(to.x / t, (to.y + 0.5 * 9.81 * t * t) / t, to.z / t)
  local way = Vec(to.x, 0, to.z):normalized()
  a.yaw = math.deg(math.atan(way.x, way.z))
  stop(a)
  local c = clips.Throw or clips.Punch_Cross or clips.Punch_Jab
  if c and a.inst then models.play(a.inst, c, false, 1.3); a.playing = "throw"; a.busyUntil = now + 0.5 end
  local sticks = it.place_m ~= nil -- (C4: it sticks; the grenade goes off where it hits)
  shared.cb.throwC4(hand + way * 0.4, v, it, a.id, not sticks)
  if sticks then
    local who = a.id
    timer.Simple(K.C4_FUSE_S, function() if shared.cb.detonate then shared.cb.detonate(who) end end)
  end
  g.toolLeft = g.toolLeft - 1
  if g.toolLeft <= 0 then g.tool, g.toolLeft = nil, 0 end
  a.nextTool = now + K.TOOL_EVERY_S
  print(string.format("ally: %s throws a %s at %s (%.1f m)", a.id, it.label or "tool", tostring(e.id), flat))
  return true
end

local dying = {} -- ally -> {at, ragdoll}: knocked out for good, poofs once its body is down (G570)
local unmark -- (the buddy kinds' marks, below)
local DEATH = tune.table("allyDeath", { MIN_S = 0.6, MAX_S = 3.0 }, "Buddy death")
local function poof(a)
  dying[a] = nil
  local at = a.inst and ragdoll and select(2, pcall(ragdoll.info, a.inst))
  local where = (type(at) == "table" and at.pelvis) or a.pos + Vec(0, 0.8, 0)
  if fx and fx.play then fx.play("confetti", where) end
  unmark(a)
  if a.inst then models.remove(a.inst); a.inst = nil end
  if a.sign then sign.remove(a.sign); a.sign = nil end
  if a.bubble then sign.remove(a.bubble); a.bubble = nil end
  if allies[a.id] == a then allies[a.id] = nil end
  print(string.format("ally: %s poofs", a.id))
end
hook.Add("Think", "cb.ally.dying", function()
  local now = khy.time()
  for a, d in pairs(dying) do
    local t = now - d.at
    local state
    if d.ragdoll and a.inst then
      local okInfo, info = pcall(ragdoll.info, a.inst)
      state = okInfo and info and info.state or nil
    end
    -- down and still (no longer flying), or starting to get up: gone; never later than MAX_S
    if t >= DEATH.MAX_S or (t >= DEATH.MIN_S and (not d.ragdoll or state == "rising" or state == "settling" or state == "animated")) then
      poof(a)
    end
  end
end)

local function knockOut(a, from, push, by)
  if a.out then return end
  a.out = true
  dropCrate(a)
  if a.item and shared.cb.buddyPut then shared.cb.buddyPut(a.item, a.pos); a.item = nil end
  stop(a)
  if a.capsule and character.valid(a.capsule) then character.remove(a.capsule) end
  a.capsule = nil
  say(a, line("out"))
  if shared.cb.feed then shared.cb.feed(a.title .. " got sent packing!") end
  print(string.format("ally: %s is out", a.id))
  hook.Run("CbBuddyOut", a.id, a.team, by) -- (the scoreboard: scoreboard.lua, G589)
  local ok = false
  if ragdoll and a.inst then
    ok = ragdoll.add(a.inst, { mass = 75, tuning = "knockout" })
    if ok then
      local dir = Vec(a.pos.x - from.x, 0, a.pos.z - from.z)
      dir = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, 1)
      ragdoll.hit(a.inst, a.pos + Vec(0, 1.5, 0), dir * math.max(push, 5) + Vec(0, 3, 0), { fall = true, from = from })
    end
  end
  -- it poofs the moment the body has come down, never getting up first (G570, Kees 10 Dec 22:19: "they stand still for a
  -- solid second before they disappear"): the knockout tuning stands a body up about a second after it lands
  dying[a] = { at = khy.time(), ragdoll = ok }
  -- G572 (Kees 10 Dec 22:21: "a dead body is a lost body ... the enemy ... should always have at least one ... if your
  -- body dies he disappears"): a buddy sent packing stays gone; a team with no player on it gets one normal buddy back
  -- when it drops under CPU_KEEP. (LOST_FOR_GOOD 0: the old way, a team buddy comes back so the sizes stay the same.)
  if K.LOST_FOR_GOOD ~= 1 then
    if not a.summoned and a.n then
      timer.Simple(K.TEAM_BACK_S, function()
        if not shared.cb.over and shared.cb.allyBack then shared.cb.allyBack(a.team, a.n) end
      end)
    end
  elseif not (shared.cb.hasPeople and shared.cb.hasPeople(a.team)) and not backing[a.team] then
    backing[a.team] = true
    timer.Simple(K.TEAM_BACK_S, function()
      backing[a.team] = nil
      if shared.cb.over or not shared.cb.allyBack then return end
      local alive = 0
      for _, b in pairs(allies) do if b.team == a.team and not b.out then alive = alive + 1 end end
      if alive >= K.CPU_KEEP then return end
      local n = 1
      while allies["cpu_" .. a.team .. "_" .. n] do n = n + 1 end
      print(string.format("ally: %s has %d buddies left: one parachutes back in", a.team, alive))
      shared.cb.allyBack(a.team, n)
    end)
  end
end

local function hit(a, push, from, big, who)
  if a.out or not from then return end
  if who and who ~= a.id then a.grudge, a.grudgeUntil = type(who) == "string" and who:match("^net%d+") or who, khy.time() + 5 end -- (a friend is "net<id>" here, their hit "net<id>p1")
  a.hp = a.hp - (big and 2 or 1)
  a.hitAt = khy.time() -- (the ally card shakes: ally_hud.lua)
  local dir = Vec(a.pos.x - from.x, 0, a.pos.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or facing(a) * -1
  dropCrate(a, dir * push * 0.6 + Vec(0, 2, 0))
  if a.hp <= 0 then return knockOut(a, from, push, who) end
  a.knock = dir * math.min(push, 8)
  a.stunUntil = khy.time() + (big and 1.4 or 0.6)
  stop(a)
  local c = clips.Hit_Head or clips.Hit_Chest
  if c and a.inst then models.play(a.inst, c, false, 1.3); a.playing = "flinch" end
  say(a, line("hit"))
end
shared.cb.allyHit = function(id, push, from, big)
  for _, a in pairs(allies) do if a.id == id then hit(a, push, from, big) end end
end
shared.cb.allies = function()
  local list = {}
  for _, a in pairs(allies) do
    if not a.out then
      list[#list + 1] = { id = a.id, team = a.team, pos = a.pos, carrying = a.held ~= nil, hp = math.max(0, a.hp), maxHp = HITS,
                          title = a.title, n = a.n, hitAt = a.hitAt, said = a.said, saidAt = a.saidAt, order = a.order,
                          state = a.state, summoned = a.summoned, inst = a.inst, playing = a.playing, kind = a.kind,
                          badge = specOf(a).badge or "regular", gear = gearOf(a), item = a.item,
                          inherent = specOf(a).inherent, weaponSlots = specOf(a).weapon_slots or 0 } -- (inst: the card portrait draws it)
    end
  end
  for _, p in ipairs(shared.cb.netAllies and shared.cb.netAllies.records() or {}) do -- (online, a joiner: the host's)
    list[#list + 1] = { id = p.id, team = p.team, pos = p.pos, carrying = p.held, hp = p.hp, maxHp = HITS, title = p.title, n = p.n,
                        order = p.order, state = "net", summoned = p.n == nil, inst = p.inst, playing = p.playing, kind = p.kind,
                        badge = specOf(p).badge or "regular", gear = gearOf(p), inherent = specOf(p).inherent,
                        weaponSlots = specOf(p).weapon_slots or 0 }
  end
  return list
end

-- ---------------------------------------------------------------- the buddy kinds' marks
-- Kees 15 Dec 21:35: "to differentiate the buddies ... the ninja buddy could have a headband ... the cyber buddy ... a
-- visor ... the soldier buddy ... a soldier helmet, and the superpower buddy just have a cape ... the regular buddy has
-- nothing". Editor-first: Inspector > Game settings > Buddy marks (x y z m and pitch yaw roll degrees in the bone's
-- space, scale; the model and bone in MARK_MODEL). A Synty attachment modelled at its place on a whole character (its box reaches over 0.9 m up) rides the
-- root bone ("root" below: the body's own frame) instead, as it was modelled. KHY_OPTION_BUDDY_MARKS=0: none (before).
-- Kees 15 Dec 23:39 picked: ninja = the Kids pack's samurai helmet (for now), cyborg = the Scifi Space junker helmet
-- with a red glowing visor strip, soldier = the Kids soldier helmet in green, super = the Viking cape in red. Helmets
-- are scaled to `width` m across (the mannequin's head: Synty heads are bigger) and their box middle put at the head.
local MARK_MODEL = { -- (the models and bones; the numbers below are editor settings)
  ninja = { model = "POLYGON_Kids/SM_Chr_Attach_Helmet_Samurai_01", bone = "head" },
  cyborg = { model = "POLYGON_Scifi_Space/SM_Chr_Attach_Junker_Helmet_Glass_01", bone = "head", visor = true },
  soldier = { model = "POLYGON_Kids/SM_Chr_Attach_Helmet_Soldier_01", bone = "head", color = Vec(0.28, 0.42, 0.16) },
  super = { model = "POLYGON_Viking_Realm/VikingRealm_Capes", bone = "spine_03", color = Vec(0.75, 0.08, 0.06) },
}
-- the mark's model for a buddy kind (ally_hud.lua puts its picture on the buddy's card: models.portrait draws only the
-- body copy itself, never what is attached to it, so the mark can't be in the portrait; ScriptBindings models.portrait)
shared.cb.buddyMark = function(kind)
  local m = MARK_MODEL[kind or "ally"]
  return m and m.model ~= "" and m.model or nil
end
-- x y z: m off the place it sits (helmets: their middle at the head's middle), width: m across (0: the scale as is)
local MARKS = tune.table("buddy_marks", {
  head_y = 1.62, -- m over the feet: the mannequin head's middle (helmets modelled on a whole Synty body ride the root)
  ninja = { x = 0, y = 0.03, z = 0, pitch = 0, yaw = 0, roll = 0, scale = 1, width = 0.27 },
  cyborg = { x = 0, y = 0.03, z = 0, pitch = 0, yaw = 0, roll = 0, scale = 1, width = 0.27 },
  soldier = { x = 0, y = 0.04, z = 0, pitch = 0, yaw = 0, roll = 0, scale = 1, width = 0.27 },
  super = { x = 0, y = 0, z = -0.12, pitch = 0, yaw = 0, roll = 0, scale = 1, width = 0 },
  visor = { x = 0, y = 0.0, z = 0.13, w = 0.17, h = 0.035, d = 0.02, glow = 3 }, -- the cyborg's red strip, from the helmet's middle
}, "Buddy marks")
local markModels = {}
local function markModel(kind)
  local m = MARK_MODEL[kind]
  if not m or not m.model or m.model == "" then return nil end
  if markModels[kind] == nil then
    local mm, why = models.load(m.model)
    markModels[kind] = mm or false
    if mm then
      local lo, hi = models.bounds(mm)
      local mid = (lo + hi) * 0.5
      print(string.format("ally: %s mark %s, box %.2f..%.2f m up, %.2f m wide, middle %.2f %.2f %.2f%s", kind, m.model, lo.y, hi.y,
        hi.x - lo.x, mid.x, mid.y, mid.z, hi.y > 0.9 and " (modelled on a whole body: rides the root)" or ""))
      markModels[kind] = { model = mm, whole = hi.y > 0.9, mid = mid, wide = math.max(0.01, hi.x - lo.x, hi.z - lo.z) }
    else
      print(string.format("ally: no %s mark (%s: %s)", kind, m.model, tostring(why)))
    end
  end
  return markModels[kind] or nil
end
local visorModel = models and models.load("models/visor_strip.obj") or nil
local visorLit = false
local marksOn = khy.option("buddy_marks") ~= "0" and slots ~= nil
markBuddy = function(inst, kind)
  if not (marksOn and inst) then return nil end
  local mm, m, at = markModel(kind), MARK_MODEL[kind], MARKS[kind]
  if not (mm and at) then return nil end
  local slot = "cb_mark_" .. kind
  local scale = (at.scale or 1) * (((at.width or 0) > 0) and (at.width / mm.wide) or 1)
  local off = Vec(at.x, at.y, at.z)
  local pos, rot = off, Vec(at.pitch, at.yaw, at.roll)
  -- a helmet modelled on a whole body: on the root, its middle at the mannequin's head (scaled about that middle)
  if mm.whole then pos = Vec(0, MARKS.head_y or 1.62, 0) + off - mm.mid * scale end
  local ok, why
  for _, bone in ipairs(mm.whole and { "root", "pelvis" } or { m.bone }) do
    ok, why = slots.add(inst, { name = slot, bone = bone, pos = (mm.whole and bone == "pelvis") and pos - Vec(0, 0.95, 0) or pos, rot = mm.whole and Vec(0, 0, 0) or rot })
    if ok then break end
  end
  if not ok then print("ally: " .. kind .. " mark slot not made: " .. tostring(why)) return nil end
  local item = models.spawn(mm.model, { pos = Vec(0, -80, 0), scale = scale })
  if not item then return nil end
  -- (Kees 16 Dec 00:33: a giant glowing box on the cyborg: slots.attach put every mark at scale 1, the spawn scale was
  -- dropped [proven by code, ModelModule::placeAttached]; the scale goes to the slot now)
  local held, why2 = slots.attach(inst, slot, item, scale)
  if not held then print("ally: " .. kind .. " mark not attached: " .. tostring(why2)); models.remove(item) return nil end
  if models.seeThrough then pcall(models.seeThrough, item, false) end
  if m.color and models.color then pcall(models.color, item, nil, m.color) end
  -- the cyborg's visor: a thin red strip that glows, in front of the helmet's middle (its own slot, same bone)
  local v = MARKS.visor
  if m.visor and visorModel and v then
    local vpos = (mm.whole and (Vec(0, MARKS.head_y or 1.62, 0) + off) or off) + Vec(v.x, v.y, v.z)
    local vslot = slot .. "_visor"
    if slots.add(inst, { name = vslot, bone = mm.whole and "root" or m.bone, pos = vpos, rot = mm.whole and Vec(0, 0, 0) or rot }) then
      local strip = models.spawn(visorModel, { pos = Vec(0, -80, 0), scale = Vec(v.w, v.h, v.d) })
      if strip and slots.attach(inst, vslot, strip, Vec(v.w, v.h, v.d)) then
        if not visorLit and models.glow then visorLit = pcall(models.glow, strip, "", Vec(v.glow, v.glow * 0.04, v.glow * 0.03)) end
        if models.seeThrough then pcall(models.seeThrough, strip, false) end
        markExtras[item] = strip
      elseif strip then models.remove(strip) end
    end
  end
  return item
end
unmark = function(a)
  if a.mark then
    if markExtras[a.mark] then models.remove(markExtras[a.mark]); markExtras[a.mark] = nil end
    models.remove(a.mark); a.mark = nil
  end
end

local function boughtId(team, kind)
  if (kind or "ally") == "ally" then return "ally_" .. team end -- (the regular one keeps its old id)
  return "ally_" .. team .. "_" .. kind
end
local function spawnAlly(team, at, extra, kind)
  if shared.cb.hostDecides then return nil end -- a joiner online: the host's buddies show as puppets (end of this file)
  local K2 = KINDS[kind or "ally"] or KINDS.ally
  local a = {
    id = extra and ("cpu_" .. team .. "_" .. extra) or boughtId(team, kind), team = team, summoned = not extra,
    n = extra, title = TEAM_NAME[team] .. (extra and ((shared.cb.hasPeople and shared.cb.hasPeople(team) and " buddy " or " CPU ") .. extra) or (" " .. (K2.item.label or "Buddy"):lower())), pos = nav.nearest(at) or at, yaw = 0, hp = HITS, state = "idle",
    knock = Vec(0, 0, 0), stunUntil = 0, busyUntil = 0, nextSlap = 0, nextSteal = 0, saidAt = 0,
    kind = extra and "ally" or (kind or "ally"), spec = extra and KINDS.ally.spec or K2.spec,
  }
  a.gear = newGear(a.spec)
  a.born = khy.time()
  local out = bases[team].gate and bases[team].gate.out
  if out then a.yaw = math.deg(math.atan(out.x, out.z)) end
  a.inst = body and models.spawn(body, { pos = a.pos, yaw = a.yaw + FRONT }) or nil
  paint(a.inst, team, a.spec)
  a.mark = markBuddy(a.inst, a.kind)
  if character then a.capsule = character.spawn { pos = a.pos, radius = 0.3, height = 1.8, solid = true } end
  allies[a.id] = a
  say(a, line("land"))
  if shared.cb.feed then shared.cb.feed(a.title .. " has landed!") end
  print(string.format("ally: %s landed at %.1f %.1f %.1f", a.id, a.pos.x, a.pos.y, a.pos.z))
  return a
end

-- one bought buddy of each kind a team
shared.cb.canSummon = function(team, kind)
  if not KINDS[kind] then return true end
  return not allies[boughtId(team, kind)] and not pending[team .. "/" .. kind]
end
shared.cb.summon = function(team, kind, at)
  if shared.cb.hostDecides then return false end -- (a joiner's order is the host's to deliver)
  if not KINDS[kind] or not shared.cb.canSummon(team, kind) then return false end
  if not nav.ready() then nav.build { radius = 0.45, height = 1.8, dynamic = true, cell = 0.15 } end -- (navmesh.lua builds it; as there: a door fits)
  local pad = bases[team].pad
  local land = nav.nearest(pad.stand or pad.centre) or (at or pad.centre)
  pending[team .. "/" .. kind] = true
  local label = (KINDS[kind].item.label or "Buddy")
  if shared.cb.announce then shared.cb.announce(TEAM_NAME[team]:upper() .. " " .. label:upper() .. " INCOMING!", "A " .. label:lower() .. " is parachuting onto the " .. TEAM_NAME[team]:lower() .. " base.", (teamColours(team))) end
  -- (summon is called from other scripts, crates.lua when the order's crates break: the drop is queued and made
  -- in this script's own hook, so its models are this script's)
  shared.cb.airDrop {
    model = body, team = team, at = land, height = 26, speed = 3.5, yaw = FRONT, clip = clips.Jump_Loop and "Jump_Loop" or "Idle_Loop",
    onLand = function(p, inst)
      if inst then models.remove(inst) end
      pending[team .. "/" .. kind] = nil
      if not shared.cb.over then spawnAlly(team, p, nil, kind) end
    end,
  }
  print(string.format("ally: %s ordered a %s buddy, coming down at %.1f %.1f", team, kind, land.x, land.z))
  return true
end

-- Extra CPU enemies: dropped one after another onto the CPU base's pad once the match runs (not while the setup waits)
local function dropEnemy(team, n)
  if shared.cb.hostDecides then return end -- (the host drops them; they show here as its puppets)
  if not nav.ready() then nav.build { radius = 0.45, height = 1.8, dynamic = true, cell = 0.15 } end
  local pad = bases[team].pad
  local side = Vec(((n % 2) * 2 - 1) * (1 + n * 0.6), 0, 0)
  local land = nav.nearest((pad.stand or pad.centre) + side) or pad.centre
  shared.cb.airDrop {
    model = body, team = team, at = land, height = 26, speed = 3.5, yaw = FRONT, clip = clips.Jump_Loop and "Jump_Loop" or "Idle_Loop",
    onLand = function(p, inst)
      if inst then models.remove(inst) end
      if not shared.cb.over then spawnAlly(team, p, n) end
    end,
  }
end
shared.cb.allyBack = dropEnemy
shared.cb.hasPeople = function(team)
  local yes = false
  shared.cb.each(function(p) if p.team == team then yes = true end end)
  return yes
end
-- Who drops in at the start: { {team, n}, ... }, the teams taking turns so every team fills at the same pace.
-- size: how many on every team; people: team -> people on it; cpuTeam: the rival's team (nil: no rival).
local function teamFill(size, people, cpuTeam, teams)
  local want = {}
  for _, team in ipairs(teams) do
    -- every team in play fills to the size: a base with nobody on it (green and yellow with four bases; BUILD n133:
    -- they stayed empty) gets a whole team of CPU buddies
    local have = (people[team] or 0) + (team == cpuTeam and 1 or 0)
    want[team] = { have = have, n = have }
  end
  local drops = {}
  for _ = 1, size do
    for _, team in ipairs(teams) do
      local w = want[team]
      if w and w.have < size then
        w.have, w.n = w.have + 1, w.n + 1
        drops[#drops + 1] = { team = team, n = w.n }
      end
    end
  end
  return drops
end
shared.cb.teamFill = teamFill -- (zz_proof's teams check)
do
  local setup = shared.cb.setup or {}
  -- KHY_OPTION_TEAM_SIZE=4 (tests; KHY_OPTION_ENEMIES, its old name, too)
  local size = tonumber(khy.option("team_size")) or tonumber(khy.option("enemies")) or setup.enemies or 1
  local rival = (setup.cpus or 1) > 0 and khy.option("rival") ~= "0"
  -- (G799, BUILD 97edafbf0 phone: Team size 3, no buddy and no "ally: team size" line) ally.lua loads before arena.lua
  -- (files load by name), so shared.cb.bases is not there yet on a match's first load: it was checked here and the
  -- buddies were never sent. PC runs only worked because setup.lua loaded the match a second time, with the first
  -- load's bases left in shared. The timer waits for the bases instead.
  if size > 0 then
    local drops, i, waitUntil
    timer.Create("cb.ally.enemies", 0.5, 0, function()
      if shared.cb.over or not (shared.cb.bases and next(shared.cb.bases)) then return end
      if not drops then
        local people, teams = {}, {}
        shared.cb.each(function(p) people[p.team] = (people[p.team] or 0) + 1 end)
        for team in pairs(shared.cb.bases) do teams[#teams + 1] = team end
        table.sort(teams)
        local rt = (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue") -- (G693)
        drops = teamFill(size, people, rival and bases[rt] and not people[rt] and rt or nil, teams)
        i = 0
        local per = {}
        for _, d in ipairs(drops) do per[d.team] = (per[d.team] or 0) + 1 end
        local parts = {}
        for _, team in ipairs(teams) do
          if per[team] then parts[#parts + 1] = string.format("%s +%d", team, per[team]) end
        end
        print(string.format("ally: team size %d: %s", size, #parts > 0 and table.concat(parts, ", ") or "nobody to add"))
      end
      waitUntil = waitUntil or khy.time() + 3
      if khy.time() < waitUntil then return end
      i = i + 1
      local d = drops[i]
      if not d then timer.Remove("cb.ally.enemies"); return end
      dropEnemy(d.team, d.n)
      waitUntil = khy.time() + 1
    end)
  end
end

-- ---------------------------------------------------------------- the plan, 4 times a second
local function setState(a, s, text)
  if a.state == s then return end
  a.state = s
  if text then say(a, text) end
end

-- A cart or a vehicle a buddy brings you (order "haul", Kees 10 Dec 16:49: "look at the cart ... tell the buddy ... a
-- vehicle, then he would drive it"): it walks to the cart's handle and pushes it to you, or gets in the vehicle and drives
-- it to you, then lets go beside you. a.haul = { kind = "cart" | "vehicle", ref, since, on }
local function haulAt(h)
  if h.kind == "cart" then return h.ref.pos end
  local ok, st = pcall(vehicle.state, h.ref.id)
  return ok and st and st.pos or nil, ok and st or nil
end
local function haulLetGo(a)
  local h = a.haul
  if not h then return end
  if h.kind == "cart" and h.on and shared.cb.cartFree then shared.cb.cartFree(h.ref, a.id) end
  if h.kind == "vehicle" and h.on then
    pcall(vehicle.drive, h.ref.id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
    h.ref.buddy = nil
    local _, st = haulAt(h)
    if st and st.right then
      local side = Vec(st.right.x, 0, st.right.z):normalized()
      local spot = st.pos - side * 2.2
      a.pos = nav.nearest(spot) or spot
    end
    if a.inst and models.visible then pcall(models.visible, a.inst, true) end
    a.losHidden = nil
  end
  a.haul, a.driving = nil, nil
end
local function driveTo(a, h, target, dt)
  local _, st = haulAt(h)
  if not st then return false end
  local to = Vec(target.x - st.pos.x, 0, target.z - st.pos.z)
  local f = st.forward and Vec(st.forward.x, 0, st.forward.z):normalized() or Vec(0, 0, 1)
  local r = Vec(f.z, 0, -f.x)
  if st.right then r = Vec(st.right.x, 0, st.right.z):normalized() end
  local ang = math.atan(to:dot(r), to:dot(f)) -- + : to the right
  local speed = st.speed or 0
  local now = khy.time()
  if math.abs(speed) < 0.6 and h.drivingSince and now - h.drivingSince > 1.0 then
    h.slowFor = (h.slowFor or 0) + dt
  else h.slowFor = 0 end
  if h.slowFor > K.DRIVE_STUCK_S then h.backUntil, h.slowFor = now + 1.4, 0 end
  local steer = math.max(-1, math.min(1, ang / 0.6))
  if h.backUntil and now < h.backUntil then
    vehicle.drive(h.ref.id, { throttle = -0.6, brake = 0, steer = -steer, handBrake = 0 })
  else
    local gas = speed > K.DRIVE_SPEED and 0 or (math.abs(ang) > 1.2 and 0.35 or 0.6)
    vehicle.drive(h.ref.id, { throttle = gas, brake = 0, steer = steer, handBrake = 0 })
  end
  h.drivingSince = h.drivingSince or now
  a.pos = st.seat or st.pos -- (rides along: its body hidden, its place the seat's)
  return true
end
shared.cb.buddyDriving = function(v) return v and v.buddy ~= nil end

local DEBUG = khy.option("ally_debug") == "1" -- test switch KHY_OPTION_ALLY_DEBUG=1: what it is doing, every 2 s
-- G578 (Kees 10 Dec 22:30: a buddy sent to attack with no weapon, none lying about, "builds a weapon first"): a buddy
-- with a free weapon slot and none in it takes a weapon lying within ARM_NEAR_M, else orders one at its team's computer
-- (the first of ally.armWith its pad pays for), slaps the yellow crates open and takes it. Then it attacks. True while
-- it is busy with that. a.arm = { key, step = "computer" | "crates", since, ids (items there before), nextHit, done }
local function takeForArm(a, p, now)
  a.arm = { done = true, since = now }
  a.want = { id = p.id, key = p.key, pos = p.pos, since = now }
  a.afterTake, a.order, a.leader, a.gotItem = "attack", "take", nil, nil
  stop(a)
  print(string.format("ally: %s goes for the %s to attack with", a.id, p.key))
  return true
end
local function armFirst(a, now)
  local sp = specOf(a)
  if K.ARM_FIRST ~= 1 or (sp.weapon_slots or 0) == 0 or #gearOf(a).weapons > 0 or (sp.inherent and sp.inherent ~= "fists")
    or sp.fists == "laser" then
    return false
  end
  local arm = a.arm
  if arm and arm.done then return false end
  if arm and now - arm.since > K.ARM_GIVE_UP_S then
    print(string.format("ally: %s gave up getting a %s after %.0f s", a.id, tostring(arm.key), now - arm.since))
    a.arm = { done = true, since = now }
    return false
  end
  local all = shared.cb.allPickups and shared.cb.allPickups() or {}
  if not arm then
    local best, bestD
    for _, p in ipairs(all) do
      local it, d = items[p.key], flatDist(p.pos, a.pos)
      if it and it.slot == "weapon" and d < K.ARM_NEAR_M and (not bestD or d < bestD) then best, bestD = p, d end
    end
    if best then return takeForArm(a, best, now) end
    local key
    if not shared.cb.building(a.team) then
      for k in string.gmatch(tune.text("ally.armWith", "pistol,sledgehammer,smg,shotgun", "Buddy builds",
        "The weapons a buddy sent to attack bare-handed orders, the first its pad pays for (item keys, comma between)", nil), "[%w_]+") do
        if items[k] and items[k].slot == "weapon" and shared.cb.canPay(a.team, items[k]) then key = k; break end
      end
    end
    if not key then a.arm = { done = true, since = now }; say(a, line("noArm")); return false end
    local ids = {}
    for _, p in ipairs(all) do ids[p.id] = true end
    a.arm = { key = key, step = "computer", since = now, ids = ids, nextHit = 0 }
    arm = a.arm
    setState(a, "arm")
    say(a, line("arm"))
    print(string.format("ally: %s has no weapon: it builds a %s first", a.id, key))
  end
  local base = bases[a.team]
  if not base then a.arm = { done = true, since = now }; return false end
  if arm.step == "computer" then
    local c = base.computer
    if not c or flatDist(c, a.pos) < 2.0 then
      stop(a)
      if c and shared.cb.order(a.team, arm.key) then arm.step = "crates"
      else a.arm = { done = true, since = now }; say(a, line("noArm")); return false end
    elseif not a.goal or flatDist(a.goal, c) > 1 then goTo(a, nav.nearest(c) or c) end
    return true
  end
  -- its weapon is out (on the pad, or down by parachute near it): it takes that one
  for _, p in ipairs(all) do
    if p.key == arm.key and not arm.ids[p.id] and flatDist(p.pos, base.pad.centre) < 14 then return takeForArm(a, p, now) end
  end
  local stand = base.pad.stand or base.pad.centre
  if shared.cb.building(a.team) and flatDist(a.pos, base.pad.centre) < 3.0 then
    stop(a)
    if now >= arm.nextHit then
      arm.nextHit = now + K.ARM_HIT_EVERY_S
      local dir = Vec(base.pad.centre.x - a.pos.x, 0, base.pad.centre.z - a.pos.z)
      dir = dir:length() > 0.01 and dir:normalized() or facing(a)
      a.yaw = math.deg(math.atan(dir.x, dir.z))
      local c = clips.Melee_Hook or clips.Punch_Jab
      if c and a.inst then models.play(a.inst, c, false, 1.4); a.playing = "slap"; a.busyUntil = now + 0.45 end
      shared.cb.hitCrates(a.pos + Vec(0, 1.0, 0), dir, 3.0, 3)
    end
  elseif flatDist(a.pos, stand) > 1.5 and (not a.goal or flatDist(a.goal, stand) > 1) then
    goTo(a, nav.nearest(stand) or stand)
  end
  return true
end

-- The engine's order board (order.*) holds each buddy's order too, by its body's character id, so the Ordered and
-- OrderDone hooks, node graphs and other scripts see what it was told (19 Dec, engine orders). Every order is one of
-- data/orders.json's, so the board keeps it as Chaos Buddies' own (it moves nobody); the brain below stays this file's.
local function boardOrder(a)
  if not (order and order.give) then return end
  local thing = a.capsule
  local want = thing and a.order or nil
  if thing == a.boardThing and want == a.boardOrder then return end
  if a.boardThing and a.boardThing ~= thing then order.done(a.boardThing, false) end -- (that body is gone: knocked out)
  if want then
    local ok, why = order.give(thing, want, nil, a.stayAt or a.attackAt)
    if not ok then print(string.format("ally: %s's %s order isn't on the board (%s)", a.id, want, tostring(why))) end
  end
  a.boardThing, a.boardOrder = thing, want
end

local function decide(a)
  boardOrder(a)
  if a.out or shared.cb.over then return stop(a) end
  local now = khy.time()
  if DEBUG and now - (a.debugAt or 0) > 2 then
    a.debugAt = now
    local c = a.crate
    print(("ally %s: %s at %.1f %.1f %.1f, crate %s, goal %s, path %s, held %s"):format(a.team, tostring(a.state), a.pos.x, a.pos.y, a.pos.z,
      c and ("%.1f %.1f %.1f"):format(c.pos.x, c.pos.y, c.pos.z) or "-", a.goal and tostring(a.goal) or "-", a.path and #a.path or "-", tostring(a.held ~= nil)))
  end
  if now < a.stunUntil then return end
  local home = bases[a.team].pad

  -- an order from its team's player (the D-pad, below): attack, defend, follow, or fetch
  if a.order == "attack" and not a.held and armFirst(a, now) then return end
  if a.order == "attack" and not a.held then
    local e2 = foeToAttack(a)
    if e2 then
      if a.state ~= "attack" then a.chaseSince = now; setState(a, "attack") end
      a.attacking = e2 -- (zz_buddyctl.lua logs how far its foe is)
      if useTool(a, e2) then return end
      if flatDist(e2.pos, a.pos) < reachOf(a) and now >= a.nextSlap then
        a.nextSlap = now + SLAP_EVERY
        stop(a)
        return slap(a, e2)
      end
      if holdClose(a, e2) then return end
      if not a.goal or flatDist(a.goal, e2.pos) > 1 then goTo(a, nav.nearest(e2.pos) or e2.pos) end
      return
    end
    -- sent to a spot (a ping) and no one there yet: it goes there and waits for them
    if a.attackAt then
      if a.state ~= "attack" then setState(a, "attack") end
      a.attacking = nil
      if flatDist(a.pos, a.attackAt) > 2 and not a.goal then goTo(a, nav.nearest(a.attackAt) or a.attackAt) end
      return
    end
    -- no one to slap: raid the nearest enemy pad (pickCrate steals with no wait)
    a.nextSteal = 0
  end
  if a.order == "follow" and not a.held then
    local lead = leaderOf(a.leader)
    if lead then
      local e2 = threat(a)
      if e2 and flatDist(e2.pos, lead.pos()) < K.GUARD_SELF_M + 2 then -- a foe on its leader: slap it
        if useTool(a, e2) then return end
        if flatDist(e2.pos, a.pos) < reachOf(a) and now >= a.nextSlap then
          a.nextSlap = now + SLAP_EVERY
          stop(a)
          return slap(a, e2)
        end
        if holdClose(a, e2) then return end
        goTo(a, nav.nearest(e2.pos) or e2.pos)
        return
      end
      if a.state ~= "follow" then setState(a, "follow") end
      -- its own spot round you (PC check 10 Dec: all in one line behind you, hidden by you): behind left, behind right,
      -- behind, to the sides, by its place among your buddies
      local SPOTS = { { -0.65, -0.75 }, { 0.65, -0.75 }, { 0, -1 }, { -1, 0.1 }, { 1, 0.1 } } -- (times FOLLOW_BACK_M)
      local sp2 = SPOTS[((a.followSlot or 1) - 1) % #SPOTS + 1]
      sp2 = { sp2[1] * K.FOLLOW_BACK_M, sp2[2] * K.FOLLOW_BACK_M }
      local f = lead.facing and lead.facing() or Vec(0, 0, 1)
      f = Vec(f.x, 0, f.z):length() > 0.01 and Vec(f.x, 0, f.z):normalized() or Vec(0, 0, 1)
      local right = Vec(f.z, 0, -f.x)
      local at = lead.pos() + right * sp2[1] + f * sp2[2]
      -- your speed (flat, smoothed over ~0.1 s steps): it moves at least that fast while it is off its spot (G632)
      local lp = lead.pos()
      if a.leadAt and now - a.leadT >= 0.1 then
        local step = Vec(lp.x - a.leadAt.x, 0, lp.z - a.leadAt.z)
        local v = step:length() / (now - a.leadT)
        a.leadV = a.leadV and (a.leadV * 0.5 + v * 0.5) or v
        if step:length() > 0.01 then a.leadDir = step:normalized() end
        a.leadAt, a.leadT = lp, now
      elseif not a.leadAt or now - a.leadT > 1 then a.leadAt, a.leadT, a.leadV, a.leadDir = lp, now, nil, nil end
      -- (G692 round 2) you on the move: matched from FOLLOW_STOP_M, not FOLLOW_M
      local moving = FOLLOW_SPRINT and (K.FOLLOW_MOVING or 0) ~= 0 and a.leadV and a.leadV > K.FOLLOW_MOVING_MPS
      local behind = flatDist(at, a.pos) - (moving and K.FOLLOW_STOP_M or K.FOLLOW_M)
      a.rush = behind > 0 and 1 + (K.FOLLOW_RUSH - 1) * math.min(1, behind / math.max(K.FOLLOW_RUSH_M, 0.1)) or 1
      if FOLLOW_MATCH and K.FOLLOW_MATCH ~= 0 and (behind > 0 or moving) and a.leadV then
        local own = FOLLOW_SPRINT and SPEED * (specOf(a).speed or 1) or SPEED -- (G692: the share of its own speed)
        local extra, full = K.FOLLOW_MATCH_EXTRA, K.FOLLOW_MATCH_M
        if moving then extra, full = K.FOLLOW_MOVING_EXTRA or extra, K.FOLLOW_MOVING_MATCH_M or full end -- (G692 r3)
        local share = a.leadV / own * (1 + extra * math.min(1, math.max(0, behind) / math.max(full, 0.1)))
        local cap = FOLLOW_SPRINT and K.FOLLOW_MATCH_MAX or math.min(K.FOLLOW_MATCH_MAX, 2.0)
        a.rush = math.min(math.max(cap, K.FOLLOW_RUSH), math.max(a.rush, share))
      end
      local off = flatDist(at, a.pos)
      if moving or off > K.FOLLOW_M or (a.followGoing and off > K.FOLLOW_STOP_M) then
        a.followGoing = true
        -- (G692 round 2) on the move: the spot a moment of your motion ahead, the goal kept fresh
        local aim = (moving and a.leadDir) and (at + a.leadDir * (a.leadV * K.FOLLOW_LEAD_S)) or at
        local regoal = moving and K.FOLLOW_REGOAL_M or math.min(1.5, math.max(K.FOLLOW_STOP_M, off * 0.5))
        if not a.goal or flatDist(a.goal, aim) > regoal then goTo(a, nav.nearest(aim) or aim) end
      else a.followGoing = nil; stop(a) end
      return
    end
  end

  -- a cart or vehicle it brings you
  if a.order == "haul" and a.haul and not a.held then
    local h = a.haul
    local lead = leaderOf(a.leader)
    local back = function(word)
      haulLetGo(a)
      if word then say(a, line(word)) end
      a.order, a.afterHaul = a.afterHaul or "follow", nil
      stop(a)
    end
    local at = haulAt(h)
    if not (lead and lead.playing() and at) or now - h.since > K.HAUL_GIVE_UP_S then return back("noHaul") end
    -- you got in it or took the cart yourself: it is yours now
    if h.kind == "vehicle" and shared.cb.myVehicle and (shared.cb.myVehicle("p1") == h.ref or shared.cb.myVehicle("p2") == h.ref) then return back() end
    if h.kind == "cart" and h.ref.by and h.ref.by ~= a.id then return back("noHaul") end
    local target = lead.pos()
    if not h.on then
      if a.state ~= "haul" then setState(a, "haul") end
      local grab = h.kind == "cart" and shared.cb.cartHandle and shared.cb.cartHandle(h.ref) or at
      if flatDist(grab, a.pos) < (h.kind == "cart" and 1.2 or 3.0) then
        stop(a)
        if h.kind == "cart" then
          if not (shared.cb.cartHoldBy and shared.cb.cartHoldBy(h.ref, a.id)) then return back("noHaul") end
        else
          if h.ref.buddy and h.ref.buddy ~= a.id then return back("noHaul") end
          h.ref.buddy = a.id
          a.driving = h
          if a.inst and models.visible then pcall(models.visible, a.inst, false) end
        end
        h.on = true
        print(string.format("ally: %s took the %s to bring it to %s", a.id, h.ref.key or h.kind, a.leader))
      elseif not a.goal or flatDist(a.goal, grab) > 1.0 then goTo(a, nav.nearest(grab) or grab) end
      return
    end
    if flatDist(at, target) < (h.kind == "cart" and K.HAUL_CART_M or K.HAUL_CAR_M) then
      print(string.format("ally: %s brought the %s to %s", a.id, h.ref.key or h.kind, a.leader))
      return back("hauled")
    end
    if h.kind == "cart" then
      local near = target + (a.pos - target):normalized() * 1.5
      if not a.goal or flatDist(a.goal, near) > 1.5 then goTo(a, nav.nearest(near) or near) end
    end
    -- (a vehicle drives in the walk Think, every frame)
    return
  end

  -- an item it was sent for (Kees 10 Dec: "point at an item ... assign a buddy to pick it up"): there, it takes it; one it
  -- can use it keeps (a weapon in a free weapon slot, a tool it throws), anything else it brings to whoever sent it
  -- (Kees 10 Dec 14:41: "they can still order, of course, but they can just not equip it")
  if a.order == "take" and not a.held then
    local back = function() a.order, a.want, a.afterTake = a.afterTake, nil, nil; stop(a) end
    if a.gotItem then
      local key = a.gotItem
      a.gotItem, a.want = nil, nil
      if canEquip(a, key) then equipBuddy(a, key); say(a, line("gotItem")); return back()
      else a.item = key; say(a, line("cantEquip")) end
    end
    local lead = leaderOf(a.leader)
    if a.item then
      if not (lead and lead.playing()) then shared.cb.buddyPut(a.item, a.pos); a.item = nil; return back() end
      local at = lead.pos()
      if flatDist(at, a.pos) < 2.0 then
        shared.cb.buddyPut(a.item, a.pos + (at - a.pos) * 0.5)
        print(string.format("ally: %s brought %s to %s", a.id, a.item, a.leader))
        a.item = nil
        say(a, line("dropped"))
        return back()
      end
      if a.state ~= "bring" then setState(a, "bring") end
      if not a.goal or flatDist(a.goal, at) > 1.5 then goTo(a, nav.nearest(at) or at) end
      return
    end
    local w = a.want
    if not w or now - (w.since or now) > K.TAKE_GIVE_UP_S then return back() end
    if a.state ~= "take" then setState(a, "take") end
    -- in reach as a player's is (1.8 m), or as near as its path gets it (PC check 10 Dec: the cyborg stopped short of
    -- the grenade and waited there until it gave up)
    local dw = flatDist(w.pos, a.pos)
    if dw < 1.8 or (not a.goal and w.tried and dw < 3.5) then
      stop(a)
      if not w.askedAt then
        w.askedAt = now
        shared.cb.buddyTake(w.id, function(key) a.gotItem = key end) -- (done in items.lua's Think: it only marks it)
      elseif now - w.askedAt > 1.5 then
        say(a, line("noItem")) -- someone took it first
        return back()
      end
      return
    end
    -- stuck short of it (PC check 10 Dec, 0019: the soldier's path ended 8.6 m off the grenade and it stood there until
    -- it gave up): no metre closer in TAKE_STUCK_S, it says so and goes back to what it did
    if not w.bestD or dw < w.bestD - 1 then w.bestD, w.bestAt = dw, now
    elseif now - (w.bestAt or now) > K.TAKE_STUCK_S then
      -- first a fresh path straight to it (PC check 0022: the same grenade one buddy fetched, another gave up on 8.5 m
      -- off), then it hands the job to a buddy that hasn't tried yet
      if not w.repathed then
        w.repathed, w.bestAt = true, now
        stop(a)
        goTo(a, w.pos)
        print(string.format("ally: %s finds another way to the %s (%.1f m off)", a.id, tostring(w.key), dw))
        return
      end
      print(string.format("ally: %s can't reach the %s (%.1f m off)", a.id, tostring(w.key), dw))
      say(a, line("cantReach"))
      local skip = w.skip or {}
      skip[a.id] = true
      local lead2 = leaderOf(a.leader)
      back()
      for _, b in ipairs(shared.cb.buddiesOf and shared.cb.buddiesOf(a.team) or {}) do
        if not skip[b.id] and not b.item and b.order ~= "take" then
          print(string.format("ally: %s passes the %s on to %s", a.id, tostring(w.key), b.id))
          shared.cb.giveOrder(a.leader or "p1", b, "take", lead2, { id = w.id, key = w.key, pos = w.pos, skip = skip })
          break
        end
      end
      return
    end
    if not a.goal or flatDist(a.goal, w.pos) > 1 then goTo(a, nav.nearest(w.pos) or w.pos); w.tried = true end
    return
  end

  -- guard first (a fetch or stay order only stands up for itself: whoever hit it, a thief right by it)
  local e = threat(a)
  if e and (a.order == "fetch" or a.order == "stay") and flatDist(e.pos, a.pos) > K.GUARD_SELF_M then e = nil end
  if e and not a.held and useTool(a, e) then return end
  if e and not a.held then
    if a.state ~= "guard" then a.chaseSince = now; setState(a, "guard", line("guard")) end
    a.target = e
    if flatDist(e.pos, a.pos) < reachOf(a) and now >= a.nextSlap then
      a.nextSlap = now + SLAP_EVERY
      a.chaseSince = now
      stop(a)
      return slap(a, e)
    end
    if holdClose(a, e) then return end
    if now - a.chaseSince > K.GIVE_UP_S then
      a.chaseSince = now + 5 -- a breather before it tries again
    elseif not a.goal or flatDist(a.goal, e.pos) > 1 then
      goTo(a, nav.nearest(e.pos) or e.pos)
    end
    return
  end
  if a.state == "guard" then setState(a, "idle") end

  -- carrying: bring it home
  if a.held then
    if flatDist(a.pos, home.centre) < 2.9 then
      dropCrate(a, Vec(0, 0, 0)) -- next to the pad: it snaps into the stack (crates.lua)
      say(a, line("home"))
      return setState(a, "idle")
    end
    if not a.goal then goTo(a, nav.nearest(home.stand) or home.centre) end
    return
  end

  -- stay: it holds where it was told (guard above), back there when it was pushed off
  if a.order == "stay" then
    if a.crate then a.crate.claimedBy, a.crate = nil, nil end
    if a.state ~= "stay" then setState(a, "stay") end
    local at = a.stayAt or a.pos
    if flatDist(a.pos, at) > 1.5 and not a.goal then goTo(a, nav.nearest(at) or at) end
    return
  end

  -- defend: no crate runs, it waits on the pad's edge for whoever comes (guard above)
  if a.order == "defend" then
    if a.crate then a.crate.claimedBy, a.crate = nil, nil end
    if a.state ~= "defend" then setState(a, "defend") end
    if flatDist(a.pos, home.centre) > 3.5 and not a.goal then goTo(a, nav.nearest(home.stand) or home.centre) end
    return
  end

  -- fetch
  if not (a.crate and shared.cb.crates[a.crate] and (a.crate.state == "rest" or a.crate.state == "stack") and not a.crate.build) then
    if a.crate then a.crate.claimedBy = nil end
    local c, stolen = pickCrate(a)
    a.crate, a.stealing = c, stolen
    if c then c.claimedBy = a.id end
  end
  local c = a.crate
  if c then
    if a.state ~= "fetch" then setState(a, "fetch", a.stealing and line("steal") or line("fetch")) end
    -- No closer in FETCH_STUCK_S (it can't get there: up on a platform, behind rubble): leave that crate a while.
    local d = flatDist(c.pos, a.pos)
    if a.fetchOf ~= c then a.fetchOf, a.fetchBest, a.fetchAt = c, d, now end
    if d < a.fetchBest - 0.5 then a.fetchBest, a.fetchAt = d, now end
    if now - a.fetchAt > K.FETCH_STUCK_S then
      a.unreachable = a.unreachable or {}
      a.unreachable[c] = now + K.FETCH_SKIP_S
      c.claimedBy, a.crate, a.fetchOf = nil, nil, nil
      stop(a)
      return
    end
    -- the path's end can stop short of the crate (G560, Kees 10 Dec 22:05: "I assigned a body to pick up a crate, but he
    -- cannot pick it up"): the navmesh point nearest the spot beside a crate by the pad, the computer or a wall lay over a
    -- metre off, the walk counts 1 m as there, and it stood out of reach until it gave the crate up. Close in on it straight.
    if d >= K.GRAB_M and d < K.CLOSE_IN_M and not a.path and math.abs(c.pos.y - a.pos.y) < 2.2 then
      a.goal, a.approach = nil, Vec(c.pos.x, a.pos.y, c.pos.z)
      return
    end
    if d < K.GRAB_M and math.abs(c.pos.y - a.pos.y) < 2.2 then
      a.approach = nil
      if a.stealing then a.nextSteal = now + K.STEAL_EVERY end
      c.claimedBy = nil
      a.crate = nil
      shared.cb.grab(c, a.id)
      a.held = c
      return goTo(a, nav.nearest(home.stand) or home.centre)
    end
    -- walk to the ground beside it (nav.nearest of the crate itself can be the top of the stack it is in: a path
    -- there stops short at the pile, and it waited there for ever; PC test 2026-11-30)
    local side = Vec(a.pos.x - c.pos.x, 0, a.pos.z - c.pos.z)
    side = side:length() > 0.01 and side:normalized() or Vec(1, 0, 0)
    local beside = Vec(c.pos.x, a.pos.y, c.pos.z) + side * (shared.cb.crateSize() * 0.5 + 0.45)
    if not a.goal or flatDist(a.goal, beside) > 1 then goTo(a, nav.nearest(beside) or beside) end
    return
  end

  -- nothing to do: wait by the pad
  if a.state ~= "idle" then setState(a, "idle") end
  if flatDist(a.pos, home.centre) > 5 and not a.goal then goTo(a, nav.nearest(home.stand) or home.centre) end
  if now - a.saidAt > 20 and math.random() < 0.3 then say(a, line("idle")) end
end
timer.Create("cb.ally.think", 0.25, 0, function()
  for _, a in pairs(allies) do decide(a) end
end)

-- ---------------------------------------------------------------- every frame: walk, body, held crate
-- Straight at the goal, over whatever is in the way: a superpower buddy flies (hover over the highest thing on its way),
-- a ninja walks up and along walls when the way round is shut (Kees 10 Dec). The height under it is read a little
-- ahead (its own capsule stands where it is).
local function overTo(a, goal, dt, hover)
  local sp = specOf(a)
  local to = Vec(goal.x - a.pos.x, 0, goal.z - a.pos.z)
  local d = to:length()
  local function topAt(x, z)
    local hit = physics.raycast(Vec(x, a.pos.y + 30, z), Vec(0, -1, 0), 60)
    return hit and hit.pos and hit.pos.y or 0
  end
  if d < 0.3 then
    a.goal, a.path = nil, nil
    a.pos = Vec(a.pos.x, a.pos.y + (topAt(a.pos.x, a.pos.z) - a.pos.y) * math.min(1, 8 * dt), a.pos.z)
    return play(a, "Idle_Loop")
  end
  local dir = to * (1 / d)
  local step = math.min(SPEED * (sp.speed or 1) * (a.held and CARRY or 1) * dt, d)
  -- the height ahead: the highest of three looks up to CLIMB_LOOK_M on (PC check 10 Dec: one look 0.45 m ahead saw a
  -- wall too late, so the ninja rose only part way and went through it at ground height)
  local want = -math.huge
  for _, f in ipairs({ 0.25, 0.6, 1 }) do
    local q = a.pos + dir * (step + HOP.CLIMB_LOOK_M * f)
    want = math.max(want, topAt(q.x, q.z))
  end
  local face = math.deg(math.atan(dir.x, dir.z))
  a.yaw = a.yaw + (((face - a.yaw + 540) % 360) - 180) * math.min(1, 10 * dt)
  if not hover and want - a.pos.y > 0.3 then
    -- a wall in front: up it first, standing at its foot (no step through it)
    if not a.climbing then a.climbing = true; print(string.format("ally: %s climbs a %.1f m wall", a.id, want - a.pos.y)) end
    a.pos = Vec(a.pos.x, math.min(want, a.pos.y + HOP.CLIMB_MPS * dt), a.pos.z)
    return play(a, (clips.Climb_Loop and "Climb_Loop") or (clips.Jump_Loop and "Jump_Loop") or "Idle_Loop")
  end
  a.climbing = nil
  if hover and d > 2.0 then want = want + (sp.hover_m or 1.2) end
  local y = a.pos.y + (want - a.pos.y) * math.min(1, (want > a.pos.y and 10 or 5) * dt)
  a.pos = Vec(a.pos.x + dir.x * step, y, a.pos.z + dir.z * step)
  local up = y - topAt(a.pos.x, a.pos.z) > 0.35
  play(a, (up and clips.Jump_Loop) and "Jump_Loop" or (a.held and "Walk_Loop" or "Jog_Fwd_Loop"))
end

local function walk(a, dt)
  if a.knock:length() > 0.05 then
    a.pos = nav.move(a.pos, a.pos + a.knock * dt) or a.pos
    a.knock = a.knock * math.max(0, 1 - 4 * dt)
  end
  local now = khy.time()
  if now < a.stunUntil or now < a.busyUntil then return end
  local sp = specOf(a)
  if sp.flies and a.goal then return overTo(a, a.goal, dt, true) end -- (flies: no paths)
  if a.approach and not a.path and not a.goal then -- the last steps to a crate, straight (G560)
    local to = Vec(a.approach.x - a.pos.x, 0, a.approach.z - a.pos.z)
    if to:length() > K.GRAB_M * 0.8 then
      local dir = to:normalized()
      local was = a.pos
      a.pos = nav.move(a.pos, a.pos + dir * math.min(SPEED * (sp.speed or 1) * dt, to:length())) or a.pos
      local want = math.deg(math.atan(dir.x, dir.z))
      a.yaw = a.yaw + (((want - a.yaw + 540) % 360) - 180) * math.min(1, 10 * dt)
      if (a.pos - was):length() > 0.001 then return play(a, "Jog_Fwd_Loop", rateFor("Jog_Fwd_Loop", SPEED * (sp.speed or 1))) end
    end
    a.approach = nil
  end
  if a.goal and now - a.pathAt > 1.0 then goTo(a, a.goal) end
  local c = a.path and a.path[a.corner]
  if not c then
    if a.goal and flatDist(a.goal, a.pos) < 1 then a.goal = nil end -- there; else (at its door) the next repath goes on
    -- The path stops at a ledge (the arena's middle stage is 1.55 m up and the navmesh has no way onto it, so it stood
    -- at its foot for ever; PC test 2026-11-30): it climbs up or hops down to the ground just past the edge, as you do.
    -- (not a ninja: it climbs, below; PC check 10 Dec: the hop fired mid-climb and dropped it through the wall)
    if not sp.no_jump and not sp.wall_walk and a.goal and math.abs(a.goal.y - a.pos.y) > HOP.HOP_MIN_M and now - (a.hopAt or 0) > 0.8 then
      local dir = Vec(a.goal.x - a.pos.x, 0, a.goal.z - a.pos.z)
      if dir:length() > 0.05 then
        local past = a.pos + dir:normalized() * HOP.HOP_REACH_M
        local q = nav.nearest(Vec(past.x, a.goal.y, past.z))
        if q and math.abs(q.y - a.goal.y) < 0.4 and math.abs(q.y - a.pos.y) <= HOP.HOP_MAX_M and flatDist(q, a.pos) < HOP.HOP_REACH_M + 0.6 then
          a.hopAt = now
          a.pos = q
          if clips.Jump_Loop then models.play(a.inst, clips.Jump_Loop, false, 1.6); a.playing = "hop"; a.busyUntil = now + 0.35 end
          goTo(a, a.goal)
          return
        end
      end
    end
    -- a ninja: the way round is shut (no path on): up the wall and over (Kees 10 Dec: "the ninja one can walk on walls")
    if sp.wall_walk and a.goal and flatDist(a.goal, a.pos) > 1.2 then return overTo(a, a.goal, dt, false) end
    return play(a, "Idle_Loop")
  end
  local to = Vec(c.x - a.pos.x, 0, c.z - a.pos.z)
  local last = a.corner >= #a.path
  if to:length() < (last and 0.25 or 0.05) then
    a.corner = a.corner + 1
    if last then
      a.path = nil
      if a.goal and flatDist(a.goal, a.pos) < 1 then a.goal = nil end
    end
    return
  end
  local dir = to:normalized()
  local speed = SPEED * (sp.speed or 1) * (a.held and CARRY or 1) * (a.order == "follow" and a.rush or 1)
  local was = a.pos
  -- its own door swinging open toward it: it waits out of the leaf's way (door.lua waitAt; Kees 15 Dec 22:17)
  local step = a.pos + dir * math.min(speed * dt, to:length())
  local door = shared.cb.door
  if door and door.waitAt then
    local wait, why = door.waitAt(a.team, a.pos, step, a.held ~= nil)
    if wait then
      a.doorWaitFrom = a.doorWaitFrom or now
      if now - a.doorWaitFrom < door.waitS() then
        if not a.doorWaitSaid then a.doorWaitSaid = true; print("ally: " .. a.id .. " " .. why) end
        return play(a, "Idle_Loop")
      end
    else
      a.doorWaitFrom, a.doorWaitSaid = nil, nil
    end
  end
  a.pos = nav.move(a.pos, step) or a.pos
  if not last and to:length() < 0.3 and (a.pos - was):length() < 0.002 then a.corner = a.corner + 1 end
  -- stuck (G543: under 1 m in 1 s on a path, nav.stuck): a new path; the third time in a row it gives this goal up
  if shared.cb.navDebrisOn and shared.cb.navDebrisOn() then
    local stuck, times = nav.stuck(a.id, a.pos, true)
    if stuck then
      print(string.format("ally: %s stuck at %.1f %.1f (%d), %s", a.id, a.pos.x, a.pos.z, times, times >= 3 and "gives up" or "a new path"))
      if times >= 3 then nav.stuck(a.id, false); stop(a) else goTo(a, a.goal) end
      return
    end
  end
  local want = math.deg(math.atan(dir.x, dir.z))
  local turn = ((want - a.yaw + 540) % 360) - 180
  a.yaw = a.yaw + turn * math.min(1, 10 * dt)
  -- (G692: the sprint clip from SPRINT_FROM_MPS, the jog again under SPRINT_BACK_MPS)
  if FOLLOW_SPRINT and clips.Sprint_Loop and not a.held then
    if speed >= K.SPRINT_FROM_MPS then a.sprinting = true elseif speed < K.SPRINT_BACK_MPS then a.sprinting = false end
  else a.sprinting = false end
  local name = a.held and "Walk_Loop" or (a.sprinting and "Sprint_Loop" or "Jog_Fwd_Loop")
  play(a, name, rateFor(name, speed)) -- (feet at the move's pace)
end

local function doors(a)
  local door = shared.cb.door
  if not door or not bases[a.team].door then return end
  local dist = flatDist(door.pos(a.team), a.pos)
  if dist < math.max(2.4, door.cpuOpenM and door.cpuOpenM() or 2.4) and not door.isOpen(a.team) then
    door.set(a.team, true, a.pos)
    a.openedDoor = true
    a.pathAt = 0 -- a new path through it at once (the navmesh lets it through a moment later)
  elseif a.openedDoor and dist > 4 then
    if door.isOpen(a.team) then door.set(a.team, false) end -- shuts it behind itself
    a.openedDoor = false
  end
end

hook.Add("Think", "cb.ally.walk", function(dt)
  dt = dt or 1 / 60
  for _, a in pairs(allies) do
    if not a.out then
      local h = a.haul
      if a.driving and h and h.on and h.kind == "vehicle" then
        local lead = leaderOf(a.leader)
        if lead then driveTo(a, h, lead.pos(), dt) end
        -- (its capsule out of the way while it sits in the vehicle: under the map)
        if a.capsule and character.valid(a.capsule) then character.teleport(a.capsule, a.pos - Vec(0, 60, 0)) end
      else
        doors(a)
        walk(a, dt)
        if h and h.on and h.kind == "cart" and shared.cb.cartPushBy then shared.cb.cartPushBy(h.ref, a.pos, a.yaw, dt) end
        if a.inst then models.move(a.inst, a.pos, a.yaw + FRONT) end
        -- a foe's buddy out of your character's sight is not drawn through a see-through wall (los.lua, G507), nor what it
        -- carries (G620)
        local hide = shared.cb.hiddenFromView and shared.cb.hiddenFromView(a.id, a.pos, a.team, shared.cb.losCopies and shared.cb.losCopies(a.inst, a.held and a.held.inst) or a.inst) or false
        if shared.cb.losFades then a.losHidden = hide -- the engine fades its body (sight.*, G597)
        elseif a.inst and models.visible and a.losHidden ~= hide then a.losHidden = hide; pcall(models.visible, a.inst, not hide) end
        if a.capsule and character.valid(a.capsule) then character.teleport(a.capsule, a.pos) end
      end
      if a.held and a.held.inst and shared.cb.showCarried then shared.cb.showCarried(a.held, holdAt(a), a.yaw) end
    end
    if a.out and a.haul then haulLetGo(a) end -- (knocked out at the wheel: it stops there)
    if a.sign and sign.move then sign.move(a.sign, a.pos + Vec(0, 2.3, 0)) end
    if a.bubble then
      if a.out or khy.time() > (a.bubbleUntil or 0) then sign.remove(a.bubble); a.bubble = nil
      else sign.move(a.bubble, a.losHidden and Vec(0, -100, 0) or (a.pos + Vec(0, SAY.HEIGHT, 0))) end
    end
  end
end)

-- ---------------------------------------------------------------- getting hit
local function inCone(a, from, dir, reach, cone)
  local off = a.pos + Vec(0, 1.1, 0) - from
  local flat = Vec(off.x, 0, off.z)
  return flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > cone
end
hook.Add("CbSlap", "cb.ally", function(from, dir, push, _, reach, who, how)
  if not (from and dir and reach) then return end
  local aiSlap = who == "rival" or (type(who) == "string" and (who:sub(1, 5) == "ally_" or who:sub(1, 4) == "cpu_"))
  for _, a in pairs(allies) do
    if who ~= a.id and not (who == "rival" and a.team == (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue")) then
      local struck
      if aiSlap and how and how.hits then struck = how.hits[a.id] -- an AI slap names its one target
      else struck = (how and how.hits and how.hits[a.id]) or inCone(a, from, dir, reach, 0.4) end
      if struck then
        -- down by the slap rules (G567, knockout.lua slapVerdict)
        local down = shared.cb.slapVerdict and shared.cb.slapVerdict(a.id, how) ~= nil
          or (not shared.cb.slapVerdict and ((push or 0) >= 7 or (how and (how.sweet or how.air or how.slide))))
        hit(a, push or 4, from, down, who)
        if shared.cb.hitFeedback then shared.cb.hitFeedback(a.id, a.pos + Vec(0, 1.2, 0), from, who, (push or 4) / 10) end -- (hit_feedback.lua)
      end
    end
  end
end)
hook.Add("CbMelee", "cb.ally", function(from, dir, reach, _, push, who)
  for _, a in pairs(allies) do
    if from and dir and reach and inCone(a, from, dir, reach, 0.4) and who ~= a.id then
      hit(a, (push or 4) + 3, from, true, who)
      if shared.cb.hitFeedback then shared.cb.hitFeedback(a.id, a.pos + Vec(0, 1.2, 0), from, who, 1) end
    end
  end
end)
hook.Add("CbBlast", "cb.ally", function(at, radius, push, _, who, spare)
  for _, a in pairs(allies) do
    local d = (a.pos + Vec(0, 1, 0) - at):length()
    if d < radius and spare ~= a.id then
      hit(a, (push or 6) * (1 - d / radius), at, true, who)
      if shared.cb.hitFeedback then shared.cb.hitFeedback(a.id, a.pos + Vec(0, 1.2, 0), at, who, 1 - d / radius) end
    end
  end
end)
hook.Add("CbShot", "cb.ally", function(at, dir, _, who, from, knock)
  for _, a in pairs(allies) do
    if who ~= a.id then
      local chest = a.pos + Vec(0, 1.2, 0)
      local t = (chest - at):dot(dir)
      local head = a.pos + Vec(0, 1.68, 0) -- (a buddy has no capsules: a ball where the mannequin's head is)
      local th = (head - at):dot(dir)
      local onHead = not (th > 0 or (from and th < (from - at):dot(dir))) and (head - (at + dir * th)):length() < 0.13
      if onHead or (not (t > 0 or (from and t < (from - at):dot(dir))) and (chest - (at + dir * t)):length() < 0.45) then
        hit(a, knock or 3, at - dir * 2, false, who) -- (shots never drop it: G567)
        if shared.cb.hitFeedback then shared.cb.hitFeedback(a.id, chest, from or (at - dir * 2), who, (knock or 3) / 8, onHead) end
      end
    end
  end
end)

hook.Add("MatchOver", "cb.ally", function(winner)
  for _, a in pairs(allies) do
    dropCrate(a); stop(a)
    -- the other teams' buddies hang their heads (G584; the winners' cheer: shared.cb.allyCelebrate, celebrate.lua)
    if a.team ~= winner and not a.out then
      local clips2 = shared.cb.celebrateClips and shared.cb.celebrateClips.lose or { "Idle_Loop" }
      for _, name in ipairs(clips2) do if clips[name] then play(a, name); break end end
      a.busyUntil = math.huge
    end
  end
end)
-- G584: a winning buddy goes to its spot in the ring round the centre and cheers there (celebrate.lua)
shared.cb.allyCelebrate = function(a, at, face)
  if not (a and at) or a.out then return end
  a.pos = at
  if face and face:length() > 0.01 then a.yaw = math.deg(math.atan(face.x, face.z)) end
  if a.capsule and character.valid(a.capsule) then character.teleport(a.capsule, a.pos) end
  local clips2 = shared.cb.celebrateClips and shared.cb.celebrateClips.win or { "Idle_Loop" }
  for _, name in ipairs(clips2) do if clips[name] then a.playing = nil; play(a, name); break end end
  a.busyUntil = math.huge
end

-- ---------------------------------------------------------------- orders (Kees 10 Dec 15:36: the D-pad rings, rings.lua)
-- D-pad up opens the buddy ring: pick a buddy (or the drone, or everyone) with the right stick, the same ring turns into
-- its orders. Pings (D-pad down) send them to a spot: attack here, defend here, get this, come to me. This part holds
-- the orders themselves; rings.lua draws the rings and reads the pad.
-- The rings' orders, their words, icons and pictures, and what a buddy's card says it is doing: data/orders.json (the
-- engine's order.menu / order.info, OrderModule; editor: Game data > orders), read again when it is saved. Menus:
-- buddy (one buddy, clockwise from up), everyone (no fetching one item, no taking over), drone. "soon": greyed out.
local function orderMenu(name)
  return order and order.menu and order.menu(name) or {}
end
-- what someone with `name` shows on a card, on menu `menuName` ("drone": "come to you"), else the order's own status
local function orderStatus(menuName, name)
  if not name then return nil end
  for _, e in ipairs(orderMenu(menuName)) do if e.order == name and e.status then return e.status end end
  local o = order and order.info and order.info(name)
  return o and o.status or nil
end
local ORDER_WORD = setmetatable({}, { __index = function(_, k) return orderStatus("buddy", k) end })
local DRONE_WORD = setmetatable({}, { __index = function(_, k) return orderStatus("drone", k) end })

local function buddiesOf(team)
  local list = {}
  for _, a in pairs(allies) do if a.team == team and not a.out then list[#list + 1] = a end end
  for _, p in ipairs(shared.cb.netAllies and shared.cb.netAllies.records() or {}) do -- (online, a joiner: the host's)
    if p.team == team then list[#list + 1] = p end
  end
  table.sort(list, function(x, y)
    if (x.n ~= nil) ~= (y.n ~= nil) then return x.n ~= nil end
    if x.n ~= y.n then return (x.n or 0) < (y.n or 0) end
    return (x.born or 0) < (y.born or 0) -- (bought ones: the first down first)
  end)
  return list
end

-- What you point at: within POINT_NEAR_M of you the one most in front of you (PC check 10 Dec: the nearest one was the
-- SMG at your feet, not the grenade you faced), else the one nearest your aim up to POINT_FAR_M.
local function pointed(person, list)
  local at = person.pos()
  local eye, dir = person.eye()
  local ahead = person.facing and person.facing() or dir
  local best, bestScore
  for _, x in ipairs(list) do
    local d, score = flatDist(x.pos, at), nil
    if d <= K.POINT_NEAR_M then
      local to = Vec(x.pos.x - at.x, 0, x.pos.z - at.z)
      local f = ahead and Vec(ahead.x, 0, ahead.z) or to
      local cosA = (to:length() > 0.05 and f:length() > 0.05) and to:normalized():dot(f:normalized()) or 1
      score = (1 - cosA) + d * 0.05 -- (in front first, then nearer)
    elseif eye and dir then
      local v = x.pos - eye
      local t = v:dot(dir)
      if t > 0 and t < K.POINT_FAR_M and (v - dir * t):length() < 1.0 + t * 0.04 then score = K.POINT_NEAR_M + t end
    end
    if score and (not bestScore or score < bestScore) then best, bestScore = x, score end
  end
  return best
end

-- What a person looks at for a buddy order (Kees 10 Dec 16:49: "look at an item and tell him, hey, use this item"): an
-- item lying there, a cart standing free, or your team's vehicle nobody sits in. { kind = "item" | "cart" | "vehicle",
-- ref, pos, label } or nil.
shared.cb.pointedThing = function(person)
  local list = {}
  for _, p in ipairs(shared.cb.allPickups and shared.cb.allPickups() or {}) do
    list[#list + 1] = { kind = "item", ref = p, pos = p.pos, label = (items[p.key] or {}).label or p.key }
  end
  for _, c in ipairs(shared.cb.cartList and shared.cb.cartList() or {}) do
    if not c.by then list[#list + 1] = { kind = "cart", ref = c, pos = c.pos, label = (items[c.key] or {}).label or "cart" } end
  end
  for _, v in ipairs(shared.cb.vehicles or {}) do
    local ok, st = pcall(vehicle.state, v.id)
    local inIt = shared.cb.myVehicle and (shared.cb.myVehicle("p1") == v or shared.cb.myVehicle("p2") == v)
    if ok and st and st.pos and v.team == person.team and not inIt and not v.buddy then
      list[#list + 1] = { kind = "vehicle", ref = v, pos = st.pos, label = (items[v.key] or {}).label or "vehicle" }
    end
  end
  return pointed(person, list)
end

-- Taking control of a buddy's body (G555, Kees 10 Dec 21:52 "Taking control of the bodies is still not implemented";
-- design 02: "the player can switch to any of their team's characters; the one they leave goes back to AI"). Every body
-- here is the same painted mannequin, so a switch swaps the places: you go where the buddy stood, facing its way (the
-- camera comes round behind you, player.teleport), and the buddy stands where you were and follows you from there.
-- What stays with you: your health, your items and your crates (they are the player's, not the body's) [theory: Kees
-- may want them to stay with the body; then they swap here too]. Not while it is out, stunned, driving or climbing,
-- nor while you drive or are down.
-- Tunables: Inspector > Game settings > Take control.
local CTRL = tune.table("allyControl", {
  EVERY_S = 1.5,    -- s between two switches
  FEED = 1,         -- 1: the event line says whose body you took
  BECOME = 1,       -- 1: you become its kind (mark, speed, jump, slap) and it takes yours; 0: only the places swap
}, "Take control")
local switchedAt = {}
-- You BECOME that buddy (Kees 15 Dec 23:36: "take control must make you become that buddy, its kind, abilities and
-- look"): the kinds swap with the bodies. You take its mark and what the player's body can do of its kind: its speed
-- (x speed), no jump (cyborg), harder slaps (super: x push_x, x damage_x) and the katana's reach and bite (ninja);
-- the buddy you left takes your kind. Not yet for a player: the cyborg's laser eyes, the super's flying, the ninja's
-- wall walking (they are the buddy brain's moves) [untested].
shared.cb.bodyKind = shared.cb.bodyKind or {}  -- pid -> the buddy kind your body is ("ally" = regular)
shared.cb.bodySpec = shared.cb.bodySpec or {}  -- pid -> that kind's spec (slap.lua reads push_x, damage_x, inherent)
shared.cb.bodySpeed = shared.cb.bodySpeed or {} -- pid -> x the walk speed (_people.lua multiplies every speed call)
local playerMarks = {} -- pid -> {inst, mark}
local function becomeKind(pid, person, kind)
  kind = KINDS[kind] and kind or "ally"
  local sp = KINDS[kind].spec or {}
  shared.cb.bodyKind[pid], shared.cb.bodySpec[pid] = kind, sp
  shared.cb.bodySpeed[pid] = sp.speed or 1
  if person.speed then person.speed((shared.cb.lastSpeed or {})[pid] or 1) end -- (again, with the new kind's pace)
  local nj = sp.no_jump == true
  if pid == "p1" then if player.noJump then pcall(player.noJump, nj) end
  elseif players and players[tonumber(pid:sub(2)) or 0] and players[tonumber(pid:sub(2))].noJump then pcall(players[tonumber(pid:sub(2))].noJump, nj) end
  local old = playerMarks[pid]
  if old and old.mark then
    if markExtras[old.mark] then models.remove(markExtras[old.mark]); markExtras[old.mark] = nil end
    models.remove(old.mark)
  end
  playerMarks[pid] = nil
  local body = person.body and person.body()
  if body and kind ~= "ally" then playerMarks[pid] = { inst = body, mark = markBuddy(body, kind) } end
  print(string.format("ally: %s is a %s now (speed x%.2f, jump %s, mark %s)", pid, sp.kind or kind, sp.speed or 1,
    nj and "off" or "on", playerMarks[pid] and playerMarks[pid].mark and "on" or "none"))
end
shared.cb.becomeKind = becomeKind
local function takeControl(pid, a, person)
  local now = khy.time()
  local why
  if not person or not person.teleport or not person.pos then why = "no body to leave"
  elseif a.out then why = "out"
  elseif a.driving or a.climbing then why = "busy"
  elseif now < (a.stunUntil or 0) then why = "stunned"
  elseif shared.cb.inVehicle and shared.cb.inVehicle(pid) then why = "driving"
  elseif shared.cb.isDown and shared.cb.isDown(pid) then why = "down"
  elseif now < (switchedAt[pid] or 0) + CTRL.EVERY_S then why = "too soon" end
  if why then
    print(string.format("ally: %s can't take over %s (%s)", pid, a.id, why))
    return false
  end
  switchedAt[pid] = now
  if a.held then dropCrate(a) end
  local mine, f = person.pos(), person.facing()
  local theirs = a.pos
  local face = Vec(math.sin(math.rad(a.yaw)), 0, math.cos(math.rad(a.yaw)))
  person.teleport(theirs, face)
  a.pos = mine
  if f and (f.x * f.x + f.z * f.z) > 1e-4 then a.yaw = math.deg(math.atan(f.x, f.z)) end
  if a.inst then models.move(a.inst, a.pos, a.yaw + FRONT) end
  if a.capsule and character then character.teleport(a.capsule, a.pos) end
  a.path, a.goal = nil, nil
  local took = a.title
  -- the kinds swap with the bodies: you are its kind now, it is yours (Kees 15 Dec 23:36). CTRL.BECOME 0: as before.
  if CTRL.BECOME == 1 and not a.n then
    local mine2, theirs2 = shared.cb.bodyKind[pid] or "ally", a.kind or "ally"
    if mine2 ~= theirs2 then
      becomeKind(pid, person, theirs2)
      a.kind, a.spec = mine2, (KINDS[mine2] or KINDS.ally).spec
      a.gear = newGear(a.spec)
      if a.inst then unmark(a); a.mark = markBuddy(a.inst, a.kind) end
      local base = TEAM_NAME[a.team] or ""
      a.title = base .. " " .. (((KINDS[a.kind] or KINDS.ally).item or {}).label or "Buddy"):lower()
    end
  end
  if CTRL.FEED == 1 and shared.cb.feed and pid == "p1" then shared.cb.feed("You took over " .. took) end
  print(string.format("ally: %s took over %s (%.1f %.1f %.1f)", pid, a.id, theirs.x, theirs.y, theirs.z))
  return true
end

-- pick (optional): the item for a "take" order ({id, key, pos}); else the one whose Take prompt shows for player 1, else
-- the one you point at. at (optional, a ping): "attack" goes for foes near it, "stay" goes there and holds it.
local giveOrderNet -- (below: a joiner's order for one of the host's buddies goes to the host)
shared.cb.giveOrder = function(pid, a, order, person, pick, at)
  if a.puppet then return giveOrderNet(pid, a, order, person, pick, at) end
  if order == "control" then -- (G555): the body you left follows you; one that can't be taken says so and follows
    if not takeControl(pid, a, person) then say(a, "Not now! I'll follow you.") end
    order = "follow"
  end
  if order == "drop" then
    if a.held then dropCrate(a) end
    if a.item then shared.cb.buddyPut(a.item, a.pos); a.item = nil end
    say(a, line("dropped"))
    print(string.format("ally: %s told %s to drop what it carries", pid, a.id))
    return
  end
  if a.haul and order ~= "haul" then haulLetGo(a) end
  if order == "haul" then
    local t = pick
    if not (t and (t.kind == "cart" or t.kind == "vehicle")) then say(a, line("noHaul")); return end
    if a.held then dropCrate(a) end
    if a.haul then haulLetGo(a) end
    a.haul = { kind = t.kind, ref = t.ref, since = khy.time() }
    if a.order ~= "haul" then a.afterHaul = a.order ~= "take" and a.order or "follow" end
  end
  if order == "take" then
    local pc = pick and pick.crate -- (online: the crate a joiner pointed at, found here by where it lies)
    local it = not pc and (pick or (pid == "p1" and shared.cb.focusedPickup and shared.cb.focusedPickup())
      or (person and shared.cb.allPickups and pointed(person, shared.cb.allPickups()))) or nil
    -- no item there but a crate (G560, Kees 10 Dec 22:05: "I assigned a body to pick up a crate"): it fetches that crate
    local crate = pc or not it and person and pointed(person, (function()
      local list = {}
      for c in pairs(shared.cb.crates or {}) do
        if (c.state == "rest" or c.state == "stack") and not c.build and not onPad(a.team, c.pos)
          and not (c.claimedBy and c.claimedBy ~= a.id) then list[#list + 1] = c end
      end
      return list
    end)())
    if crate then
      if a.held then dropCrate(a) end
      if a.crate and a.crate ~= crate then a.crate.claimedBy = nil end
      a.crate, a.stealing, a.fetchOf = crate, false, nil
      crate.claimedBy = a.id
      if a.unreachable then a.unreachable[crate] = nil end
      order = "fetch"
      print(string.format("ally: %s sent %s for the crate at %.1f %.1f", pid, a.id, crate.pos.x, crate.pos.z))
    elseif not it then
      say(a, line("noItem"))
      local free, onPads = 0, 0 -- (G560: why nothing was found)
      for c in pairs(shared.cb.crates or {}) do
        if c.state == "rest" or c.state == "stack" then
          if onPad(a.team, c.pos) then onPads = onPads + 1 else free = free + 1 end
        end
      end
      print(string.format("ally: %s's take order for %s: nothing pointed at (%d resting crates off the pad, %d on it)", pid, a.id,
        free, onPads))
      return
    end
  end
  if order == "take" then
    local it = pick or (pid == "p1" and shared.cb.focusedPickup and shared.cb.focusedPickup())
      or (person and shared.cb.allPickups and pointed(person, shared.cb.allPickups()))
    if a.held then dropCrate(a) end
    a.want = { id = it.id, key = it.key, pos = it.pos, since = khy.time(), skip = it.skip }
    if a.order ~= "take" then a.afterTake = a.order end
    a.gotItem = nil
  end
  a.order = order
  a.arm = nil -- (a new order: an attack without a weapon gets one again, G578)
  a.leader = (order == "follow" or order == "take" or order == "haul") and pid or nil
  if order == "follow" then
    for k, b in ipairs(buddiesOf(a.team)) do if b == a then a.followSlot = k end end
  end
  a.stayAt = order == "stay" and (at or a.pos) or nil
  a.attackAt = order == "attack" and at or nil
  if a.crate and order ~= "fetch" then a.crate.claimedBy, a.crate = nil, nil end
  stop(a)
  say(a, line(at and order == "stay" and "goOrder" or (order .. "Order")))
  print(string.format("ally: %s told %s to %s%s%s", pid, a.id, order, a.want and order == "take" and (" (" .. a.want.key .. ")") or "",
    at and string.format(" at %.1f %.1f", at.x, at.z) or ""))
end

local function droneOf(team)
  local d = shared.cb.drones and shared.cb.drones[team]
  if not d and shared.cb.hostDecides and shared.cb.netDrones then d = shared.cb.netDrones.puppet(team) end
  return d and d.state ~= "fall" and d or nil
end
local function droneCommand(person, order, crate)
  if order == "this" and not crate then
    local list = {}
    for c in pairs(shared.cb.crates or {}) do if c.state == "rest" and not c.claimed then list[#list + 1] = c end end
    crate = pointed(person, list)
    if not crate then order = "crates" end
  end
  if shared.cb.droneOrder then shared.cb.droneOrder(person.team, order, person.id, crate) end
end

shared.cb.orderWord = ORDER_WORD
shared.cb.droneWord = DRONE_WORD
shared.cb.buddiesOf = buddiesOf
shared.cb.myDrone = droneOf
shared.cb.buddyBadge = function(a) return specOf(a).badge or "regular" end
shared.cb.buddyCanEquip = function(a, key) return canEquip(a, key) end
-- crate (optional): the crate for "this" (a ping); else the one you point at
shared.cb.droneCommand = droneCommand
-- the rings' entries ({order, word, icon, picture, soon}, ...): "buddy", "all" (the everyone ring) or "drone"
shared.cb.orderLists = setmetatable({}, { __index = function(_, k) return orderMenu(k == "all" and "everyone" or k) end })

print(string.format("ally: ready (costs %d crates, %d hits to send it home, comes by parachute)", A.cost or 2, HITS))

-- Online (Kees 13 Dec card: buddies synced before the demo). The host's buddies are the only real ones: their brains run
-- there. A joiner drops its own (they were made before it joined) and shows the host's as puppets, from the host's list
-- twenty times a second (online.lua "cb.allies"): where each stands and faces, what it plays, its team's paint. Hits on
-- them go to the host with the other hits ("cb.hook"); a puppet the list no longer has poofs.
local ONCE = { shoot = function() return clips.Pistol_Shoot or clips.Punch_Jab end, slap = function() return clips.Melee_Hook or clips.Punch_Cross end,
  throw = function() return clips.Throw or clips.Punch_Cross end, flinch = function() return clips.Hit_Head or clips.Hit_Chest end,
  hop = function() return clips.Jump_Loop end }
local puppets = {} -- id -> {inst, team, kind, pos, want, yaw, wantYaw, playing}
local function dropAllLocal()
  for id, a in pairs(allies) do
    unmark(a)
    if a.inst then models.remove(a.inst) end
    if a.sign then sign.remove(a.sign) end
    if a.bubble then sign.remove(a.bubble) end
    if a.capsule and character.valid(a.capsule) then character.remove(a.capsule) end
    if a.boardThing and order and order.done then order.done(a.boardThing, false) end -- (off the engine's order board)
    allies[id] = nil
  end
end
-- Online puppets (Kees 13 Dec: every element in sync): the host's lines come twenty times a second. A puppet aims at where
-- the host's one is now, not where the last line had it: that line's place plus its speed (from the last two lines)
-- times the line's age and the trip (LEAD_S), capped so a stop overshoots little. A jump of more than SNAP_M (a
-- teleport: the win's cheer in the centre, a respawn) is taken at once, not slid across the field. (2-PC run on
-- 5ae27d2d5: gaps of 1.5 to 2.9 m while moving, and 30 m at match over from the cheer's teleport sliding.)
local NET_LEAD_S, NET_AGE_MAX, NET_SNAP_M, NET_K = 0.06, 0.25, 4, 20
local function netWant(p, x, y, z)
  local now, new = khy.time(), Vec(x, y, z)
  if p.want and (new - p.want):length() > NET_SNAP_M then
    p.pos, p.vel = new, nil
  elseif p.want and p.wantAt and now - p.wantAt > 0.02 and now - p.wantAt < 0.5 then
    p.vel = (new - p.want) * (1 / (now - p.wantAt))
  end
  p.want, p.wantAt = new, now
end
local function netAim(p)
  if not (p.vel and p.wantAt) then return p.want end
  return p.want + p.vel * math.min(NET_AGE_MAX, khy.time() - p.wantAt + NET_LEAD_S)
end
shared.cb.netAllies = {
  -- host: one line per buddy (id team kind x y z yaw playing rate order hp n held title; the title's spaces as "_")
  list = function()
    local out = {}
    for id, a in pairs(allies) do
      if not a.out then -- (BUILD dry run 008071e25: "buddies 0/0" on both PCs while two had landed; a model is not needed to be sent)
        out[#out + 1] = string.format("%s %s %s %.2f %.2f %.2f %.0f %s %.2f %s %d %s %d %s", id, a.team, a.kind or "ally", a.pos.x, a.pos.y,
          a.pos.z, a.yaw or 0, a.playing or "-", a.rate or 1, a.order or "-", math.max(0, math.floor(a.hp or 0)), tostring(a.n or "-"),
          a.held and 1 or 0, (tostring(a.title or id):gsub("%s", "_")))
      end
    end
    return out
  end,
  -- a joiner: the host's buddies as records the rings, the cards and the minimap read (each one's order goes to the host)
  records = function()
    local out = {}
    for _, p in pairs(puppets) do out[#out + 1] = p end
    return out
  end,
  -- what this PC shows (the real ones on the host, the puppets on a joiner): id -> {x, z} (zz_netcheck.lua)
  shown = function()
    local out = {}
    for id, a in pairs(allies) do if not a.out then out[id] = { a.pos.x, a.pos.z } end end
    for id, p in pairs(puppets) do out[id] = { p.pos.x, p.pos.z } end
    return out
  end,
  -- a joiner: its own buddies go (once, when it joins)
  dropLocal = function() dropAllLocal(); print("ally: joined online: this PC's own buddies go, the host's show") end,
  -- a joiner: the host's list
  follow = function(lines)
    local seen = {}
    for _, line in ipairs(lines) do
      local id, team, kind, x, y, z, yaw, playing, rate, order, hp, n, held, title =
        line:match("^(%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+)$")
      x, y, z, yaw, rate = tonumber(x), tonumber(y), tonumber(z), tonumber(yaw), tonumber(rate) or 1
      if id and x and y and z and yaw then
        seen[id] = true
        local p = puppets[id]
        if not p then
          local spec = (KINDS[kind] or KINDS.ally).spec
          p = { id = id, puppet = true, team = team, kind = kind, spec = spec, pos = Vec(x, y, z), yaw = yaw, born = khy.time() }
          p.inst = body and models.spawn(body, { pos = p.pos, yaw = yaw + FRONT }) or nil
          paint(p.inst, team, spec)
          puppets[id] = p
          print(string.format("ally: the host's %s shows here (%s)", id, kind))
        end
        netWant(p, x, y, z)
        p.wantYaw = yaw
        p.order = order ~= "-" and order or nil
        p.hp, p.n, p.held = tonumber(hp) or HITS, tonumber(n), held == "1"
        p.title = (title or id):gsub("_", " ")
        if p.playing ~= playing and p.inst then
          p.playing = playing
          local once = ONCE[playing]
          if once then
            local c = once()
            if c then models.play(p.inst, c, playing == "hop", 1.3) end
          else
            playOn(p.inst, playing, true, rate)
          end
        end
      end
    end
    for id, p in pairs(puppets) do
      if not seen[id] then
        if fx and fx.play then fx.play("confetti", p.pos + Vec(0, 0.8, 0)) end
        if p.inst then models.remove(p.inst) end
        puppets[id] = nil
      end
    end
  end,
}
hook.Add("Think", "cb.ally.puppets", function(dt)
  local k = math.min(1, (dt or 0.016) * NET_K) -- smooth between the host's lines, toward where it is now (netAim)
  for _, p in pairs(puppets) do
    if p.want and p.inst then
      p.pos = p.pos + (netAim(p) - p.pos) * k
      local d = ((p.wantYaw - p.yaw + 540) % 360) - 180
      p.yaw = p.yaw + d * k
      models.move(p.inst, p.pos, p.yaw + FRONT)
    end
  end
end)

-- Online, a joiner's order for one of the host's buddies (rings.lua, the D-pad): what it points at is found here (the
-- item or crate by where it lies, the cart or vehicle by where it stands) and goes to the host with the order
-- (shared.cb.netAllyOrder, online.lua "cb.aorder"), which gives it to the real buddy as if this player stood there.
-- "control" swaps places here at once; the host moves the buddy to where this player stood.
giveOrderNet = function(pid, a, order, person, pick, at)
  if not shared.cb.netAllyOrder then return end
  local extra = { at = at }
  if order == "take" then
    local it = pick or (pid == "p1" and shared.cb.focusedPickup and shared.cb.focusedPickup())
      or (person and shared.cb.allPickups and pointed(person, shared.cb.allPickups()))
    if it and it.pos then
      extra.pk, extra.pp, extra.key = "item", it.pos, it.key
    else
      local list = {}
      for c in pairs(shared.cb.crates or {}) do
        if (c.state == "rest" or c.state == "stack") and not onPad(a.team, c.pos) then list[#list + 1] = c end
      end
      local crate = person and pointed(person, list)
      if not crate then say(a, line("noItem")); return end
      extra.pk, extra.pp = "crate", crate.pos
    end
  elseif order == "haul" then
    if not (pick and pick.pos and (pick.kind == "cart" or pick.kind == "vehicle")) then say(a, line("noHaul")); return end
    extra.pk, extra.pp = pick.kind, pick.pos
  elseif order == "control" and person and person.teleport and person.pos then
    local mine = person.pos()
    person.teleport(a.pos, Vec(math.sin(math.rad(a.yaw or 0)), 0, math.cos(math.rad(a.yaw or 0))))
    extra.at = mine
  end
  shared.cb.netAllyOrder(pid, a.id, order, extra)
  print(string.format("ally: %s told the host's %s to %s", pid, a.id, order))
end
-- the host: a joiner's order (who: "net<id>", the friend's player as this PC names it)
shared.cb.netAllies.order = function(who, id, order, at, pk, pp, key)
  local a = allies[id]
  if not a or a.out or type(order) ~= "string" then return end
  local person = shared.cb.netPerson and shared.cb.netPerson(who)
  local pick
  local function nearest(list, posOf, ok, r)
    local best, bestD
    for _, x in ipairs(list) do
      local at2 = posOf(x)
      local d = at2 and ok(x) and flatDist(at2, pp) or nil
      if d and d < r and (not bestD or d < bestD) then best, bestD = x, d end
    end
    return best
  end
  if pp and pk == "item" then
    local it = nearest(shared.cb.allPickups and shared.cb.allPickups() or {}, function(x) return x.pos end,
      function(x) return x.key == key end, 2)
    if it then pick = it end
  elseif pp and pk == "crate" then
    local list = {}
    for c in pairs(shared.cb.crates or {}) do list[#list + 1] = c end
    local c = nearest(list, function(x) return x.pos end, function(x) return x.state == "rest" or x.state == "stack" end, 1.5)
    if c then pick = { crate = c } end
  elseif pp and pk == "cart" then
    local c = nearest(shared.cb.cartList and shared.cb.cartList() or {}, function(x) return x.pos end, function(x) return not x.by end, 2)
    if c then pick = { kind = "cart", ref = c, pos = c.pos } end
  elseif pp and pk == "vehicle" then
    local v = nearest(shared.cb.vehicles or {}, function(x)
      local ok, st = pcall(vehicle.state, x.id)
      return ok and st and st.pos or nil
    end, function(x) return x.team == a.team and not x.buddy end, 3)
    if v then pick = { kind = "vehicle", ref = v, pos = pp } end
  end
  if (order == "take" or order == "haul") and not pick then
    print(string.format("ally: %s's %s order for %s: nothing there on the host", who, order, id))
    return
  end
  if order == "control" then -- (the joiner already stands where the buddy stood)
    if at then
      a.pos = at
      if a.inst then models.move(a.inst, a.pos, a.yaw + FRONT) end
      if a.capsule and character then character.teleport(a.capsule, a.pos) end
      a.path, a.goal = nil, nil
    end
    order, at = "follow", nil
  end
  shared.cb.giveOrder(who, a, order, person, pick, (order == "attack" or order == "stay") and at or nil)
end
