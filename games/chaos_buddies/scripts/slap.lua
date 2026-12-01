-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- slap.lua: the slap (docs/SPEC.md section 3 row 10, design/05 "Slaps and ragdolls"),
-- for every player (scripts/_people.lua).
-- Tap F (pad X) for a shove, hold for a harder slap and let go: the engine's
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
-- hook "CbSlap" gets a 7th argument {sweet, air, slide} so the others can react
-- (slide: "slide" or "slidejump").

local function slideOf(person) return person.slide and person.slide() or nil end

local items = assert(cb.data("items"))
local S = items.slap
shared.cb = shared.cb or {}

input.define("cb_slap", "Slap (hold to charge)", "F", "x")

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

-- contact: what the hand touched ({who, zone, at}, hurtboxes.lua), or nil for a miss.
-- Without hurt boxes (hurtboxes.lua missing) the old cone decides, as before.
-- cs: the charge's release (charge.update's state)
local function slap(person, cs, aimed, contact, wall)
  local k, sweet = cs.charge, cs.sweet
  local push = S.push_max * cs.force
  -- damage grows with the charge; the engine's damage share over its force share is the sweet-spot bonus
  local damage = (S.person[1] + (S.person[2] - S.person[1]) * k) * (cs.force > 0 and cs.damage / cs.force or 1)
  local from = person.pos() + Vec(0, 1.1, 0)
  local dir = aimed or aimDir(person)
  local slide = slideOf(person)
  local air = airborne(person) or slide == "slidejump"
  if air then damage = damage * 2 end
  local reach = S.reach_m * cs.radius -- a harder slap reaches further
  if slide then
    -- the push follows the slide (the way the body travels), and the slide carries the hand further
    dir = person.facing()
    reach = reach + (S.slide_reach_m or 0.6)
    push = push * (slide == "slide" and (S.slide_push or 1.5) or (S.slidejump_push or 2.0))
  end
  local hitSomeone
  if shared.cb.touch then
    hitSomeone = contact and contact.at or crateThere(from, dir, reach)
  else
    hitSomeone = anyoneThere(person, from, dir, reach)
  end
  print(string.format("slap: %s, charge %.2f (push %.1f, reach %.2f, damage %.1f)%s%s%s%s", person.id, k, push, reach, damage, sweet and ", sweet spot" or "", air and ", in the air" or "",
    slide == "slide" and ", a slide slap" or slide == "slidejump" and ", a slide-jump slap" or "", hitSomeone and "" or ", a miss"))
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
    if c.state == "rest" and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 then
      shared.cb.push(c, (dir + Vec(0, 0.45, 0)):normalized() * push)
    end
  end
  -- hits: who the hand touched (only them are hurt; nil = the listeners' old cone); at: where
  hook.Run("CbSlap", from, dir, push, damage, reach, person.id, { sweet = sweet, air = air, slide = slide,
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
    if audio and audio.impact then audio.impact(hard.pos, "Stone", 0.3 + 0.5 * k) end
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
local ARC = {                     -- { tap, full }
  windDeg   = { 65, 125 },        -- wind-up: degrees round from straight ahead to the right (90 = out to the side)
  windR     = { 0.45, 0.62 },     -- m from the shoulder (elbow a little bent for a tap, arm long for a full one)
  windUp    = { -0.03, -0.06 },   -- m above the shoulder (a little below: at shoulder height, not by the ear)
  hitR      = 0.62,               -- at the face: the arm long
  followDeg = { 30, 50 },         -- follow-through: degrees on past the face, out to the left
  followR   = { 0.52, 0.56 },     -- the arm stays long (bent in, the forearm stood up by the chest)
  followUp  = { -0.08, -0.2 },    -- and drops as it slows
  pull      = { 0.07, 0.04 },     -- s: from where the hand is to the wind-up (a tap barely wound up)
  sweep     = { 0.09, 0.17 },     -- s: wind-up to the face (the hit)
  follow    = { 0.10, 0.22 },     -- s: the face to the end
}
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
-- weight: how much the reach shows over the swing clip (player.reach); nil leaves the engine's default
-- (the clip mostly wins), 1 makes the arm go where it is sent (a wall the palm must really touch).
-- palm: the way the palm faces (a wall slap: into the wall, fingers up, player.reach's hand turn)
local function handTo(person, at, hold, weight, palm)
  if not person.reach then return end
  if palm then
    person.reach(at, { hand = "right", hold = hold or 0.05, weight = weight, palm = palm, fingers = Vec(0, 1, 0) })
  else
    person.reach(at, { hand = "right", hold = hold or 0.05, weight = weight })
  end
end
-- A wall slap (PC checks 2026-12-01): the drawn arm, reaching straight ahead over the swing clip, gets the
-- wrist only ~0.40 m in front of the body, so the body steps in until the wall is WALL_STAND from its middle
-- (the palm then lands on it); a wall farther than WALL_SEEN is out of the slap's way.
local WALL_STAND, WALL_SEEN = 0.38, 1.05 -- (0.42 stopped 0.45 off: the fingertips 4-5 cm short at full stretch, cloud wall test)
-- m off the wall the wrist is sent: player.reach places the hand bone there with the palm turned flat to the wall
-- (palm = into it, fingers up), so it is a palm's thickness, as player.reach says (PC wall test 2026-12-01: sent 0.19 m
-- off, as if the fingers pointed into the wall, the flat fingers stayed 13-19 cm short)
local PALM_OFF = 0.03
local DEBUG_WALL = khy.option and khy.option("wall_test") == "trace"
local TIP_REST, HAND_EASE = 0.02, 10 -- m off the wall the fingertip joint rests; how fast (1/s) the hand eases onto it

-- The face the slap goes for: the nearest person or rival in front, else nil.
local function faceInFront(person, dir, reach)
  local best, bestD, bestWho
  local function check(feet, who)
    local off = feet - person.pos()
    local flat = Vec(off.x, 0, off.z)
    local d = flat:length()
    if d < reach + 0.6 and d > 0.05 and flat:normalized():dot(dir) > 0.3 and (not bestD or d < bestD) then
      best, bestD, bestWho = feet + Vec(0, 1.58, 0), d, who
    end
  end
  shared.cb.each(function(other) if other.id ~= person.id then check(other.pos(), other.id) end end)
  local rv = shared.cb.rival and shared.cb.rival()
  if rv then check(rv.pos, "rival") end
  return best, bestWho
end

-- The body and the arm move together (2026-11-28, "the body should move with the arm"):
-- the arc is always placed round the body's own shoulder, as the body faces NOW. Letting go
-- turns the body to the aim (the engine's turn, TURN_DPS) and the hand only sweeps once the
-- body faces there, so a slap behind you is slower by the turn and the arm never swings
-- through your own body.
local TURN_DPS = 720  -- deg/s: the engine's turn to `face` (measured 2026-11-28: 180 deg in 0.25 s)
local ARM = 0.66      -- m: shoulder to wrist, the arm straight
local HAND_R = 0.05   -- m: the palm, for the touch (hurtboxes.lua)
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

-- Player 1 steps in when the face is past the arm's reach (player 2 has no steer in the engine).
local function lunge(person, on, dir)
  if person.id ~= "p1" or not player.steer then return end
  if on then player.steer(dir, { fast = true }) else player.steer(nil) end
end

-- The face the slap goes for: the nearest body in front, its head's middle (hurt boxes) or
-- 1.58 m above its feet; and who it is.
local function targetFace(person, dir, reach)
  local face, who = faceInFront(person, dir, reach)
  if who and shared.cb.hurtboxes then
    for _, box in ipairs(shared.cb.hurtboxes(who) or {}) do
      if box.zone == "head" then return (box.a + box.b) * 0.5, who end
    end
  end
  return face, who
end

-- While F is held: the hand goes out to the side and back at shoulder height, wider the longer.
-- It winds up round the body as it stands (the turn to the aim comes on letting go).
local function windUp(person, st, k)
  if not st.still then st.still = true; person.headStill(true) end
  if not st.wound then
    -- the right arm only takes the cast's open hand (the path below places it)
    person.strike(OPEN_HAND, { rate = 1, mask = { "clavicle_r" } })
  end
  local sh, f, r = bodyFrame(person)
  handTo(person, arcPoint(sh, f, r, mix(ARC.windDeg, k), mix(ARC.windR, k), mix(ARC.windUp, k)), 0.25)
  st.wound = k
end

-- Letting go: the swing plays at once (a big open-hand sweep for a charged slap, a quick
-- cross for a tap) and the hit lands when the hand gets there, `hitAt` seconds later,
-- so you see the hand travel before the other one reacts.
local function release(person, cs)
  local st = state[person.id]
  local k = cs.charge
  local dir = aimDir(person)
  if not st.still then st.still = true; person.headStill(true) end
  local wound = st.wound ~= nil
  -- someone in front of the aim: the body turns to their face, not only the camera's way
  local face, who = targetFace(person, dir, S.reach_m * cs.radius)
  if face and not slideOf(person) then dir = flatDir(face - person.pos()) or dir end
  local turn = turnDeg(person.facing(), dir)
  local sw = {
    t = 0, k = k, dir = dir, cs = cs, hit = false, turn = turn, target = who, waited = 0,
    windDeg = mix(ARC.windDeg, k), windR = mix(ARC.windR, k), windUp = mix(ARC.windUp, k),
    pull = wound and mix(ARC.pull, k) or ARC.pull[1] + 0.05, -- not wound up at all: a little longer to get there
    sweep = mix(ARC.sweep, k), follow = mix(ARC.follow, k),
  }
  -- the turn first: the hand keeps its wind-up beside the turning body until it faces the aim
  sw.pull = math.max(sw.pull, turn / TURN_DPS + 0.03)
  sw.hitAt = sw.pull + sw.sweep
  st.swing, st.wound, st.raised = sw, nil, nil
  -- only the right arm takes the clip (the cast's open palm); the path places the hand
  person.strike(OPEN_HAND, { rate = 1, hitAt = sw.hitAt, mask = { "clavicle_r" }, face = dir })
  -- out of arm's reach: step in from the start, while turning
  if face then
    local off = face - person.pos()
    if Vec(off.x, 0, off.z):length() > ARM + 0.15 then sw.lunging = true; lunge(person, true, dir) end
  end
  whoosh(person.pos() + Vec(0, 1.4, 0), k)
  st.ready = khy.time() + sw.hitAt + S.recover_s
end

-- Where the sweep goes, worked out when it starts (the body faces the aim by then):
-- the arc passes through the target's head, so the palm meets the cheek on its way.
-- Called every frame of the sweep: the target moves and the body steps, so the arc is
-- aimed again at the face each frame. Returns how far the face is past the arm (m).
local function aimSweep(person, sw)
  local sh, f, r = bodyFrame(person)
  local face = sw.target and select(1, targetFace(person, sw.dir, S.reach_m + 0.6)) or nil
  if not sw.aimed then
    sw.hitDeg, sw.hitUp, sw.hitR = -15, 0.18, ARC.hitR
    sw.followR, sw.followUp = mix(ARC.followR, sw.k), mix(ARC.followUp, sw.k)
  end
  local past = 0
  if face then
    local off = face - sh
    local d = Vec(off.x, 0, off.z):length()
    sw.hitDeg = math.max(-32, math.min(5, math.deg(math.atan(off:dot(r), off:dot(f)))))
    sw.hitUp = math.max(-0.08, math.min(0.24, off.y))
    sw.hitR = math.max(0.3, math.min(ARM, d))
    past = d - ARM
  else
    -- no face in front but a wall ahead: the body steps in (player 1) and the palm goes flat onto it
    local base = person.pos()
    local from = Vec(base.x, sh.y + 0.18, base.z)
    local hit = physics.raycast(from, f, WALL_SEEN)
    if hit and hit.normal and not (shared.cb.cratesNear and #shared.cb.cratesNear(hit.pos, 0.5) > 0) then
      -- the wrist a palm's thickness off: the palm is turned flat to the wall, fingers up (handTo)
      local wrist = hit.pos + hit.normal * PALM_OFF
      local off = wrist - sh
      sw.hitDeg = math.max(-32, math.min(5, math.deg(math.atan(off:dot(r), off:dot(f)))))
      sw.hitUp = math.max(-0.08, math.min(0.24, off.y))
      sw.hitR = math.max(0.25, math.min(ARM, Vec(off.x, 0, off.z):length()))
      local dWall = Vec(hit.pos.x - base.x, 0, hit.pos.z - base.z):length()
      past = dWall - WALL_STAND
      -- a walk, not the face lunge's sprint: the sprint runs on ~0.2 m after it is let go (into the wall)
      if past > 0.03 and not sw.lunging and not sw.hit then
        sw.lunging = true
        if person.id == "p1" and player.steer then player.steer(f) end
      end
      -- swingStep eases the steer off over the last 0.35 m (it ran on ~0.2 m when let go at full walk)
      if past <= 0.03 and sw.lunging then sw.lunging = false; lunge(person, false) end
      if not sw.wallAim then
        print(string.format("slap: %s goes for a wall %.2f m ahead%s", person.id, dWall, past > 0.03 and string.format(", stepping in %.2f m", past) or ""))
      end
      sw.wallAim, sw.wallHit = wrist, hit
    end
  end
  if not sw.aimed then sw.followDeg = sw.hitDeg - mix(ARC.followDeg, sw.k) end
  sw.aimed = true
  return past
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

-- Each frame of a swing: the hand's next point on the arc; the hit when the palm touches a body.
local function ease(u, out) u = math.max(0, math.min(1, u)); return out and 1 - (1 - u) * (1 - u) or u * u end
local function swingStep(person, st, dt)
  local sw = st.swing
  local stopAt = shared.cb.slapProofStop and shared.cb.slapProofStop(sw) -- filmed proofs: hold the hand at one moment
  if stopAt and sw.t + dt > stopAt then dt = math.max(0, stopAt - sw.t) end
  sw.t = sw.t + dt
  local sh, f, r = bodyFrame(person) -- round the body as it faces now: the arm turns with it
  local deg, rad, up
  if sw.t >= sw.pull then
    -- the arc aimed at the face again (it moves, the body steps); the follow-through keeps its line
    local past = (sw.t < sw.hitAt or not sw.aimed) and aimSweep(person, sw) or 0
    if not sw.started and past > 0.1 and sw.waited < (sw.wallHit and 0.45 or 0.3) and sw.lunging then
      -- still stepping in: the hand waits, wound up, until the face is in reach (at most 0.3 s)
      sw.waited = sw.waited + dt
      sw.pull, sw.hitAt = sw.pull + dt, sw.hitAt + dt
      sw.t = math.min(sw.t, sw.pull - 1e-4)
    else
      sw.started = true
    end
  end
  if sw.t < sw.pull then          -- out to the wind-up, beside the body while it turns (or steps in)
    local u = ease(sw.t / sw.pull, true)
    deg, rad, up = sw.windDeg, sw.windR, sw.windUp * u
  else
    if sw.t < sw.hitAt then       -- the sweep: speeding up into the face
      local u = ease((sw.t - sw.pull) / sw.sweep, false)
      deg = sw.windDeg + (sw.hitDeg - sw.windDeg) * u
      rad = sw.windR + (sw.hitR - sw.windR) * u
      -- up to face height early, so the palm comes in level with the cheek, over the shoulder
      up = sw.windUp + (sw.hitUp - sw.windUp) * ease((sw.t - sw.pull) / sw.sweep * 1.6, true)
    else                          -- the follow-through: slowing down past the face
      local u = ease((sw.t - sw.hitAt) / sw.follow, true)
      deg = sw.hitDeg + (sw.followDeg - sw.hitDeg) * u
      rad = sw.hitR + (sw.followR - sw.hitR) * u
      up = sw.hitUp + (sw.followUp - sw.hitUp) * u
    end
  end
  local at = arcPoint(sh, f, r, deg, rad, up)
  -- stepping in to a wall: let go of the steer each frame it is close enough, whatever the swing's phase
  -- (PC 2026-12-01: a charged slap past its sweep kept sprinting, 0.3 m into the wall)
  if sw.lunging and sw.wallHit then
    local base = person.pos()
    local n = Vec(sw.wallHit.normal.x, 0, sw.wallHit.normal.z)
    local gap = n:length() > 0.1 and (base - sw.wallHit.pos):dot(n:normalized()) or 0
    -- arrive, don't overrun: the steer eases off over the last 0.35 m like player.stand's walk up (cloud wall test:
    -- a full-speed walk let go at 0.54 m still ran on to 0.32 m, the front foot in the wall on the PC)
    local left = gap - WALL_STAND
    if left <= 0.03 then
      sw.lunging = false
      lunge(person, false)
    elseif person.id == "p1" and player.steer then
      player.steer(n:normalized() * -math.max(0.15, math.min(1, left / 0.35)), { slow = true })
    end
  end
  if sw.wallAim and sw.t >= sw.pull then
    -- going for a wall: the hand straight out to it, then the aim is trimmed until the drawn fingertips rest on it
    at = sw.wallAim
    local drawn = person.hand and person.hand() or (person.bone and person.bone("hand_r"))
    local tipGap = sw.wallHit and fingertipGap(person, sw.wallHit)
    if tipGap and drawn then
      local n = sw.wallHit.normal
      sw.tipGap = tipGap
      -- the aim is corrected by what the closest fingertip lacks (or is past) each frame and keeps that correction:
      -- the hand comes to rest with the fingers on the wall whatever the arm's reach and the palm's turn do
      -- (PC wall test 2026-12-01: easing from the drawn wrist each frame stopped 3-18 cm short, a flat palm's
      -- fingers lie along the wall, not into it; and another finger than the middle one went 1.5 cm in)
      if not sw.wallAt or (sw.t < sw.hitAt and TIP_REST - tipGap <= 0) then sw.wallAt = sw.wallAim end
      -- (from the sweep's end, while the hand has stopped coming; at once if a fingertip is already past its rest)
      local lack = TIP_REST - tipGap
      -- only near the wall (a tip farther than 0.12 m off is the arm still coming, or at full stretch), and at most
      -- 0.10 m past the first aim or 0.20 m back from it: a far trim bent the drawn body over (PC wall test 2026-12-01)
      if (sw.t >= sw.hitAt and tipGap < 0.12) or lack > 0 then
        sw.wallAt = sw.wallAt + n * (lack * math.min(1, HAND_EASE * math.max(dt, 1 / 120)))
      end
      local g = (sw.wallAt - sw.wallAim):dot(n)
      if g < -0.10 then sw.wallAt = sw.wallAt + n * (-0.10 - g) elseif g > 0.20 then sw.wallAt = sw.wallAt - n * (g - 0.20) end
      at = sw.wallAt
      if DEBUG_WALL then print(string.format("SLAPDBG t%.3f pull %.3f tip %.3f wristGap %.3f atGap %.3f", sw.t, sw.pull, tipGap, (drawn - sw.wallHit.pos):dot(n), (at - sw.wallHit.pos):dot(n))) end
    end
  end
  local live = not (shared.cb.over or not person.playing() or (shared.cb.isDown and shared.cb.isDown(person.id)))
  if sw.aimed and shared.cb.touch then
    -- the touch: the palm (the drawn hand where the engine tells it, else where it is sent)
    local drawn = person.hand and person.hand()
    local wrist = drawn or at
    local out = wrist - sh
    local palm = out:length() > 0.01 and wrist + out:normalized() * 0.06 or wrist
    if not sw.hit then
      local c = shared.cb.touch(palm, HAND_R, person.id)
      -- or the palm reaches something hard (a wall): a ray from beside the chest out to the palm
      local wall
      if not c and sw.t >= sw.pull then
        local base = person.pos()
        local out2 = Vec(palm.x - base.x, 0, palm.z - base.z)
        -- (not with drawn fingertips going for a wall: the fingertips decide, the ray knocked 6-7 cm early, cloud wall test)
        if out2:length() > 0.4 and not (sw.wallAim and sw.tipGap) then
          local from = Vec(base.x, palm.y, base.z) + out2:normalized() * 0.35
          local to = palm - from
          local hit = to:length() > 0.01 and physics.raycast(from, to:normalized(), to:length() + HAND_R + (sw.wallAim and 0.08 or 0.02)) or nil
          if hit and not (shared.cb.cratesNear and #shared.cb.cratesNear(hit.pos, 0.5) > 0) then wall = hit end
        end
        -- the hand at full stretch (hitAt): straight out along the aim from the shoulder, only as far as the arm
        -- reaches (PC check 2026-12-01: a longer ray knocked on walls the drawn hand never got to)
        if not wall and not drawn and sw.t >= sw.hitAt then
          local hit = physics.raycast(Vec(sh.x, palm.y, sh.z), sw.dir, ARM + 0.06 + HAND_R)
          if hit and not (shared.cb.cratesNear and #shared.cb.cratesNear(hit.pos, 0.5) > 0) then wall = hit end
        end
        -- the drawn hand going for a wall: past the sweep's end with the wrist within 0.25 m of the wall counts
        -- (the arm's reach over the swing clip stops a little short of a straight arm)
        -- the drawn fingertips on the wall: the knock
        if not wall and sw.tipGap and sw.wallHit and sw.tipGap <= TIP_REST + 0.015 then wall = sw.wallHit end
        -- (with drawn fingertips they first get 0.38 s, until just before the miss, to come onto the wall: PC wall test, every knock was this rule)
        if not wall and drawn and sw.wallHit and sw.t >= sw.hitAt + (sw.tipGap and 0.38 or 0.1) then
          local gap = (drawn - sw.wallHit.pos):dot(sw.wallHit.normal)
          if gap < 0.25 then wall = sw.wallHit end
        end
      end
      -- swept past, touched nothing (going for a wall: the hand and the step get up to 0.4 s more)
      local missed = not c and not wall and sw.t >= sw.hitAt + (sw.wallAim and 0.4 or sw.follow * 0.5)
      if missed and sw.wallAim then sw.follow = math.max(sw.follow, sw.t - sw.hitAt + 0.05) end
      if c or wall or missed then
        sw.hit, sw.contact = true, c
        if wall then
          sw.wallStop = wall.pos + wall.normal * PALM_OFF -- the hand rests flat on the wall
          sw.follow = math.max(sw.follow, sw.t - sw.hitAt + 0.22) -- and stays there a moment, seen
        end
        if sw.lunging then sw.lunging = false; lunge(person, false) end
        if live then slap(person, sw.cs, sw.dir, c, wall) end
      end
    end
    -- the hand stops on the skin: never into anyone's head or body
    local others = {}
    shared.cb.each(function(o) if o.id ~= person.id then others[#others + 1] = o.id end end)
    if shared.cb.rival and shared.cb.rival() then others[#others + 1] = "rival" end
    at = shared.cb.pushOut(at, HAND_R + 0.02, others)
    if sw.wallStop and not sw.tipGap then at = sw.wallStop end -- (with the drawn fingertips the aim above holds them on it)
  elseif sw.t >= sw.hitAt and not sw.hit then -- no hurt boxes (hurtboxes.lua missing): the old timed hit
    sw.hit = true
    if live then slap(person, sw.cs, sw.dir) end
  end
  handTo(person, at, 0.05, sw.wallAim and 1 or nil, sw.wallHit and sw.wallHit.normal * -1 or nil)
  if sw.t >= sw.hitAt + sw.follow and (sw.hit or not sw.wallAim) then
    if sw.lunging then sw.lunging = false; lunge(person, false) end
    st.swing = nil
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
  if sw then return sw.t, sw.hitAt, sw.hitAt + sw.follow end
end

-- For filmed proofs (zz_proof.lua): a slap as if the button was held `held_s`.
shared.cb.slapAs = function(pid, held_s)
  local person = shared.cb.people[pid]
  state[pid] = state[pid] or { charging = false, start = 0, ready = 0 }
  if person then release(person, releasedAfter(pid, held_s)) end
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
end

shared.cb.slapCharge = function(pid)
  local cs = charge.state(key(pid))
  return cs and cs.charging and cs.charge or 0
end
-- Seconds F has been held, or nil when not charging (slap_ring.lua: held past the sweet spot)
shared.cb.slapHeld = function(pid)
  local st = state[pid]
  return st and st.charging and (khy.time() - st.start) or nil
end
shared.cb.slapOver = function() return MAX_S + OVER end

hook.Add("Think", "cb.slap", function(dt)
  dt = math.min(dt or khy.dt(), 0.1)
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local st = state[person.id] or { charging = false, start = 0, ready = 0 }
    state[person.id] = st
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
        player.steer(st.stumble, { slow = true }) -- the stumble (player 1; player 2 is only slowed)
      end
    end
    if shared.cb.isDown and shared.cb.isDown(person.id) then -- knocked out: the charge is lost
      if st.charging then charge.cancel(key(person.id)); st.charging = false end
      return
    end
    -- the slapping hand must be empty: with a gun (or any item) out, F does nothing. Put it
    -- away first (G / pad LB: on the hip or back, holster.lua), then slap.
    local inHand = shared.cb.held and shared.cb.held(person.id)
    local armed = inHand ~= nil and not inHand.stowed
    if person.pressed("cb_slap") and armed then
      if shared.cb.feed and khy.time() >= (st.toldAt or 0) + 2 then
        st.toldAt = khy.time()
        shared.cb.feed(person.id == "p1" and "Put your item away (G) to slap" or "Player 2: put your item away (LB) to slap")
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
      else
        windUp(person, st, cs.charge)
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
local function hurt(person, from, push, amount, why)
  if shared.cb.protectedFor and shared.cb.protectedFor(person.id) > 0 then return end
  gunBlocked[person.id] = khy.time() + (S.gun_block_s or 0.6)
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, 1)
  shared.cb.dropCarried(person.id, dir * push * 0.6 + Vec(0, 2, 0))
  if camera.shake and not shared.cb.impact then camera.shake(math.min(1, push / 12), 0.35) end -- (the hit's own impact shakes)
  if amount and amount > 0 and shared.cb.hurt then shared.cb.hurt(person.id, math.floor(amount + 0.5), why) end
end
-- The team of whoever did it ("rival" is blue): shots never hurt your own
-- team. Explosives hurt and throw everyone in reach, you and your own team
-- too (Kees 2026-11-25 15:32: "explosions and collateral damage are for
-- everyone, not just enemies"; D48).
local function teamOf(who)
  if who == "rival" then return "blue" end
  local p = shared.cb.people and shared.cb.people[who]
  return p and p.team
end
hook.Add("CbSlap", "cb.slap.people", function(from, dir, push, damage, reach, who, how)
  local out = how and (how.sweet or how.air or how.slide) -- knockout.lua drops them instead
  shared.cb.each(function(person)
    if person.id == who then return end
    local off = person.pos() + Vec(0, 1.1, 0) - from
    local flat = Vec(off.x, 0, off.z)
    local struck
    if how and how.hits then struck = how.hits[person.id] -- the hand touched them (hurtboxes.lua)
    else struck = flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 end
    if struck then
      hurt(person, from, push, damage, "a slap")
      -- the body takes it (CB 2026-11-26): a stagger, its own steps catching it (knockout.lua)
      if not out and shared.cb.stagger then shared.cb.stagger(person.id, from, push, "a slap") end
    end
  end)
end)
-- A shot (items.lua, pistol): a person whose body (shins to head) is within 0.4 m of the
-- shot's line, between where it started and where it hit, takes the item's
-- "person" damage (design/05: pistol 12) and a small push; never the shooter,
-- never through spawn protection (hurt()). Friendly fire (data/match.json
-- friendly_fire, on by default, D49; KHY_OPTION_FRIENDLY_FIRE=0 turns it
-- off for a run): with it off, the shooter's own team is spared too.
local matchData = cb.data("match") or {}
local friendlyFire = matchData.friendly_fire ~= false
if khy.option and khy.option("friendly_fire") then friendlyFire = khy.option("friendly_fire") ~= "0" end
print("slap: friendly fire for shots " .. (friendlyFire and "on" or "off") .. " (data/match.json friendly_fire)")
hook.Add("CbShot", "cb.slap.people", function(at, dir, damage, who, from, knock)
  if not from or not damage or damage <= 0 then return end
  local theirs = teamOf(who)
  local len = (at - from):length()
  shared.cb.each(function(person)
    if person.id == who or (not friendlyFire and person.team == theirs) then return end
    -- the body as points from the shins to the head, each 0.4 m round
    local feet, hitBody = person.pos(), false
    for y = 0.3, 1.81, 0.3 do
      local c = feet + Vec(0, y, 0)
      local t = (c - from):dot(dir)
      if t >= 0 and t <= len + 0.3 and (c - (from + dir * t)):length() < 0.4 then hitBody = true end
    end
    if hitBody then
      print(string.format("slap: %s shot by %s (%d)", person.id, tostring(who), damage))
      -- each gun's knock (items.json): a shotgun's pellets stagger the body, a handgun only jolts it
      hurt(person, from, knock or 1.5, damage, "a shot")
      if (knock or 0) >= 4 and shared.cb.stagger then shared.cb.stagger(person.id, from, knock, "a shot") end
    end
  end)
end)
hook.Add("CbBlast", "cb.slap.people", function(at, radius, push, damage, _, spare)
  shared.cb.each(function(person)
    if spare and person.id == spare then return end -- a hammer blow never hurts the one swinging it
    local d = (person.pos() + Vec(0, 1, 0) - at):length()
    local amount = (damage or 0) * (1 - 0.5 * d / radius) -- everyone, the blaster too (D48)
    if d < radius then
      local strength = push * (1 - d / radius)
      hurt(person, at, strength, amount, "a blast")
      -- TASKS 1.29: a strong blast close by throws the body as a ragdoll (the engine's powered ragdoll,
      -- knockout.lua), everyone in reach: the blaster and their team too (D48)
      if strength >= (S.blast_launch_push or 2) and shared.cb.knockOut then
        shared.cb.knockOut(person.id, at, strength * 1.6, "a blast", math.min(6, strength * 0.8))
      end
    end
  end)
end)
