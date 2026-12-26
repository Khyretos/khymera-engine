-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- slap.lua: the slap (docs/SPEC.md section 3 row 10, design/05 "Slaps and ragdolls"),
-- for every player (scripts/_people.lua).
-- Tap F (pad RT) for a shove, hold for a harder slap and let go: the engine's
-- charged strike (khy/ChargedStrike.h, charge.update; items.json slap.charge)
-- decides how far the charge is, the push, the reach and the damage (they grow with
-- the charge, Kees 2026-11-28); the hand's path is the open-hand arc below. Whatever is in front of you within reach_m is pushed: a loose
-- crate flies, a crate someone carries drops, a rival body is thrown
-- (hook "CbSlap" (from, dir, push, damage, reach, who): the rival and the
-- other player react). After a
-- slap you can't slap again for recover_s: a slap is a gamble.
-- All numbers: data/items.json "slap".
--
-- Kees's slap rules (voice notes 2026-11-24, TASKS 1.33, design/05):
--   - the sweet spot: let go while the charge is in charge.sweet (a band near
--     the top, shown on the charge ring): sweet_bonus times the damage, and the
--     target is knocked out (knockout.lua) and drops what it holds. Held on past it, the slap is
--     only strong.
--   - an air slap (you are off the ground) does double damage and knocks out.
--   - a miss (nobody and no crate in reach) throws you off balance: slowed
--     for miss_slow_s and a stumble to the side.
--   - a slap beats a gun: a slapped person can't fire for gun_block_s.
--   - a slide slap (slapping while you slide: crouch while sprinting) knocks
--     out and pushes slide_push times harder along the slide, reaching
--     slide_reach_m further; a slide-jump slap (jump out of the slide, slap
--     in the air) is an air slap that pushes slidejump_push times harder.
--   - a rocket slap (G508c, Kees: "dash forward, then the slap"): a charged slap (rocket.min_charge) let go while
--     you run (rocket.min_speed m/s on the ground) dashes you forward (rocket.dash_speed m/s for rocket.dash_s) and
--     slaps at the end of the dash, rocket.push times harder, a knock-out.
--   - a dunk slap (G508d, Kees: "arc leap like a Hulk jump, slap on landing"): a charged slap let go in the air (the
--     charged leap is the Hulk jump) waits for the ground and slams it: everyone within dunk.radius_m is slapped
--     outward, dunk.push times the push, dunk.damage times the damage, a knock-out. A tap in the air stays an air slap.
-- hook "CbSlap" gets a 7th argument {sweet, air, slide, rocket, dunk} so the others can react
-- (slide: "slide" or "slidejump").
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local function slideOf(person) return person.slide and person.slide() or nil end

local items = assert(shared.cb.file("items"))
local S = items.slap
shared.cb = shared.cb or {}

-- pad: RT, the one "use" trigger (Kees 2026-12-09: "everything with the weapons is RT"); with an item in hand RT is
-- the engine's "fire" for that item instead (items.lua), so the slap stays quiet then
input.define("cb_slap", "Slap / tap, or hold to charge", "F", "rt") -- (" / ": the touch button says "Slap"; G798 phone10)

local state = {} -- person id -> {charging, start, ready}
local CH = S.charge or {}                     -- the charge block (khy/LuaCharge.h reads it)
local SWEET = CH.sweet or { 0.78, 1.0 }       -- share of the charge
local OVER = CH.sweet_over_s or 0.25          -- held this long at full: past the sweet spot
local MAX_S = CH.max_s or 1.2
local function key(pid) return pid .. ":slap" end

-- The charge's release as if the button was held `held_s` (for proofs): charge.update's state
-- {charge, sweet, tap, force, radius, damage}.
local function releasedAfter(pid, held_s)
  local k = "proof:" .. pid
  charge.cancel(k)
  charge.update(k, held_s, true, CH)
  return charge.update(k, 0, false, CH)
end
shared.cb.slapSweet = function() return SWEET[1], SWEET[2] end

local function airborne(person)
  local p = person.pos()
  local g = physics.raycast(p + Vec(0, 0.1, 0), Vec(0, -1, 0), 1.0)
  return not g or g.distance > 0.45
end

-- Anyone or any crate in reach in front?
local function anyoneThere(person, from, dir, reach)
  local found = false
  local function check(p)
    if found then return end
    local off = p - from
    local flat = Vec(off.x, 0, off.z)
    if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then found = p end
  end
  shared.cb.each(function(other) if other.id ~= person.id then check(other.pos() + Vec(0, 1.1, 0)) end end)
  local r = shared.cb.rival and shared.cb.rival()
  if r then check(r.pos + Vec(0, 1.1, 0)) end
  for _, c in ipairs(shared.cb.cratesNear(from, reach + 0.8)) do check(c.pos) end
  return found
end

-- at the crosshair (Kees 2026-11-24, TASKS 1.39): the camera's look, flat; the body turns to it for the slap
local function aimDir(person)
  if shared.cb.proofAim then return shared.cb.proofAim end -- filmed proofs: the camera is placed for the picture, not aimed
  local dir = person.facing()
  if person.eye then
    local _, look = person.eye()
    local flat = look and Vec(look.x, 0, look.z) or nil
    if flat and flat:length() > 0.05 then dir = flat:normalized() end
  end
  return dir
end

-- The slap's sound: a whoosh as the hand goes, a smack when it lands (the game's
-- own punch recordings, pitched up so they read as an open hand), else the engine's.
local PUNCH_DIR = "assets/sounds/Shapeforms Audio Free Sound Effects/Shapeforms Audio Free Sound Effects/Hit and Punch Preview/AUDIO/"
local smacks = {}
if audio and audio.sound then
  for _, f in ipairs({ "PUNCH_CLEAN_HEAVY_10.wav", "PUNCH_DESIGNED_HEAVY_23.wav" }) do
    local s = audio.sound(PUNCH_DIR .. f)
    if s then smacks[#smacks + 1] = s end
  end
end
local function smackSound(at, k)
  if not audio then return end
  if #smacks > 0 then
    audio.play(smacks[math.random(#smacks)], { pos = at, volume = 0.8 + 0.8 * k, pitch = 1.45 - 0.3 * k + math.random() * 0.1, range = 35 })
  else
    audio.impact(at, "Rubber", 0.6 + 0.4 * k)
  end
end
local function whoosh(at, k)
  if audio and audio.event then pcall(audio.event, "weapon.swing", { pos = at, volume = 0.45 + 0.5 * k }) end
end

-- A crate in front within reach (crates have no hurt boxes: they keep the cone).
local function crateThere(from, dir, reach)
  for _, c in ipairs(shared.cb.cratesNear(from, reach + 0.8)) do
    local off = c.pos - from
    local flat = Vec(off.x, 0, off.z)
    if flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then return c.pos end
  end
end

-- A friend on another PC in front within reach: their body has no hurt boxes here, and their PC decides by this same cone.
local function friendThere(from, dir, reach)
  local at = nil
  if shared.cb.eachFriend then
    shared.cb.eachFriend(function(other)
      local off = other.pos() + Vec(0, 1.1, 0) - from
      local flat = Vec(off.x, 0, off.z)
      if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then at = from + off end
    end)
  end
  return at
end

-- contact: what the hand touched ({who, zone, at}, hurtboxes.lua), or nil for a miss.
-- Without hurt boxes (hurtboxes.lua missing) the old cone decides, as before.
-- cs: the charge's release (charge.update's state)
local function slap(person, cs, aimed, contact, wall, stretch)
  local k, sweet = cs.charge, cs.sweet
  -- a cut-down slap (the arm not straight at the hit: a close target) carries less: 60% bent to the shoulder, all of
  -- it straight (Kees 2026-12-01)
  local energy = stretch and (0.6 + 0.4 * math.max(0, math.min(1, stretch))) or 1
  if contact and contact.fingers then energy = energy * 0.5 end -- only the fingers caught it: half a slap (the palm lands it)
  local push = S.push_max * cs.force * energy
  -- damage grows with the charge; the engine's damage share over its force share is the sweet-spot bonus
  local damage = (S.person[1] + (S.person[2] - S.person[1]) * k) * (cs.force > 0 and cs.damage / cs.force or 1) * energy
  -- gloves on (G553, gloves.lua): harder
  local gx = shared.cb.gloveX and shared.cb.gloveX(person.id) or 1
  push, damage = push * gx, damage * gx
  -- the body's kind (ally.lua becomeKind, Kees 15 Dec 23:36): a super's slap x push_x / x damage_x, a ninja's katana bites
  local bs = shared.cb.bodySpec and shared.cb.bodySpec[person.id]
  if bs then
    push, damage = push * (bs.push_x or 1), damage * (bs.damage_x or 1) * (bs.inherent == "katana" and (bs.katana_x or 1.5) or 1)
  end
  local from = person.pos() + Vec(0, 1.1, 0)
  local dir = aimed or aimDir(person)
  local slide = slideOf(person) or (cs.slideExit and "slide") or nil -- (the slide slap lands as the slide ends: G508)
  local air = airborne(person) or slide == "slidejump"
  if air then damage = damage * 2 end
  local reach = S.reach_m * cs.radius -- a harder slap reaches further
  if bs and bs.inherent == "katana" then reach = reach * (bs.katana_reach_x or 1.4) end -- (the ninja body's katana)
  if slide then
    -- the push follows the slide (the way the body travels), and the slide carries the hand further
    dir = person.facing()
    reach = reach + (S.slide_reach_m or 0.6)
    push = push * (slide == "slide" and (S.slide_push or 1.5) or (S.slidejump_push or 2.0))
  end
  local hitSomeone
  if shared.cb.touch then
    hitSomeone = contact and contact.at or friendThere(from, dir, reach) or crateThere(from, dir, reach)
  else
    hitSomeone = anyoneThere(person, from, dir, reach)
  end
  print(string.format("slap: %s, charge %.2f (push %.1f, reach %.2f, damage %.1f, arm %d%%)%s%s%s%s", person.id, k, push, reach, damage, math.floor(energy * 100 + 0.5), sweet and ", sweet spot" or "", air and ", in the air" or "",
    slide == "slide" and ", a slide slap" or slide == "slidejump" and ", a slide-jump slap" or "", hitSomeone and (contact and contact.fingers and ", the fingers" or "") or ", a miss"))
  -- the hand lands: a smack, a puff of stars on the cheek, a jolt (the swing itself started at release)
  if hitSomeone then
    smackSound(hitSomeone, k)
    if fx then fx.play("sparks", contact and contact.at or hitSomeone + Vec(0, 0.35, 0), { normal = contact and contact.normal or dir * -1 }) end
    if fx and k > 0.5 then fx.play("dust", hitSomeone) end
    -- the engine's impact feedback (data/impact.json): shake, impact frames, speed lines; a sweet spot hits hardest
    shared.cb.impact(sweet and "cb_slap_sweet" or "cb_slap", contact and contact.at or hitSomeone, contact and contact.normal or dir * -1,
      sweet and 1 or (0.25 + 0.75 * k), { person.id, contact and contact.who })
    if slide then shared.cb.speedLines(0.7, 0.35, person.id) end
  end
  -- loose crates in front fly (build crates take the hit instead, crates.lua)
  for _, c in ipairs(shared.cb.cratesNear(from, reach + 0.8)) do
    local off = c.pos - from
    local flat = Vec(off.x, 0, off.z)
    if c.state == "rest" and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4
       and not (shared.cb.wouldBreak and shared.cb.wouldBreak(c, damage)) then
      shared.cb.push(c, (dir + Vec(0, 0.45, 0)):normalized() * push)
    end
  end
  -- hits: who the hand touched (only them are hurt; nil = the listeners' old cone); at: where
  if shared.cb.onSlapHit then shared.cb.onSlapHit(person.id, contact, wall, energy, sweet, k) end -- (zz_slap_test.lua)
  hook.Run("CbSlap", from, dir, push, damage, reach, person.id, { sweet = sweet, air = air, slide = slide, charge = k,
    hits = shared.cb.touch and { [contact and contact.who or "-"] = contact and true or nil } or nil,
    at = contact and contact.at, zone = contact and contact.zone })
  if shared.cb.attack then shared.cb.attack(person.id) end -- a slap ends your spawn protection too
  -- A slap into something hard (a wall, a column, the house; Kees 2026-12-01: "hitting a cement wall giving out a
  -- little dust, it actually making contact and a mini bounce since hitting things that are hard actually give
  -- feedback"): the hand lands on it with a knock, a puff of dust and a jolt, and the body bounces back off it.
  -- wall: what the palm touched on its way (the swing below, at the moment it gets there; PC check 2026-12-01: a
  -- ray at the release fired 0.4 s before the hand reached the wall). Without hurt boxes, the old ray at the hit.
  local hard = wall
  if not hard and not shared.cb.touch and not hitSomeone and not slide then
    hard = physics.raycast(from + dir * 0.35, dir, math.max(0.1, reach - 0.1)) -- (from past its own body)
  end
  if hard then
    print(string.format("slap: %s's hand hits something hard at %.2f %.2f %.2f (%s): dust, a knock, a bounce back",
      person.id, hard.pos.x, hard.pos.y, hard.pos.z, tostring(hard.material)))
    if shared.cb.onWallKnock then shared.cb.onWallKnock(person.id, hard) end -- (zz_wall_test.lua counts the knocks)
    if fx then
      fx.play("dust", hard.pos, { normal = hard.normal, scale = 0.35 + 0.5 * k })
      fx.play("stone_chips", hard.pos, { normal = hard.normal, scale = 0.25 + 0.35 * k })
    end
    shared.cb.sfx("wall_knock", hard.pos, 0.3 + 0.5 * k, "Stone")
    shared.cb.impact("cb_hard", hard.pos, hard.normal, 0.4 + 0.6 * k, person.id)
    -- straight back off the face it hit (its normal, flat), facing it still: a short slide, fast then easing
    -- (a steered walk turned the body round and went off sideways, PC check 2026-12-01)
    local n = Vec(hard.normal.x, 0, hard.normal.z)
    n = n:length() > 0.1 and n:normalized() or Vec(-dir.x, 0, -dir.z)
    state[person.id].bounce = { dir = n, dist = (S.hard_bounce_m or 0.22) + (S.hard_bounce_more_m or 0.2) * k,
                                face = person.facing() }
  elseif not hitSomeone and not slide then -- (a slide carries on: no stumble)
    -- a miss: off balance, slowed and a stumble to the side the swing went
    local st = state[person.id]
    st.missUntil = khy.time() + (S.miss_slow_s or 0.5)
    st.stumble = Vec(dir.z, 0, -dir.x) * (k > 0.5 and 1 or -1)
    person.speed(0.5)
  end
  state[person.id].ready = khy.time() + S.recover_s
end

-- The wind-up you can see (2026-11-27, "I have never seen the wind-up"): while F is held
-- the slapping hand goes up and back behind the shoulder, higher the longer you charge.
-- Player 1's body reaches there (player.reach); player 2's body has no reach in the
-- engine, so it plays the raised-hands clip once instead.
-- (2026-11-27 rework, "the head moves and it does weird things": now the open-hand path below.)
--
-- The open-hand slap's path: the right hand moves along an arc round the right
-- shoulder, at shoulder height.
--   wind-up        out to the side and back (while F is held, wider as it charges)
--   sweep          sideways across the target's face; the hit lands when it gets there
--   follow-through on past the face, across the body, then the arm drops back
-- Each frame the hand is sent to the next point on the arc (person.reach). Only the
-- right arm takes the clip (mask clavicle_r), and the head keeps the walk's look
-- (person.headStill), so the head stays still.
-- A tap is a short quick slap, a full charge a big wide one: every number below goes
-- from its tap value to its full value with the charge k.
local SHOULDER_UP, SHOULDER_SIDE = 1.42, 0.18 -- m: the right shoulder from the feet
local ARC = tune.table("slap_arc", { -- { tap, full }; Inspector > Game settings > Slap arc (editor-first)
  -- the wind-up grows with the charge (Kees 2026-12-01; the stage-combat "preparation" in his reference videos,
  -- Learning/Slap): from the hand by the hip (idle) it rises beside the head, elbow bent and out, palm to the target,
  -- fingers up (raised); then it goes on back behind the shoulder as the arm lengthens (the apex, reached as the
  -- sweet spot starts). The chest turns back with it (the engine's reach turn). Let go early: the slap starts from there.
  wind      = {                   -- key poses: share of the wind-up, degrees round to the right, m out, m above the shoulder
    -- (Kees 15 Dec 22:17: "lean your body backwards so that basically your arm is at a 180 degrees pivot ... rotate it
    -- a 180 degrees to do the slap": the apex is straight behind the shoulder, the arm long, the chest turned back with
    -- it (K.WIND_TWIST, K.WIND_LEAN); it was 135 degrees, beside and a little behind)
    { e = 0.0, deg = 95,  r = 0.30, up = -0.42 },   -- idle: by the hip
    { e = 0.35, deg = 125, r = 0.42, up = 0.18 },   -- raised beside the head, elbow bent
    { e = 1.0, deg = 175, r = 0.62, up = 0.14 },    -- the apex: straight back behind the shoulder, the arm long
  },
  hitDeg    = -15,                -- the hit: just left of straight on from the right shoulder (in front of the face)
  -- m: as long as the arm goes, a tap too (G566, Kees 10 Dec 22:12: "the slap should always try to reach its maximum length";
  -- only a target nearer than that holds it back, below); a tap was cut short at 0.52 (Kees 2026-12-01)
  hitR      = { 0.66, 0.66 },
  -- 1: with nobody under the crosshair the hit point is put the drawn arm's full length from the drawn shoulder, so the
  -- arm is straight at the hit (BUILD 322e12fe7 G566 FAIL: "sweeps bent across the chest; never straight": 0.66 m from
  -- the guessed shoulder is short of the arm from the drawn one); 0: the arc's own radius as before
  straight  = 1,
  hitUp     = 0.18,               -- m above the shoulder (face height) when the crosshair isn't known
  followDeg = { 30, 50 },         -- follow-through: degrees on past the face, out to the left
  followR   = { 0.52, 0.56 },     -- the arm stays long (bent in, the forearm stood up by the chest)
  followUp  = { -0.08, -0.2 },    -- and drops as it slows
  -- (Kees 15 Dec 22:18: "the slap needs to be quick ... these slaps are almost instant": was pull 0.07/0.04, sweep
  -- 0.09/0.17, follow 0.10/0.22, and a tap's rise 0.26 s: about 0.45 s to the face)
  pull      = { 0.06, 0.04 },     -- s: from where the hand is to the wind-up (a tap barely wound up)
  sweep     = { 0.08, 0.10 },     -- s: wind-up to the face (the hit)
  follow    = { 0.12, 0.16 },     -- s: the face to the end
}, "Slap arc")
-- The clip the right arm takes for its hand shape (the path places the arm): the T-pose's
-- hand is flat, every finger straight. The first one the body has plays.
local OPEN_HAND = { "A_TPose", "Push_Loop" }
local function mix(v, k) return type(v) == "table" and v[1] + (v[2] - v[1]) * k or v end

-- The right shoulder and the body's way (forward f, right r) for a slap that way.
local function frame(person, dir)
  local f = Vec(dir.x, 0, dir.z):normalized()
  local r = Vec(-f.z, 0, f.x)
  return person.pos() + Vec(0, SHOULDER_UP, 0) + r * SHOULDER_SIDE, f, r
end
-- A point on the arc: deg round from forward toward the right, radius out, up above the shoulder.
local function arcPoint(sh, f, r, deg, radius, up)
  local a = math.rad(deg)
  return sh + (r * math.sin(a) + f * math.cos(a)) * radius + Vec(0, up, 0)
end
-- The wind-up's point for a share e of it (ARC.wind's key poses, eased between): degrees, radius, up.
local function windPose(e)
  local w = ARC.wind
  for i = 2, #w do
    if e <= w[i].e or i == #w then
      local a, b = w[i - 1], w[i]
      local u = math.max(0, math.min(1, (e - a.e) / math.max(1e-3, b.e - a.e)))
      u = u * u * (3 - 2 * u)
      return a.deg + (b.deg - a.deg) * u, a.r + (b.r - a.r) * u, a.up + (b.up - a.up) * u
    end
  end
end
-- How far the wind-up is for a charge k: all the way (the apex) once the charge reaches the sweet spot, eased.
local function windShare(k)
  local u = math.max(0, math.min(1, k / math.max(0.05, SWEET[1])))
  return u * u * (3 - 2 * u)
end
-- The way the palm faces at `deg` on the arc: the way the hand travels in the sweep (round toward the left), so the
-- palm leads and lands flat, not the knuckles or the hand's edge (Kees 2026-12-01: the palm faced down)
local function palmWay(f, r, deg)
  local a = math.rad(deg)
  return f * math.sin(a) - r * math.cos(a)
end
-- weight: how much the reach shows over the swing clip (player.reach); nil leaves the engine's default
-- (the clip mostly wins), 1 makes the arm go where it is sent (a wall the palm must really touch).
-- palm: the way the palm faces (a wall slap: into the wall, fingers up, player.reach's hand turn)
local function handTo(person, at, hold, weight, palm, fingers, body)
  if not person.reach then return end
  local o = { hand = "right", hold = hold or 0.05, weight = weight }
  if palm then o.palm, o.fingers = palm, fingers end
  if body then o.twist, o.lean, o.ease = body.twist, body.lean, body.ease end
  person.reach(at, o)
end
-- m off the wall the wrist is sent: player.reach places the hand bone there with the palm turned flat to the wall
-- (palm = into it, fingers up), so it is a palm's thickness, as player.reach says (PC wall test 2026-12-01: sent 0.19 m
-- off, as if the fingers pointed into the wall, the flat fingers stayed 13-19 cm short)
local K = tune.table("slap", { -- Inspector > Game settings > Slap (Kees 2026-12-06 editor-first)
  PALM_OFF = 0.03,
  FINGERS = 0.21, -- m: wrist to the open hand's fingertips
  TIP_REST = 0.02, -- m off the wall the fingertip joint rests
  TURN_DPS = 720, -- deg/s: the engine's turn to `face` (measured 2026-11-28: 180 deg in 0.25 s)
  -- Kees 15 Dec 20:36: "when you do a tap slap ... it should do the entire animation still, but it's lower value": a tap's
  -- arm swings as a charge of TAP_ANIM_K would (wind-up to the apex, the full sweep and follow-through); its push and
  -- damage stay the tap's. 0: the short quick tap swing before. Holding past Controls > Tap time (0.1 s) still starts
  -- the charge and its wind-up.
  TAP_ANIM_K = 1,
  -- Kees 15 Dec 21:35 ("the instant slap is the full extended animation but without the power ... not like the instant
  -- slap will instantly hit"): s a tap takes to bring the hand from the hip up and back to the wind-up's apex before
  -- the sweep (it took 0.12 s: it read as an instant hit). 0: the old 0.12 s.
  TAP_PULL_S = 0.12, -- (Kees 15 Dec 22:18 "a lot faster": 0.26 before)
  -- Kees 15 Dec 21:35: "the arm should look like a spear, so ... the wrist should not be rotated at all": 1 = the fingers
  -- run on along the forearm through the wind-up and the swing (player.reach's default); 0: fingers turned up (before)
  SPEAR_HAND = 1,
  -- Kees 15 Dec 21:35: "he closes his fists after a while": s between re-plays of the open hand clip while you hold
  -- the charge (the one-shot clip ended and the fist came back). 0: once (before)
  OPEN_HAND_EVERY_S = 0.35,
  -- Kees 15 Dec 21:35: "rotate the torso to the left ... to actually extend to try to hit with a lot of force": 1 = the
  -- chest turns into every slap (TURN_INTO, a tap to full), not only one aimed at a body; a wall in arm's reach ahead
  -- keeps square to it. 0: only on a body (before)
  TURN_INTO_ALWAYS = 1,
  -- Kees 15 Dec 22:17 ("rotating his upper torso basically to the back so that he can do a full wide swing ... lean your
  -- body backwards ... the insta slap is that same motion with less force"): the chest's own turn (degrees, + to the
  -- left) and lean back (+) at the wind-up's apex, at the hit and at the end of the follow-through, eased along the
  -- swing (player.reach twist / lean). The legs stay; a tap plays it all as fast. BODY_SHAPE 0: the reach's own small
  -- turn toward the hand (before).
  BODY_SHAPE = 1,
  -- Kees 15 Dec 23:36 ("his hand does not stretch out entirely ... it looks like he's hooking"): the arc's points were
  -- measured from a guessed shoulder, and the chest's turn (BODY_SHAPE) moved the real one toward them, so the elbow
  -- bent. 1: from the wind-up's apex through the sweep the hand goes the drawn arm's whole length (SPEAR_REACH of it)
  -- from the drawn shoulder, the way the arc points: a straight arm, like a spear. 0: the arc's own radius (before).
  SPEAR_ARM = 1,
  SPEAR_REACH = 0.99,
  -- Kees 15 Dec 23:36: "if you hold the button for 150 milliseconds, then the charge animation bumps in. Otherwise ... an
  -- instant slap": s a press may last and still be a tap (the shared Controls > Tap time, 0.1 s, was shorter than a
  -- quick press, so most taps started the charge and swung the charge's small first share)
  TAP_HOLD_S = 0.15,
  -- 1: every slap's arm plays the whole wind-up and swing (a tap, a short hold and a full charge look alike); the charge
  -- only sets the strength, and how far back the held pose goes. 0: a part-charged release swung a part-size arc (before)
  ALWAYS_FULL_SWING = 1,
  WIND_TWIST = -75,
  WIND_LEAN = 12,
  HIT_TWIST = 25,
  HIT_LEAN = -6,
  FOLLOW_TWIST = 45,
  FOLLOW_LEAN = -8,
  WIND_EASE_S = 0.12, -- s the arm and chest take to start following a held wind-up
  SWING_EASE_S = 0.04, -- s the same once the swing goes (a tap's rise shows at once: before, it faded in over 0.4 s,
                       -- longer than the tap's whole rise, so the hand never got up and it read as a push forward)
  ARM = 0.66, -- m: shoulder to wrist, the arm straight
  HAND_R = 0.05, -- m: the palm, for the touch (hurtboxes.lua)
  SKIN_OFF = 0.07, -- m: how far pushOut keeps the wrist off a face or body (the palm's 5 cm and 2 cm)
  PALM_C = 0.08, -- m: wrist to the palm's middle
  -- m added to the palm's touch on a body (G569, Kees 10 Dec 22:17 "slap hits feel unreliable"): a palm this close to
  -- the skin lands. 0: the touch exactly as drawn. [theory] 0.02; each miss logs how close the palm came (PC look)
  HIT_SLOP = 0.02,
  -- (G569 round 2, BUILD 12 Dec: a rival straight ahead at 0.55-1.15 m, the crosshair ray on no body, every slap
  -- whiffed: the blind arc swept on past and the drawn hand, frames behind its path, never got to the chest) 1: a
  -- body already in the blind arc's way, shoulder to the arc's hit point and on to the fingertips, is where the palm
  -- goes and waits, as a crosshair on it does. Nothing is aimed for you: only what the swing passes through. 0: before.
  PATH_TOUCH = 1,
  -- (G244, BUILD 92cc6a0dd slap trace: a close tap aimed at the face touched the chest on its way up at +633 ms, the
  -- hand got to the face at +717 ms, and the slap counted on the chest) 1: aimed at one part of a body, the palm
  -- passing another part of that body on its way is kept, as a finger touch is, and the slap lands where it was aimed
  -- if the palm gets there before its wait at the point ends; else the part it passed. 0: the first part touched.
  AIMED_ZONE = 1,
  -- (G244 r3) 1: a fingertip on the aimed part stops the palm's press into it (the hand stayed 26 mm in a head); 0: before
  FINGER_STOPS_PRESS = 1,
  -- (G244 r4) m more the wrist keeps off the one it slapped during the follow-through (the fingers stayed out of the face);
  -- 0: before
  FOLLOW_CLEAR_M = 0.12,
  FINGER_M = 0.12,    -- m from the wrist to the drawn fingertips' middle, kept off the struck head after a hit (G244 r6)
  PRESS_BACK_M = 0.02, -- m the press goes back from where the fingertip touched
}, "Slap")
local DEBUG_WALL = khy.option and khy.option("wall_test") == "trace"
local TRACE_CLEAR = khy.option and khy.option("slap_test") == "trace" -- (G244 r5: the follow-through clear, a line a frame)

-- The body and the arm move together (2026-11-28, "the body should move with the arm"):
-- the arc is always placed round the body's own shoulder, as the body faces NOW. Letting go
-- turns the body to the aim (the engine's turn, TURN_DPS) and the hand only sweeps once the
-- body faces there, so a slap behind you is slower by the turn and the arm never swings
-- through your own body.
-- Test switch KHY_OPTION_SLAP_PALM_R=0.01: a smaller palm touch, as a hand turned a little off the face (the PC's
-- open-hand clip; the cloud has no clip), to prove a slap still lands by pressing in (PC slap test 2026-12-02)
K.HAND_R = tonumber(khy.option and khy.option("slap_palm_r") or "") or K.HAND_R
K.HIT_SLOP = tonumber(khy.option and khy.option("slap_slop") or "") or K.HIT_SLOP -- (KHY_OPTION_SLAP_SLOP=0: the before)
K.PATH_TOUCH = tonumber(khy.option and khy.option("slap_path") or "") or K.PATH_TOUCH -- (KHY_OPTION_SLAP_PATH=0: the before)
-- degrees the body turns past the aim into the slap, a tap to a full charge: the slapping shoulder comes forward
-- (Kees 2026-12-01: "the body turns to extend the range"; the reference films: the chest turns into the slap)
local TURN_INTO = tune.table("slap_turn_into", { 10, 35 }, "Slap: body turn into it (tap, full)")
local DEBUG_SLAP = khy.option and (khy.option("slap_test") == "trace" or khy.option("wall_test") == "trace")
local function flatDir(v)
  local f = Vec(v.x, 0, v.z)
  return f:length() > 1e-3 and f:normalized() or nil
end
local function turnDeg(a, b)
  local fa, fb = flatDir(a), flatDir(b)
  if not (fa and fb) then return 0 end
  return math.deg(math.acos(math.max(-1, math.min(1, fa:dot(fb)))))
end
local function bodyFrame(person) return frame(person, flatDir(person.facing()) or Vec(0, 0, 1)) end

-- While F is held: the hand goes out to the side and back at shoulder height, wider the longer.
-- It winds up round the body as it stands (the turn to the aim comes on letting go).
local spear -- (below, by armOf: the arc's point made a straight arm)
local function windUp(person, st, k)
  if not st.still then st.still = true; person.headStill(true) end
  if not st.wound then
    -- only the right hand takes the cast's open hand, flat fingers (the path below places the arm). (Masked to the
    -- whole arm, the clip's straight T-pose arm showed at once while the reach faded in over its 0.4 s: the arm shot
    -- out 0.9 m and into a wall 0.75 m off before the wind-up, cloud wall test 2026-12-02; Kees saw it as "extended
    -- at max length at once")
    person.strike(OPEN_HAND, { rate = 1, mask = { "hand_r" } })
    st.openAt = khy.time()
  elseif K.OPEN_HAND_EVERY_S > 0 and khy.time() - (st.openAt or 0) > K.OPEN_HAND_EVERY_S then
    person.strike(OPEN_HAND, { rate = 1, mask = { "hand_r" } }) -- (the flat hand again: no fist while you hold)
    st.openAt = khy.time()
  end
  local sh, f, r = bodyFrame(person)
  local share = windShare(k)
  local deg, rad, up = windPose(share)
  -- weight 1: the path shows, not the open-hand clip's T-pose arm (Kees 2026-12-01: "extended at max length at once,
  -- the palm facing down"); the palm to the target, fingers up
  local at = arcPoint(sh, f, r, deg, rad, up)
  at = spear(person, sh, at, math.max(0, (share - 0.35) / 0.65)) -- (straight from the raised pose on to the apex)
  local body = K.BODY_SHAPE == 1 and { twist = K.WIND_TWIST * share, lean = K.WIND_LEAN * share, ease = K.WIND_EASE_S } or nil
  handTo(person, at, 0.25, 1, f, K.SPEAR_HAND ~= 1 and Vec(0, 1, 0) or nil, body)
  if DEBUG_SLAP and person.bone then
    local d, ua = person.bone("hand_r"), person.bone("upperarm_r")
    if d and ua then print(string.format("SLAPDBG wind k %.2f deg %.0f r %.2f up %.2f drawn->at %.3f at-ua %.3f drawn-ua %.3f", k, deg, rad, up, (d - at):length(), (at - ua):length(), (d - ua):length())) end
  end
  st.wound = k
end

-- Letting go: the swing plays at once (a big open-hand sweep for a charged slap, a quick
-- cross for a tap) and the hit lands when the hand gets there, `hitAt` seconds later,
-- so you see the hand travel before the other one reacts.
-- The drawn shoulder and arm length (shoulder to wrist, the arm straight), else the guessed shoulder and ARM
local function armOf(person, sh)
  local ua = person.bone and person.bone("upperarm_r")
  local la = ua and person.bone("lowerarm_r")
  local hand = la and person.bone("hand_r")
  if not hand then return sh, K.ARM end
  local arm = (la - ua):length() + (hand - la):length()
  if arm < 0.3 or arm > 1.0 then return sh, K.ARM end
  return ua, arm
end
-- the arc's point `at` made a straight arm: the drawn arm's whole length from the drawn shoulder, the same way (SPEAR_ARM)
spear = function(person, sh, at, share)
  if K.SPEAR_ARM ~= 1 or (share or 1) <= 0 then return at end
  local ua, arm = armOf(person, sh)
  local d = at - ua
  if d:length() < 0.05 then return at end
  local straight = ua + d:normalized() * (arm * K.SPEAR_REACH)
  return at + (straight - at) * math.min(1, share or 1)
end
local crosshairBody -- (below, by the sweep's aim)
local release
local ROCKET, DUNK = S.rocket or {}, S.dunk or {}
local SLIDE_SLAP = S.slide_slap or {} -- (G508: the slide slap swings as Slide_Exit plays; items.json slap.slide_slap)
-- a charged slap while running or in the air: the rocket's dash or the dunk's wait for the ground first (Think)
local function special(person, cs)
  local st = state[person.id]
  local k = cs.charge
  if not cs.plain and SLIDE_SLAP.at_exit and slideOf(person) == "slide" then
    st.slideSlap = { cs = cs, since = khy.time() }
    print(string.format("slap: %s slide slap: it swings as the slide ends (charge %.2f)", person.id, k))
    return true
  end
  if cs.plain or slideOf(person) then return false end
  if DUNK.on ~= false and k >= (DUNK.min_charge or 0.5) and airborne(person) then
    st.dunk = { cs = cs, since = khy.time() }
    print(string.format("slap: %s winds a dunk slap in the air (charge %.2f): it lands with the body", person.id, k))
    return true
  end
  if ROCKET.on ~= false and k >= (ROCKET.min_charge or 0.5) and (st.speed or 0) >= (ROCKET.min_speed or 5) then
    local f = flatDir(aimDir(person)) or person.facing()
    st.rocket = { cs = cs, dir = f, till = khy.time() + (ROCKET.dash_s or 0.25) }
    if person.push then person.push(f * (ROCKET.dash_speed or 14)) end
    if shared.cb.speedLines then shared.cb.speedLines(0.8, ROCKET.dash_s or 0.25, person.id) end
    whoosh(person.pos() + Vec(0, 1.2, 0), 1)
    print(string.format("slap: %s rocket slap: dashes %.1f m/s for %.2f s (running %.1f m/s)", person.id, ROCKET.dash_speed or 14,
      ROCKET.dash_s or 0.25, st.speed or 0))
    return true
  end
  return false
end
-- the dunk lands: a slam round the body, everyone in reach slapped outward
local function dunkLands(person, cs)
  local at = person.pos()
  local k = cs.charge
  local radius = DUNK.radius_m or 2.6
  local gx = shared.cb.gloveX and shared.cb.gloveX(person.id) or 1 -- (gloves, G553)
  local push = S.push_max * cs.force * (DUNK.push or 1.6) * gx
  local damage = (S.person[1] + (S.person[2] - S.person[1]) * k) * (DUNK.damage or 2) * gx
  print(string.format("slap: %s dunk slap lands (radius %.1f m, push %.1f, damage %.1f)", person.id, radius, push, damage))
  if fx then fx.play("dust", at, { normal = Vec(0, 1, 0), scale = 1.5 }) end
  smackSound(at + Vec(0, 0.5, 0), 1)
  if shared.cb.impact then shared.cb.impact("cb_slap_sweet", at, Vec(0, 1, 0), 1, { person.id }) end
  -- a slam round the body: everyone in reach (not you) thrown outward, as a blast from where you land (one hit each)
  hook.Run("CbBlast", at + Vec(0, 0.6, 0), radius, push, damage, person.id, person.id)
  for _, c in ipairs(shared.cb.cratesNear(at, radius + 0.8)) do
    local off = Vec(c.pos.x - at.x, 0, c.pos.z - at.z)
    if c.state == "rest" and off:length() > 0.01 then shared.cb.push(c, (off:normalized() + Vec(0, 0.6, 0)):normalized() * push) end
  end
  if shared.cb.attack then shared.cb.attack(person.id) end
  state[person.id].ready = khy.time() + S.recover_s
end
shared.cb.slapAirborne = function(pid) local p = shared.cb.people and shared.cb.people[pid]; return p ~= nil and airborne(p) end
shared.cb.slapSpecial = function(pid) local st = state[pid]; return st and (st.rocket and "rocket" or st.dunk and "dunk") or nil end
-- For proofs (zz_round1212.lua "slaps"): a rocket slap now as if you ran (a stood-still proof body has no run), or a
-- dunk slap now (call it while in the air: after player.jump{hold = ...})
shared.cb.slapMoveAs = function(pid, kind)
  local person = shared.cb.people and shared.cb.people[pid]
  if not person then return false end
  state[pid] = state[pid] or { charging = false, start = 0, ready = 0 }
  if kind == "rocket" then state[pid].speed = math.max(state[pid].speed or 0, (ROCKET.min_speed or 5) + 1) end
  return special(person, releasedAfter(pid, 0.7))
end

release = function(person, cs)
  local st = state[person.id]
  if special(person, cs) then return end
  local k = cs.charge
  -- the arm's motion: smaller for a slide slap (the legs are in Slide_Exit; only the arm swings, a quick small one)
  local kv = cs.small and k * cs.small or k
  -- a tap (let go before the wind-up began): the whole swing, the tap's strength (TAP_ANIM_K)
  if not cs.small and st.wound == nil and K.TAP_ANIM_K > kv then
    print(string.format("slap: %s tap: the whole swing (as charge %.2f), its strength stays charge %.2f", person.id, K.TAP_ANIM_K, k))
    kv = K.TAP_ANIM_K
  elseif not cs.small and K.ALWAYS_FULL_SWING == 1 and kv < 1 then
    print(string.format("slap: %s let go at charge %.2f: the whole swing, that charge's strength", person.id, k))
    kv = 1
  end
  local dir = aimDir(person)
  -- the crosshair on someone: the body faces a little left of the aim, more the more it is charged, so the right
  -- shoulder comes forward (a slap at a wall keeps square to it: turning, the fingers came off the face again, cloud
  -- wall test 2026-12-01)
  local afSh, af, ar = frame(person, flatDir(dir) or Vec(0, 0, 1))
  local onBody = crosshairBody(person, afSh)
  local into = onBody and math.rad(mix(TURN_INTO, k)) or 0
  if not onBody and K.TURN_INTO_ALWAYS == 1 and not physics.raycast(afSh, af, K.ARM + 0.4) then
    into = math.rad(mix(TURN_INTO, math.max(k, kv * 0.5))) -- (a tap's whole swing turns the chest half a full one's)
  end
  if onBody then
    -- a face past the palm's reach: the chest turns further into the slap so the shoulder comes forward (Kees
    -- 2026-12-01 "the body turns to extend the reach"). A tap turned 10 deg (3 cm of shoulder), so a face at the
    -- edge of the arm took the palm to 5-6 cm short of it (up to the charged turn, 35 deg: at 49 the palm met the chest) and only the palm's 5 cm touch reached: on the PC (open-
    -- hand clip) and with a smaller palm touch in the cloud, tap and half whiffed at +46 / +76 ticks (2026-12-02)
    local ua, arm = armOf(person, afSh)
    local ul = person.bone and person.bone("upperarm_l")
    local half = ul and math.max(0.1, math.min(0.3, (ua - ul):length() * 0.5)) or 0.18
    local short = (onBody.pos - ua):length() - (arm + K.PALM_C - 0.03)
    if short > 0 then into = math.max(into, math.min(math.rad(TURN_INTO[2]), math.asin(math.min(1, math.sin(into) + short / half)))) end
  end
  local face = af * math.cos(into) - ar * math.sin(into)
  if not st.still then st.still = true; person.headStill(true) end
  local wound = st.wound ~= nil
  local turn = turnDeg(person.facing(), face)
  local sw = {
    t = 0, k = cs.small and k or kv, dir = dir, cs = cs, hit = false, turn = turn, into = math.deg(into),
    windDeg = select(1, windPose(windShare(kv))), windR = select(2, windPose(windShare(kv))), windUp = select(3, windPose(windShare(kv))),
    pull = wound and mix(ARC.pull, kv) or ARC.pull[1] + 0.05, -- not wound up at all: a little longer to get there
    fromRest = not wound, -- (a tap: the hand rises along the wind-up's poses during the pull, the chest turning back with it)
    sweep = mix(ARC.sweep, kv), follow = mix(ARC.follow, kv),
  }
  -- a tap's whole swing: the hand rises and goes back to the apex in TAP_PULL_S, seen, then the sweep (Kees 21:35)
  if not wound and not cs.small and K.TAP_PULL_S > 0 then sw.pull = math.max(sw.pull, K.TAP_PULL_S) end
  -- the turn first: the hand keeps its wind-up beside the turning body until it faces the aim
  sw.pull = math.max(sw.pull, turn / K.TURN_DPS + 0.03)
  sw.hitAt = sw.pull + sw.sweep
  st.swing, st.wound, st.raised = sw, nil, nil
  -- only the right hand takes the clip (the cast's open palm); the path places the arm
  person.strike(OPEN_HAND, { rate = 1, hitAt = sw.hitAt, mask = { "hand_r" }, face = face })
  whoosh(person.pos() + Vec(0, 1.4, 0), k)
  st.ready = khy.time() + sw.hitAt + S.recover_s
end

-- Where the sweep goes, worked out when it starts (the body faces the aim by then):
-- the arc passes through the target's head, so the palm meets the cheek on its way.
-- The arc's aim, set when the sweep starts (Kees 2026-12-01: no aiming for anyone; you aim, and a slap that is
-- too close or ducked under whiffs): straight on from the right shoulder, as long as the arm goes (a tap shorter),
-- as high or low as the crosshair points there, within the arm's range.

-- Where the crosshair ray first meets a body's hurt boxes (the head and limbs as drawn: the physics capsule is wider
-- than a face), within an arm and a bit past the shoulder; nil when it is on no one. The ray starts past your own body
-- (a camera behind it would hit it).
crosshairBody = function(person, sh)
  if shared.cb.proofAim or not (person.eye and shared.cb.touch) then return nil end
  local eye, look = person.eye()
  local flat = look and Vec(look.x, 0, look.z):length() or 0
  if not eye or flat < 0.05 then return nil end
  local ahead = Vec(look.x, 0, look.z) * (1 / flat)
  local back = math.max(0, Vec(sh.x - eye.x, 0, sh.z - eye.z):dot(ahead))
  local dir = look:normalized()
  local from = eye + dir * (back / math.max(0.05, flat / look:length()) + 0.25)
  for t = 0, K.ARM + 0.8, 0.02 do
    -- (G244 r2: who and which part too; without them the aimed-part rule never came on, 2059f887c still 4/5)
    local c = shared.cb.touch(from + dir * t, 0.01, person.id)
    if c then return { pos = from + dir * t, who = c.who, zone = c.zone } end
  end
  return nil
end

local function aimSweep(person, sw)
  if sw.aimed then return end
  local sh, f, r = bodyFrame(person)
  sw.hitDeg, sw.hitR = ARC.hitDeg + (sw.into or 0), mix(ARC.hitR, sw.k) -- (in front of the aim: the body turned past it)
  sw.hitUp = ARC.hitUp
  if not shared.cb.proofAim and person.eye then
    local eye, look = person.eye()
    local flat = look and Vec(look.x, 0, look.z):length() or 0
    if eye and flat > 0.05 then
      -- the crosshair ray's height where it passes the arc (a camera behind the body sees from further back)
      local ahead = Vec(look.x, 0, look.z) * (1 / flat)
      local back = math.max(0, Vec(sh.x - eye.x, 0, sh.z - eye.z):dot(ahead))
      sw.hitUp = math.max(-0.35, math.min(0.35, eye.y + look.y / flat * (back + sw.hitR) - sh.y))
      -- what the crosshair points at, if the arm reaches it: the palm goes for that point (Kees 2026-12-01: "reach the
      -- maximum point of the raycast of the pointer ... match where the hand can reach"); you still have to point at
      -- the face, nothing aims for you. The ray starts past your own body (a camera behind it would hit it).
      local hit = crosshairBody(person, sh)
      -- (only a body: a wall keeps the arc, which stops on its face; the wall test passed 6/6 on the PC that way, and
      -- aimed at a wall's point the cloud's tap and charged slaps at 0.60 m fell 5-8 cm short of it)
      if DEBUG_SLAP and not hit then print("SLAPDBG aim: the crosshair ray is on no body") end
      if hit then
        -- (as far as the palm reaches from the drawn shoulder: the arm straight, and a charged slap turns the chest into
        -- it; a tap barely turns. Cloud slap test 2026-12-01: capped at the arc's own radius, a face 0.70 m off was
        -- never in reach; and judged from the guessed shoulder (6-14 cm off the drawn one) the wrist was sent 8 cm past
        -- what the arm reaches, so the drawn hand trailed round the shoulder at full stretch and never got there)
        local ua, arm = armOf(person, sh)
        local toHit = hit.pos - ua
        -- (the body has turned into it by now: the shoulder is where it hits from. Past the palm's reach but in the
        -- fingers' it is a fingers slap, weaker (Kees 2026-12-01): the arm goes straight at it)
        local reach = arm + K.FINGERS * 0.95
        -- (the palm's middle a little into the skin's hurt box: the touch is a 5 cm sphere there; the hand itself is
        -- kept out of the head by pushOut)
        local wrist = ua + toHit:normalized() * math.min(arm, toHit:length() - K.PALM_C + 0.03)
        local off = wrist - sh
        local d = Vec(off.x, 0, off.z):length()
        local deg = math.deg(math.atan(off:dot(r), off:dot(f)))
        if DEBUG_SLAP then print(string.format("SLAPDBG aim hit %.2f from the shoulder, arm %.2f, reach %.2f, deg %.0f up %.2f", toHit:length(), arm, reach, deg, off.y)) end
        if toHit:length() <= reach and d > 0.2 and deg > -40 and deg < 40 then
          sw.hitDeg = math.max(-32, math.min(30, deg))
          sw.hitR = math.max(0.3, d)
          sw.hitUp = math.max(-0.35, math.min(0.35, off.y))
          sw.pointed = hit.pos
          sw.pointedAt = { who = hit.who, zone = hit.zone }
        end
      end
    end
  end
  -- the crosshair on no body: a body in the blind arc's own way (K.PATH_TOUCH) is where the palm goes, from the shoulder
  -- straight through the arc's hit point as far as the fingertips reach (G569 round 2)
  if not sw.pointed and (K.PATH_TOUCH or 0) ~= 0 and shared.cb.touch then
    local ua, arm = armOf(person, sh)
    local to = arcPoint(sh, f, r, sw.hitDeg, sw.hitR, sw.hitUp) - ua
    local len = to:length()
    if len > 0.05 then
      local dir = to * (1 / len)
      for t = 0.2, arm + K.FINGERS * 0.95, 0.02 do
        local c = shared.cb.touch(ua + dir * t, 0.03, person.id)
        if c then
          local p = ua + dir * t
          local off = (ua + dir * math.min(arm, t - K.PALM_C + 0.03)) - sh
          sw.hitDeg = math.max(-32, math.min(30, math.deg(math.atan(off:dot(r), off:dot(f)))))
          sw.hitR = math.max(0.3, Vec(off.x, 0, off.z):length())
          sw.hitUp = math.max(-0.35, math.min(0.35, off.y))
          sw.pointed, sw.pathTouch = p, true
          if khy.option and khy.option("proof") then
            print(string.format("slap: %s blind arc meets %s's %s %.2f m from the shoulder: the palm goes there", person.id,
              tostring(c.who), tostring(c.zone), t))
          end
          break
        end
      end
    end
  end
  if not sw.pointed and ARC.straight == 1 then
    local ua, arm = armOf(person, sh)
    local to = arcPoint(sh, f, r, sw.hitDeg, sw.hitR, sw.hitUp) - ua
    local len = to:length()
    if len > 0.05 and len < arm then
      local off = (ua + to * (arm / len)) - sh -- (the wrist the whole arm out, the same way)
      sw.hitDeg = math.max(-32, math.min(30, math.deg(math.atan(off:dot(r), off:dot(f)))))
      sw.hitR = Vec(off.x, 0, off.z):length()
      sw.hitUp = math.max(-0.35, math.min(0.35, off.y))
      if khy.option and khy.option("proof") then
        print(string.format("slap: %s arm straight at the hit: %.2f m out (the arc gave %.2f)", person.id, arm, len))
      end
    end
  end
  sw.followR, sw.followUp = mix(ARC.followR, sw.k), mix(ARC.followUp, sw.k) + (sw.hitUp - ARC.hitUp)
  sw.followDeg = sw.hitDeg - mix(ARC.followDeg, sw.k)
  sw.aimed = true
end

-- How far the drawn fingertips are off a wall: the closest of the five last finger joints (nil without a drawn body)
local TIPS = { "thumb_03_r", "index_03_r", "middle_03_r", "ring_03_r", "pinky_03_r" }
local function fingertipGap(person, wall)
  if not person.bone then return nil end
  local best
  for _, name in ipairs(TIPS) do
    local b = person.bone(name)
    if b then
      local g = (b - wall.pos):dot(wall.normal)
      if not best or g < best then best = g end
    end
  end
  return best
end

-- Something hard between the shoulder and the arc's point (a wall, a post; not a crate or a body, those are hits):
-- the arc stops there, it never goes through.
local function wallOnArc(person, sh, at)
  local d = at - sh
  local len = d:length()
  if len < 0.05 then return nil end
  -- (on past the arc's point by the open hand's length: the drawn fingers reach ~0.2 m past the wrist, cloud wall test
  -- 2026-12-01: a charged slap 0.75 m off put them 16 cm into a wall the wrist's arc stopped short of)
  local hit = physics.raycast(sh, d / len, len + K.FINGERS)
  if not hit or not hit.normal or math.abs(hit.normal.y) > 0.5 then return nil end
  if shared.cb.cratesNear and #shared.cb.cratesNear(hit.pos, 0.5) > 0 then return nil end
  if shared.cb.touch and shared.cb.touch(hit.pos, 0.25, person.id) then return nil end
  return hit
end

-- Each frame of a swing: the hand's next point on the arc; the hit when the palm touches a body or a wall.
local function ease(u, out) u = math.max(0, math.min(1, u)); return out and 1 - (1 - u) * (1 - u) or u * u end
local function swingStep(person, st, dt)
  local sw = st.swing
  local stopAt = shared.cb.slapProofStop and shared.cb.slapProofStop(sw) -- filmed proofs: hold the hand at one moment
  if stopAt and sw.t + dt > stopAt then dt = math.max(0, stopAt - sw.t) end
  sw.t = sw.t + dt
  local sh, f, r = bodyFrame(person) -- round the body as it faces now: the arm turns with it
  local deg, rad, up
  if sw.t >= sw.pull then aimSweep(person, sw) end
  -- pointed at a body: the hand's path stops at the point until the palm is there (or a moment passed), then follows
  -- through. The drawn hand comes several frames after its path in a fast sweep (cloud slap test 2026-12-01: up to
  -- 0.9 m behind, so a path that swept on past the face never let the palm get to it)
  -- (a wall on the arc too: a charged sweep's drawn hand was still 15 cm off a wall 0.50 m away when the path had
  -- swept on past it, and it never touched: cloud wall test 2026-12-02)
  if (sw.pointed or sw.wallHit) and not sw.hit and sw.t >= sw.hitAt then
    sw.holdEnd = sw.holdEnd or sw.hitAt + 0.35
    if sw.t < sw.holdEnd then sw.hitAt = sw.t end
  end
  if sw.t < sw.pull then          -- out to the wind-up, beside the body while it turns
    deg, rad, up = sw.windDeg, sw.windR, sw.windUp
    -- a tap: up from the hip through the raised pose to the apex, seen (Kees 15 Dec 22:17: "his hand doesn't go up
    -- entirely. He just like pushes something away in front of him")
    if sw.fromRest and K.BODY_SHAPE == 1 then deg, rad, up = windPose(windShare(sw.k) * math.min(1, sw.t / math.max(0.01, sw.pull))) end
  elseif sw.t < sw.hitAt then     -- the sweep: speeding up, the palm leading
    local u = ease((sw.t - sw.pull) / sw.sweep, false)
    deg = sw.windDeg + (sw.hitDeg - sw.windDeg) * u
    rad = sw.windR + (sw.hitR - sw.windR) * u
    up = sw.windUp + (sw.hitUp - sw.windUp) * ease((sw.t - sw.pull) / sw.sweep * 1.6, true)
  else                            -- the follow-through: slowing down, on across the body
    local u = ease((sw.t - sw.hitAt) / sw.follow, true)
    deg = sw.hitDeg + (sw.followDeg - sw.hitDeg) * u
    rad = sw.hitR + (sw.followR - sw.hitR) * u
    up = sw.hitUp + (sw.followUp - sw.hitUp) * u
  end
  local at = arcPoint(sh, f, r, deg, rad, up)
  -- a straight arm from the apex through the sweep to the hit (SPEAR_ARM); the follow-through bends in again
  if sw.t < sw.hitAt then
    local share = sw.t >= sw.pull and 1 or (sw.fromRest and math.max(0, (math.min(1, sw.t / math.max(0.01, sw.pull)) - 0.35) / 0.65) or 1)
    at = spear(person, sh, at, share)
  end
  if sw.pointed and not sw.hit and sw.t >= sw.hitAt then
    -- the point follows what the crosshair is on while the hand waits (the face moves: an idle sways the head, a
    -- push moves the body); off every body, the last point stays
    local now = crosshairBody(person, sh)
    if now then sw.pointed, sw.pointedAt = now.pos, { who = now.who, zone = now.zone } end
    -- waiting at the face: straight from the shoulder as it is drawn now (the body is still turning into the slap;
    -- the arc's point, worked out from where the shoulder was, stayed 15 cm short: cloud slap test 2026-12-01)
    -- and it presses on in while nothing is touched, up to 8 cm in 0.2 s: the cloud's hits landed with the hand bone
    -- still 6 cm off the face (the palm's sphere only), so on the PC, whose open-hand clip turns the hand a little
    -- differently, the same slap waited its 0.35 s at the face and whiffed (PC slap test 3/5, 2026-12-02). The
    -- touch ends the press; pushOut keeps the hand out of the head.
    sw.pressFrom = sw.pressFrom or sw.t
    local press = math.min(0.08, (sw.t - sw.pressFrom) * 0.4)
    -- (G244 r3, BUILD 0bcb45b9a: tap_close now hit the head, but the hand went 26 mm into it, over the test's 20: the
    -- fingertips were on the face, kept for the palm, and the press drove them on in) a fingertip on the aimed part
    -- stops the press there, PRESS_BACK_M back from where it was; the palm lands if it gets there, else the fingers
    local fc, aim = sw.fingerC, sw.pointedAt
    if (K.FINGER_STOPS_PRESS or 0) ~= 0 and fc and fc.fingers and aim and fc.who == aim.who and fc.zone == aim.zone then
      sw.pressHold = sw.pressHold or math.max(0, press - (K.PRESS_BACK_M or 0))
      press = math.min(press, sw.pressHold)
    end
    local ua, arm = armOf(person, sh)
    local to = sw.pointed - ua
    at = ua + to:normalized() * math.min(arm, to:length() - K.PALM_C + 0.03 + press)
  end
  local live = not (shared.cb.over or not person.playing() or (shared.cb.isDown and shared.cb.isDown(person.id)))
  local drawn = (person.bone and person.bone("hand_r")) or (person.hand and person.hand()) -- (the hand bone: what player.reach places)

  -- a wall in the arc's way (from the sweep on): the palm turns flat to it and the arc stops on it
  local palmTo
  if sw.t >= sw.pull and not (sw.hit and not sw.wallHit) then
    local hit = sw.wallHit or wallOnArc(person, sh, at)
    if hit then
      local n = hit.normal
      sw.wallHit = hit
      palmTo = n * -1
      local onWall = at + n * (K.PALM_OFF - (at - hit.pos):dot(n)) -- the arc's point moved out onto the wall's face
      if (at - hit.pos):dot(n) < K.PALM_OFF then at = onWall end
      local tipGap = fingertipGap(person, hit)
      if tipGap and drawn then
        -- the first fingertip on the wall: the hand stays where it is drawn then (the reach eases after its aim, so an
        -- aim on past the touch carries the fingers into the wall: PC and cloud traces 2026-12-01); a tip past its
        -- rest is taken back out at once
        -- (one frame ahead, Kees's contact rule "predict one frame, never pass tolerance": a quick tap came 15 cm a frame
        -- and went from 7.6 cm off to 2-4 cm into the wall before the hold caught it, cloud wall test 2026-12-02)
        local prevTip = sw.lastTipGap
        local nextGap = prevTip and tipGap + (tipGap - prevTip) or tipGap
        sw.lastTipGap = tipGap
        if (tipGap <= K.TIP_REST + 0.015 or nextGap <= K.TIP_REST) and not sw.tipTouchAt then
          sw.tipTouchAt, sw.heldAt = sw.t, drawn
        end
        if sw.heldAt then
          -- the fingertips eased onto their rest on the face: in by half of what is left each frame, out at once by
          -- what is past. Moved in by the whole gap at once, a charged slap's turning palm carried them 9 cm in; out by
          -- what the next frame would put past (the hand is held now, it doesn't go on) it stood 10 cm off: cloud wall
          -- test 2026-12-02
          if tipGap < K.TIP_REST then
            sw.heldAt = sw.heldAt + n * (K.TIP_REST - tipGap)
          elseif tipGap > K.TIP_REST + 0.005 and sw.t - sw.tipTouchAt < 0.15 then
            sw.heldAt = sw.heldAt - n * ((tipGap - K.TIP_REST) * 0.5)
          end
          -- (never the wrist itself past the palm's thickness off the face: chasing fingertips that were being pulled
          -- away, the hold walked 13 cm into the wall, cloud wall test 2026-12-02)
          local hg = (sw.heldAt - hit.pos):dot(n)
          if hg < K.PALM_OFF then sw.heldAt = sw.heldAt + n * (K.PALM_OFF - hg) end
          at = sw.heldAt
        end
        -- the palm landed: a fingertip on the wall and the wrist no longer coming in (PC probe 2026-12-01: knocking on
        -- the first fingertip, the dust came ~0.13 s before the palm was on the wall)
        local wristGap = (drawn - hit.pos):dot(n)
        -- (and a fingertip on it now: cloud wall test 2026-12-01, the body turning into a charged slap took the
        -- fingers 8 cm back off the wall before the 0.15 s were up, and it knocked anyway)
        -- (or the hand turning back off the face it was on: the shoulder drew back and the tips left it after one
        -- frame on it, so neither of the above came; cloud wall test 2026-12-02)
        local turnedBack = prevTip and ((prevTip <= K.TIP_REST + 0.02 and tipGap > prevTip + 0.005)
          or (tipGap <= K.TIP_REST + 0.02 and tipGap > prevTip - 0.005) -- (on the face and no longer coming in)
          or tipGap <= K.TIP_REST + 0.003) -- (at their rest on it)
        sw.palmLanded = sw.tipTouchAt ~= nil and (turnedBack or tipGap <= K.TIP_REST + 0.02 and (sw.t - sw.tipTouchAt >= 0.15
          or (sw.lastWristGap and dt > 1e-4 and (sw.lastWristGap - wristGap) / dt < 0.05)))
        sw.lastWristGap = wristGap
        if DEBUG_WALL then print(string.format("SLAPDBG t%.3f pull %.3f tip %.3f wristGap %.3f atGap %.3f touch %s landed %s hit %s", sw.t, sw.pull, tipGap, wristGap, (at - hit.pos):dot(n), tostring(sw.tipTouchAt), tostring(sw.palmLanded), tostring(sw.hit))) end
      else
        sw.palmLanded = (at - onWall):length() < 0.02 or (at - hit.pos):dot(n) <= K.PALM_OFF + 1e-3 -- (no drawn hand: the arc's point on the wall)
      end
    end
  end

  if sw.aimed and shared.cb.touch and not sw.hit then
    -- the touch: the palm's face (the drawn hand where the engine tells it, else where it is sent); the fingers count
    -- too, but less (Kees 2026-12-01: the palm is what lands a slap)
    local hand = (person.hand and person.hand()) or at
    local out = hand - sh
    local palm = out:length() > 0.01 and hand + out:normalized() * K.PALM_C or hand
    local c = shared.cb.touch(palm, K.HAND_R + math.max(0, K.HIT_SLOP or 0), person.id)
    -- (G569) the closest the palm came to anyone's skin this swing, for the miss line
    if not c and shared.cb.nearestBody then
      local n = shared.cb.nearestBody(palm, person.id)
      if n and (not sw.near or n.gap < sw.near.gap) then sw.near = n end
    end
    -- the drawn hand has come to rest where it stops on the skin (pushOut keeps the wrist SKIN_OFF off a face, so
    -- the palm's touch, 8 cm out along the arm, only reached when the arm pointed straight at it: the cloud's hits had
    -- the hand 5.7 cm off the head and landed on the sphere's edge; on the PC's proportions they whiffed, 3/5, 2026-12-02)
    local wristNow = person.bone and person.bone("hand_r")
    if not c and sw.skin and wristNow and (wristNow - sw.skin.at):length() < 0.03 then c = sw.skin.c end
    if not c and person.bone then
      -- (every fingertip: cloud slap test 2026-12-01, the middle one missed while the others were 4 cm into a head)
      for _, name in ipairs(TIPS) do
        local tip = person.bone(name)
        local fc = tip and shared.cb.touch(tip, 0.03, person.id)
        if fc then c = fc; c.fingers = true; break end
      end
    end
    -- pointed at a face, the fingers often get there first on the way in: that is kept, and the palm still has till
    -- the end of its wait at the face to land the full slap (with the turn that extends the reach, the cloud's taps
    -- became finger slaps at +29 ticks, 2026-12-02)
    -- (G244: a touch on the aimed part replaces one kept from a part passed on the way)
    local aim = sw.pointedAt
    local function keep(t)
      local old = sw.fingerC
      if not old or (aim and old.zone ~= aim.zone and t.zone == aim.zone and t.who == aim.who) then sw.fingerC = t end
    end
    if c and c.fingers and sw.pointed and sw.t < (sw.holdEnd or (sw.hitAt + 0.35)) then keep(c); c = nil end
    -- (G244) the palm on its way past another part of the body it is aimed at: kept, it goes on to the aimed part
    if c and not c.fingers and (K.AIMED_ZONE or 0) ~= 0 and aim and aim.zone and c.who == aim.who and c.zone ~= aim.zone
      and sw.t < (sw.holdEnd or (sw.hitAt + 0.35)) then
      if not sw.fingerC and khy.option and khy.option("proof") then
        print(string.format("slap: %s palm passed %s's %s on the way to the %s: goes on", person.id, tostring(c.who),
          tostring(c.zone), tostring(aim.zone)))
      end
      keep(c); c = nil
    end
    local wall = not c and sw.palmLanded and sw.wallHit or nil
    -- swept past, touched nothing (a hand on its way onto a wall gets a little longer to land)
    -- (a fingertip already on the wall: the palm gets its 0.15 s to land; PC 2026-12-01, a tap touched 0.03 s before
    -- this deadline and pulled back without a knock)
    local landing = sw.tipTouchAt and sw.t - sw.tipTouchAt < 0.22 -- (room past the 0.15 s the palm gets: at 0.16 that was one frame)
    -- (the drawn hand comes a few frames after the path: a body is checked to the follow-through's end; cloud slap
    -- test 2026-12-01, the miss was called 6-7 ticks before the palm got to the head)
    local missed = not c and not wall and not landing and sw.t >= sw.hitAt + (sw.wallHit and 0.25 or sw.follow * 0.9)
    if not c and sw.fingerC and (missed or sw.t >= (sw.holdEnd or (sw.hitAt + 0.35))) then c, missed = sw.fingerC, false end
    if c or wall or missed then
      sw.hit, sw.contact, sw.hitT = true, c, sw.t
      if missed and not c and not wall and sw.near and sw.near.gap < 1.0 then
        print(string.format("slap: %s miss: the palm came %.1f cm from %s's %s (touch %.1f cm + slop %.1f cm)%s", person.id,
          (sw.near.gap - K.HAND_R) * 100, tostring(sw.near.who), tostring(sw.near.zone), K.HAND_R * 100, (K.HIT_SLOP or 0) * 100,
          sw.pointed and ", aimed at a body" or ""))
      end
      if wall then sw.follow = math.max(sw.follow, sw.t - sw.hitAt + 0.22) end -- the hand stays on the wall a moment, seen
      if live then
        local ua, arm = armOf(person, sh)
        local hand = (person.bone and person.bone("hand_r")) or at
        slap(person, sw.cs, sw.dir, c, wall, math.min(1, (hand - ua):length() / arm))
      end
    end
  elseif not shared.cb.touch and sw.t >= sw.hitAt and not sw.hit then -- no hurt boxes (hurtboxes.lua missing): the old timed hit
    sw.hit = true
    if live then slap(person, sw.cs, sw.dir, nil, nil, sw.hitR / K.ARM) end
  end
  if shared.cb.pushOut then
    -- the hand stops on the skin: never into anyone's head or body
    local others = {}
    shared.cb.each(function(o) if o.id ~= person.id then others[#others + 1] = o.id end end)
    if shared.cb.rival and shared.cb.rival() then others[#others + 1] = "rival" end
    local pushed = shared.cb.pushOut(at, K.SKIN_OFF, others)
    -- (G244 r4, BUILD ce6bb5c11 trace: the palm landed on the face at +683 ms, then the follow-through carried the hand
    -- across it and the fingers went 26 mm in at +750 ms; pushOut only keeps the wrist 7 cm off, the fingertips reach 21 cm
    -- past it) after a slap lands on someone, the wrist keeps FOLLOW_CLEAR_M more off that one, eased in over 0.1 s
    local struck = sw.hit and sw.contact and sw.contact.who
    if struck and (K.FOLLOW_CLEAR_M or 0) > 0 then
      local k = math.min(1, (sw.t - (sw.hitT or sw.t)) / 0.1)
      local before = pushed
      pushed = shared.cb.pushOut(pushed, K.SKIN_OFF + K.FOLLOW_CLEAR_M * k, { struck })
      -- (G244 r6, BUILD 322e12fe7 trace: "aim moved 0.000 m" every frame, the aim was already clear, but the DRAWN hand
      -- ran up to 0.29 m from the aim and its fingers went 28 mm into the head at +733 ms) the drawn fingertips are kept
      -- off the struck one too: where they would be pushed out, the aim moves by that much more
      local wrist = person.bone and person.bone("hand_r")
      local elbow = wrist and person.bone("lowerarm_r")
      if wrist then
        local tip = wrist
        if elbow and (wrist - elbow):length() > 1e-3 then tip = wrist + (wrist - elbow):normalized() * K.FINGER_M end
        local out = shared.cb.pushOut(tip, K.SKIN_OFF * 0.5, { struck })
        pushed = pushed + (out - tip)
      end
      -- (G244 r5, coordinator 13 Dec: r3 and r4 left the trace byte-identical) a line a frame in the slap test's trace
      -- run, so the run shows whether this is reached and how far it moves the hand's aim
      if TRACE_CLEAR then
        local drawnNow = person.bone and person.bone("hand_r")
        -- and how far the struck head has moved since the hit (its hit reaction can bring the head onto the hand)
        local head
        for _, box in ipairs(shared.cb.hurtboxes and shared.cb.hurtboxes(struck) or {}) do
          if box.zone == "head" then head = (box.a + box.b) * 0.5 end
        end
        sw.headAtHit = sw.headAtHit or head
        print(string.format("SLAPCLEAR FOLLOW_CLEAR active: t %.3f (hit at %.3f), struck %s %s, k %.2f, aim moved %.3f m, drawn hand %.3f m from the aim, head moved %.3f m since the hit",
          sw.t, sw.hitT or -1, tostring(struck), tostring(sw.contact.zone), k, (pushed - before):length(),
          drawnNow and (drawnNow - pushed):length() or -1, (head and sw.headAtHit) and (head - sw.headAtHit):length() or -1))
      end
    elseif TRACE_CLEAR and sw.hit and not sw.clearSaid then
      sw.clearSaid = true
      print(string.format("SLAPCLEAR FOLLOW_CLEAR not active: hit %s, contact %s, FOLLOW_CLEAR_M %s", tostring(sw.hit),
        sw.contact and (tostring(sw.contact.who) .. " " .. tostring(sw.contact.zone)) or "none", tostring(K.FOLLOW_CLEAR_M)))
    end
    -- the hand stopped on someone's skin: whose, and where it stops (the touch below counts the drawn hand there)
    sw.skin = nil
    if (pushed - at):length() > 0.005 and shared.cb.touch then
      local c = shared.cb.touch(at, K.SKIN_OFF, person.id)
      if c then sw.skin = { c = c, at = pushed } end
    end
    at = pushed
  end
  if not palmTo then
    -- the palm to the target while winding, turning to lead the hand (the way it travels) early in the sweep
    local u = sw.t < sw.pull and 0 or math.min(1, (sw.t - sw.pull) / math.max(0.02, sw.sweep * 0.35))
    palmTo = (f * (1 - u) + palmWay(f, r, deg) * u):normalized()
  end
  -- the chest: turned back with the wind-up, round into the hit as the hand sweeps, on into the follow-through
  local body
  if K.BODY_SHAPE == 1 then
    local ws = windShare(sw.k)
    local wt, wl = K.WIND_TWIST * ws, K.WIND_LEAN * ws
    local tw, ln
    if sw.t < sw.pull then
      local u = sw.fromRest and math.min(1, sw.t / math.max(0.01, sw.pull)) or 1
      tw, ln = wt * u, wl * u
    elseif sw.t < sw.hitAt then
      local u = ease((sw.t - sw.pull) / math.max(0.01, sw.sweep), false)
      tw, ln = wt + (K.HIT_TWIST - wt) * u, wl + (K.HIT_LEAN - wl) * u
    else
      local u = ease((sw.t - sw.hitAt) / math.max(0.01, sw.follow), true)
      tw, ln = K.HIT_TWIST + (K.FOLLOW_TWIST - K.HIT_TWIST) * u, K.HIT_LEAN + (K.FOLLOW_LEAN - K.HIT_LEAN) * u
    end
    body = { twist = tw, lean = ln, ease = K.SWING_EASE_S }
  end
  handTo(person, at, 0.05, 1, palmTo, (K.SPEAR_HAND ~= 1 or sw.wallHit) and Vec(0, 1, 0) or nil, body) -- (a wall slap: fingers up on it)
  if DEBUG_SLAP then
    local ua = person.bone and person.bone("upperarm_r")
    print(string.format("SLAPDBG t%.3f hitAt %.3f at->point %.3f drawn->at %s at-sh %.3f at-ua %s drawn-ua %s sh-ua %s", sw.t, sw.hitAt,
      sw.pointed and (at - sw.pointed):length() or -1, drawn and string.format("%.3f", (drawn - at):length()) or "-", (at - sh):length(),
      ua and string.format("%.3f", (at - ua):length()) or "-", (ua and drawn) and string.format("%.3f", (drawn - ua):length()) or "-",
      ua and string.format("%.3f", (sh - ua):length()) or "-"))
  end
  if sw.t >= sw.hitAt + sw.follow and sw.hit then
    st.swing = nil
    -- the open-hand clip off: the reach lets go to the idle hand, not to the clip's (its fingers straight ahead went
    -- 12 cm into a wall 0.50 m off while the arm came down, cloud wall test 2026-12-02)
    if person.endStrike then person.endStrike() end
    st.stillUntil = 0.45 -- s: the arm eases back down, then the head may look about again
  end
end

local headReset = true -- saved mid-slap: the head was held still by the old copy of this file; free it once
hook.Add("Think", "cb.slap.swing", function(dt)
  dt = dt or khy.dt()
  if headReset then
    headReset = false
    shared.cb.each(function(person) if person.headStill then person.headStill(false) end end)
  end
  shared.cb.each(function(person)
    local st = state[person.id]
    if not st then return end
    if st.swing then
      if shared.cb.isDown and shared.cb.isDown(person.id) then st.swing = nil; st.stillUntil = 0 else swingStep(person, st, dt) end
    elseif st.still and not st.charging then
      st.stillUntil = (st.stillUntil or 0) - dt
      if st.stillUntil <= 0 then st.still = nil; st.wound = nil; person.headStill(false) end
    end
  end)
end)

-- For proofs: how far a swing is (seconds since letting go, the hit's time, the end's), or nil.
shared.cb.slapSwing = function(pid)
  local sw = state[pid] and state[pid].swing
  if sw then return sw.t, sw.hitAt, sw.hitAt + sw.follow, sw.pointed, sw.wallHit end
end

-- For filmed proofs and tests (zz_proof.lua, zz_slap_test.lua, zz_wall_test.lua): F held `held_s` from now, then let
-- go, as a player does: the wind-up shows and the slap starts from it. (Until 2026-12-01 this let go at once, so
-- the hand started from the hip and the sweep trailed its path by up to 0.9 m: cloud slap test. Now = holdSlapAs.)
shared.cb.slapAs = function(pid, held_s)
  shared.cb.holdSlapAs(pid, held_s)
end
-- For proofs (G569 slaprange): the way a slap from `pid` would go now (the crosshair's flat look), and what the
-- crosshair ray is on within reach ({who, zone, pos}, or nil: on no body, so the arm takes the blind arc).
shared.cb.slapAim = function(pid)
  local person = shared.cb.people[pid]
  if not person then return nil end
  local dir = aimDir(person)
  local sh = frame(person, flatDir(dir) or Vec(0, 0, 1))
  local hit = crosshairBody(person, sh)
  local c = hit and shared.cb.touch and shared.cb.touch(hit.pos, 0.01, person.id)
  return dir, hit and { who = c and c.who, zone = c and c.zone, pos = hit.pos } or nil
end
-- For proofs: the wind-up pose as if F had been held `held_s` (it holds a quarter second).
shared.cb.windUpAs = function(pid, held_s)
  local person = shared.cb.people[pid]
  state[pid] = state[pid] or { charging = false, start = 0, ready = 0 }
  if person then state[pid].nextReach = 0; windUp(person, state[pid], math.min(1, held_s / MAX_S)) end
end
-- For proof pictures (zz_proof.lua windup): the wind-up held as at `held_s`; nil lets it go. Returns the charge state.
shared.cb.slapPose = function(pid, held_s)
  local person = shared.cb.people[pid]
  if not person then return end
  local st = state[pid] or { charging = false, start = 0, ready = 0 }
  state[pid] = st
  if not held_s then st.wound, st.stillUntil = nil, 0; return end
  charge.cancel("pose:" .. pid)
  local cs = charge.update("pose:" .. pid, held_s, true, CH)
  windUp(person, st, cs.charge)
  return cs
end

-- For proofs: F held down for `seconds` from now, as if pressed (the wind-up and the ring show; it slaps on letting go)
shared.cb.holdSlapAs = function(pid, seconds)
  state[pid] = state[pid] or { charging = false, start = 0, ready = 0 }
  local st = state[pid]
  st.charging, st.start, st.heldUntil = true, khy.time(), khy.time() + seconds
  charge.cancel(key(pid))
end

shared.cb.slapCharge = function(pid)
  local cs = charge.state(key(pid))
  return cs and cs.charging and cs.charge or 0
end
-- Seconds F has been held, or nil when not charging (slap_ring.lua: held past the sweet spot)
shared.cb.slapHeld = function(pid)
  local st = state[pid]
  if not (st and st.charging) then return nil end
  local held = khy.time() - st.start
  return held >= shared.cb.tapS() and held or nil -- a tap shows no ring (Kees 2026-12-09)
end
shared.cb.slapOver = function() return MAX_S + OVER end

hook.Add("Think", "cb.slap", function(dt)
  dt = math.min(dt or khy.dt(), 0.1)
  if shared.cb.over then return end
  shared.cb.each(function(person)
    if shared.cb.inVehicle and shared.cb.inVehicle(person.id) then return end -- driving: RT is the throttle (vehicles.lua)
    local st = state[person.id] or { charging = false, start = 0, ready = 0 }
    state[person.id] = st
    -- how fast you run (the rocket slap's need), from where you were a frame ago, flat
    local here = person.pos()
    if st.lastPos and dt > 1e-4 then
      local v = Vec(here.x - st.lastPos.x, 0, here.z - st.lastPos.z):length() / dt
      st.speed = (st.speed or v) * 0.7 + v * 0.3
    end
    st.lastPos = here
    if st.rocket and khy.time() >= st.rocket.till then
      -- the dash is over: the slap, harder, a knock-out (the swing as any charged slap, its push raised)
      local rk = st.rocket
      st.rocket = nil
      local cs = setmetatable({ force = rk.cs.force * (ROCKET.push or 1.8), sweet = true, plain = true }, { __index = rk.cs })
      release(person, cs)
    end
    if st.slideSlap then
      -- the slide slap: the slide is over (Slide_Exit plays) or it became a jump (an air slap then, as before)
      local now = person.slide and slideOf(person) or nil
      local ss = st.slideSlap
      if now ~= "slide" then
        st.slideSlap = nil
        local exit = now == nil
        local cs = setmetatable({ plain = true, slideExit = exit, small = exit and (SLIDE_SLAP.size or 0.55) or nil }, { __index = ss.cs })
        release(person, cs)
      elseif khy.time() - ss.since > (SLIDE_SLAP.max_wait_s or 2.5) then
        st.slideSlap = nil
        release(person, setmetatable({ plain = true }, { __index = ss.cs }))
      end
    end
    if st.dunk then
      if not airborne(person) then
        local dk = st.dunk
        st.dunk = nil
        dunkLands(person, dk.cs)
      elseif khy.time() - st.dunk.since > (DUNK.max_wait_s or 3) then
        st.dunk = nil -- (fell for ever: off a cliff, into a vehicle)
      end
    end
    local b = st.bounce
    if b then -- off a wall: one shove straight back along the wall's normal (the walk keeps the body facing it)
      st.bounce = nil
      local speed = b.dist * 9 -- the shove fades at 9/s (Locomotion::kPushDecay): it travels about dist
      if not (person.push and person.push(b.dir * speed)) then
        local here = person.pos() -- (an older engine with no push: a small step back)
        if not physics.raycast(here + Vec(0, 0.9, 0), b.dir, b.dist + 0.35) then person.teleport(here + b.dir * b.dist) end
      end
    end
    if st.missUntil then
      if khy.time() >= st.missUntil then
        st.missUntil = nil
        person.speed(1)
        if person.id == "p1" and player.steer then player.steer(nil) end
      elseif person.id == "p1" and player.steer and khy.time() < st.missUntil - 0.25 then
        -- the stumble (player 1; player 2 is only slowed). upTo: a stumble goes under a metre, so only that much must be
        -- free (BUILD 4e75014fb G566: a miss with a wall 2 m off the stumble's way was 3 spawn-guard errors, run exit 3)
        player.steer(st.stumble, { slow = true, upTo = 1.0 })
      end
    end
    if (shared.cb.isDown and shared.cb.isDown(person.id)) or (shared.cb.inShop and shared.cb.inShop(person.id))
       or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) then -- knocked out, or the shop has the buttons: the charge is lost
      if st.charging then charge.cancel(key(person.id)); st.charging = false end
      return
    end
    -- the slapping hand must be empty: with a gun (or any item) out, F does nothing. Put it
    -- away first (G, or pad LB / RB to the fist: on the hip or back, holster.lua), then slap.
    local inHand = shared.cb.held and shared.cb.held(person.id)
    local armed = inHand ~= nil and not inHand.stowed
    if person.pressed("cb_slap") and armed then
      -- (keys only: F is its own key there; on a pad RT is the item's own use, and LB/RB pick the fist)
      local keys = person.n == 1 and input.style and input.style() == "keyboard"
      if keys and shared.cb.feed and khy.time() >= (st.toldAt or 0) + 2 then
        st.toldAt = khy.time()
        shared.cb.feed("Put your item away (G) to slap")
      end
    elseif person.pressed("cb_slap") and khy.time() >= st.ready and not shared.cb.carriedBy(person.id) then
      st.charging, st.start = true, khy.time()
      charge.cancel(key(person.id))
    end
    if st.charging and armed then st.charging = false; charge.cancel(key(person.id)) end -- took an item out while winding up
    if st.autoStowed and not st.charging and not st.swing then
      st.autoStowed = nil
      if not shared.cb.carriedBy(person.id) then shared.cb.stow(person.id, false) end
    end
    if st.charging and shared.cb.carriedBy(person.id) then st.charging = false; charge.cancel(key(person.id)) end -- picked up a crate meanwhile
    if st.charging then
      local cs = charge.update(key(person.id), dt, person.held("cb_slap") or khy.time() < (st.heldUntil or 0), CH)
      if cs.released then
        st.charging = false
        release(person, cs)
      elseif khy.time() - st.start >= math.max(shared.cb.tapS(), K.TAP_HOLD_S) then
        windUp(person, st, cs.charge) -- (a tap goes straight to the slap: no wind-up shown, Kees 2026-12-09)
      end
    end
  end)
end)

-- Hits on players (another player's or the rival's slap, any blast): you drop
-- your crate, the camera shakes and the crate flies; a slap also staggers the
-- body (knockout.lua, shared.cb.stagger). Spawn protection keeps you safe.
-- A slap beats a gun: who is slapped can't fire for a moment (items.lua asks).
local gunBlocked = {}
shared.cb.gunBlocked = function(pid) return (gunBlocked[pid] or 0) > khy.time() end
-- amount: health taken (design/05: a slap 2 to 8, double in the air; a
-- blast its item's "person"). why: said in the log and to the HUD, which
-- flashes the red edge (hud.lua, on hook CbHurt).
local function hurt(person, from, push, amount, why, who)
  if shared.cb.protectedFor and shared.cb.protectedFor(person.id) > 0 then return end
  if shared.cb.upGuard and shared.cb.upGuard(person.id) > 0 then return end -- just got up (G567)
  -- the hit shows and sounds (hit_feedback.lua: sound, puff, flinch, the hitter's marker, the damage direction)
  if shared.cb.hitFeedback then shared.cb.hitFeedback(person.id, person.pos() + Vec(0, 1.2, 0), from, who, math.min(1, (push or 3) / 10), why == "a headshot") end
  gunBlocked[person.id] = khy.time() + (S.gun_block_s or 0.6)
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, 1)
  shared.cb.dropCarried(person.id, dir * push * 0.6 + Vec(0, 2, 0))
  if camera.shake and not shared.cb.impact then camera.shake(math.min(1, push / 12), 0.35) end -- (the hit's own impact shakes)
  if amount and amount > 0 and shared.cb.hurt then shared.cb.hurt(person.id, math.floor(amount + 0.5), why, from, who) end
end
-- The team of whoever did it ("rival" is blue): shots never hurt your own
-- team. Explosives hurt and throw everyone in reach, you and your own team
-- too (Kees 2026-11-25 15:32: "explosions and collateral damage are for
-- everyone, not just enemies"; D48).
local function teamOf(who)
  -- from another PC (online.lua): "net<id>" and the name there; their own players are the host's red or a friend's blue
  local net, there = (type(who) == "string" and who or ""):match("^net(%d+)(.*)$")
  if net and there:match("^p?%d*$") then return net == "0" and "red" or "blue" end
  if net then who = there end
  if who == "rival" then return (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue") end
  -- an ally (ally_<team>) or an extra CPU enemy (cpu_<team>_<n>, ally.lua)
  local t = type(who) == "string" and (who:match("^ally_(%a+)$") or who:match("^cpu_(%a+)_%d+$"))
  if t then return t end
  local p = shared.cb.people and shared.cb.people[who]
  return p and p.team
end
-- The counter (G573, Kees 10 Dec 22:25: "with the counter light slap you should be able to disable the charge to slap"):
-- COUNTER.SLAPS quick slaps (a charge under COUNTER.MAX_CHARGE) within COUNTER.WINDOW_S on someone winding up a slap
-- cancel their charge; they must start it again.
local REACT = tune.table("slapReact", { HEAD_PUSH = 4.0, BODY_SHARE = 0.6 }, "Slap: hit reactions") -- m/s back on the face; share of the push on the body
local COUNTER = tune.table("slapCounter", { SLAPS = 2, WINDOW_S = 1.5, MAX_CHARGE = 0.35 }, "Slap: counter")
local counters = {} -- pid -> {times}
local function counterSlap(pid, how)
  local st = state[pid]
  if not (st and st.charging) or (how and (how.charge or 0) > COUNTER.MAX_CHARGE) then return end
  local now = khy.time()
  local list = counters[pid] or {}
  counters[pid] = list
  list[#list + 1] = now
  while #list > 0 and now - list[1] > COUNTER.WINDOW_S do table.remove(list, 1) end
  if #list >= COUNTER.SLAPS then
    counters[pid] = nil
    st.charging = false
    charge.cancel(key(pid))
    print(string.format("slap: %s's charge broken by %d quick slaps", pid, COUNTER.SLAPS))
  end
end
hook.Add("CbSlap", "cb.slap.people", function(from, dir, push, damage, reach, who, how)
  shared.cb.each(function(person)
    if person.id == who then return end
    local off = person.pos() + Vec(0, 1.1, 0) - from
    local flat = Vec(off.x, 0, off.z)
    local struck
    if how and how.hits then struck = how.hits[person.id] -- the hand touched them (hurtboxes.lua)
    else struck = flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 end
    if struck then
      hurt(person, from, push, damage, "a slap", who)
      -- down only by the rules (G567: on the face, charged or the 5th quick one; knockout.lua slapVerdict), else the body
      -- takes it as a stagger, its own steps catching it (CB 2026-11-26)
      counterSlap(person.id, how)
      local out = shared.cb.slapVerdict and shared.cb.slapVerdict(person.id, how)
      if out and shared.cb.knockOut then shared.cb.knockOut(person.id, from, push, out)
      else
        -- the reaction (G574, Kees 10 Dec 22:24): on the face it knocks you back a step or two, on the body a small stagger
        local head = how and how.zone == "head"
        if head and person.push then
          local away = person.pos() - from
          away = Vec(away.x, 0, away.z)
          if away:length() > 0.01 then person.push(away:normalized() * REACT.HEAD_PUSH * math.min(1, (push or 4) / 6)) end
        end
        if shared.cb.stagger then shared.cb.stagger(person.id, from, (push or 4) * (head and 1 or REACT.BODY_SHARE), head and "a slap in the face" or "a slap") end
      end
    end
  end)
end)
-- A shot (items.lua, pistol): a person whose body (shins to head) is within 0.4 m of the
-- shot's line, between where it started and where it hit, takes the item's
-- "person" damage (design/05: pistol 12) and a small push; never the shooter,
-- never through spawn protection (hurt()). Friendly fire (data/match.json
-- friendly_fire, on by default, D49; KHY_OPTION_FRIENDLY_FIRE=0 turns it
-- off for a run): with it off, the shooter's own team is spared too.
-- Headshots (Kees 9 Dec 20:20): the head capsule takes DAMAGE_X the gun's damage, and the head snaps back (Hit_Head).
local HS = tune.table("headshot", { DAMAGE_X = 2, CLIP = 1, RATE = 1.3 }, "Headshots")
local matchData = shared.cb.file("match") or {}
local friendlyFire = matchData.friendly_fire ~= false
if khy.option and khy.option("friendly_fire") then friendlyFire = khy.option("friendly_fire") ~= "0" end
print("slap: friendly fire for shots " .. (friendlyFire and "on" or "off") .. " (data/match.json friendly_fire)")
hook.Add("CbShot", "cb.slap.people", function(at, dir, damage, who, from, knock)
  if not from or not damage or damage <= 0 then return end
  local theirs = teamOf(who)
  local len = (at - from):length()
  shared.cb.each(function(person)
    if person.id == who or (not friendlyFire and person.team == theirs) then return end
    -- The body's skin capsules (hurtboxes.lua) against the shot's line (Kees 9 Dec 20:20: exact, headshots
    -- double); without capsules (a ragdoll), the old points from the shins to the head, each 0.4 m round.
    local hitBody, zone = false, nil
    local boxHit = shared.cb.shotHit and shared.cb.shotHit(person.id, from, dir, len + 0.3)
    if boxHit then hitBody, zone = true, boxHit.zone
    elseif not (shared.cb.hurtboxes and shared.cb.hurtboxes(person.id)) then
      local feet = person.pos()
      for y = 0.3, 1.81, 0.3 do
        local c = feet + Vec(0, y, 0)
        local t = (c - from):dot(dir)
        if t >= 0 and t <= len + 0.3 and (c - (from + dir * t)):length() < 0.4 then hitBody = true end
      end
    end
    if hitBody then
      local head = zone == "head"
      if head then damage = damage * HS.DAMAGE_X end
      print(string.format("slap: %s shot by %s (%d)%s", person.id, tostring(who), damage, head and " HEADSHOT" or ""))
      -- each gun's knock (items.json): a shotgun's pellets stagger the body, a handgun only jolts it
      hurt(person, from, knock or 1.5, damage, head and "a headshot" or "a shot", who)
      if head and person.strike and HS.CLIP ~= 0 then person.strike({ "Hit_Head", "Hit_Chest" }, { rate = HS.RATE }) end
      if (knock or 0) >= 4 and shared.cb.stagger then shared.cb.stagger(person.id, from, knock, "a shot", true) end -- (never down: G567)
    end
  end)
end)
hook.Add("CbBlast", "cb.slap.people", function(at, radius, push, damage, who, spare)
  shared.cb.each(function(person)
    if spare and person.id == spare then return end -- a hammer blow never hurts the one swinging it
    local d = (person.pos() + Vec(0, 1, 0) - at):length()
    local amount = (damage or 0) * (1 - 0.5 * d / radius) -- everyone, the blaster too (D48)
    if d < radius then
      local strength = push * (1 - d / radius)
      hurt(person, at, strength, amount, "a blast", who)
      -- TASKS 1.29: a strong blast close by throws the body as a ragdoll (the engine's powered ragdoll,
      -- knockout.lua), everyone in reach: the blaster and their team too (D48)
      if strength >= (S.blast_launch_push or 2) and shared.cb.knockOut then
        shared.cb.knockOut(person.id, at, strength * 1.6, "a blast", math.min(6, strength * 0.8))
      end
    end
  end)
end)
