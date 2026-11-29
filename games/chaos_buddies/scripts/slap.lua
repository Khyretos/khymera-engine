-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- slap.lua: the slap (docs/SPEC.md section 3 row 10, design/05 "Slaps and ragdolls"),
-- for every player (scripts/_people.lua).
-- Tap F (pad X) for a shove, hold for a harder slap and let go: the engine's
-- charged strike (khy/ChargedStrike.h, charge.update; items.json slap.charge).
-- While held the hand goes back and the chest turns with it (player.windup);
-- the push, the reach and the damage grow with the charge (Kees 2026-11-28). Whatever is in front of you within reach_m is pushed: a loose
-- crate flies, a crate someone carries drops, a rival body is thrown
-- (hook "CbSlap" (from, dir, push, damage, reach, who): the rival and the
-- other player react). After a
-- slap you can't slap again for recover_s: a slap is a gamble.
-- All numbers: data/items.json "slap".
--
-- Kees's slap rules (voice notes 2026-11-24, TASKS 1.33, design/05):
--   - the sweet spot: let go while the charge is in charge.sweet (a band near
--     the top, shown on the charge bar): sweet_bonus times the damage, and the
--     target is knocked out (knockout.lua) and drops what it holds. Held on
--     past it, the slap is only strong.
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

local state = {} -- person id -> {charging, ready}
local CH = S.charge or {}                      -- the charge block (khy/LuaCharge.h reads it)
local SWEET = CH.sweet or { 0.78, 1.0 }        -- share of the charge
local TWIST = CH.twist_deg or 0                -- the chest's turn at a full wind-up
-- the clips: a wind-up holds a hook (it starts well back); a tap is a quick jab
local WIND = { "Melee_Hook", "Punch_Cross", "Punch_Jab" }
local TAP = { "Punch_Jab", "Melee_Hook", "Punch_Cross" }
local function key(pid) return pid .. ":slap" end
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
    local off = p - from
    local flat = Vec(off.x, 0, off.z)
    if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then found = true end
  end
  shared.cb.each(function(other) if other.id ~= person.id then check(other.pos() + Vec(0, 1.1, 0)) end end)
  local r = shared.cb.rival and shared.cb.rival()
  if r then check(r.pos + Vec(0, 1.1, 0)) end
  for _, c in ipairs(shared.cb.cratesNear(from, reach + 0.8)) do check(c.pos) end
  return found
end

-- at the crosshair (Kees 2026-11-24, TASKS 1.39): the camera's look, flat; the body turns to it for the slap
local function aimOf(person)
  local dir = person.facing()
  if person.eye then
    local _, look = person.eye()
    local flat = look and Vec(look.x, 0, look.z) or nil
    if flat and flat:length() > 0.05 then dir = flat:normalized() end
  end
  return dir
end

-- cs: the charge's release (charge.update's state: charge, sweet, tap, force, radius, damage)
local function slap(person, cs)
  local k, sweet = cs.charge, cs.sweet
  local push = S.push_max * cs.force
  local damage = (S.person[1] + (S.person[2] - S.person[1]) * k) * (cs.force > 0 and cs.damage / cs.force or 1)
  local from = person.pos() + Vec(0, 1.1, 0)
  local dir = aimOf(person)
  local slide = slideOf(person)
  local air = airborne(person) or slide == "slidejump"
  if air then damage = damage * 2 end
  local reach = S.reach_m * cs.radius
  if slide then
    -- the push follows the slide (the way the body travels), and the slide carries the hand further
    dir = person.facing()
    reach = reach + (S.slide_reach_m or 0.6)
    push = push * (slide == "slide" and (S.slide_push or 1.5) or (S.slidejump_push or 2.0))
  end
  local hitSomeone = anyoneThere(person, from, dir, reach)
  print(string.format("slap: %s, charge %.2f (push %.1f, reach %.2f, damage %.1f)%s%s%s%s", person.id, k, push, reach, damage, sweet and ", sweet spot" or "", air and ", in the air" or "",
    slide == "slide" and ", a slide slap" or slide == "slidejump" and ", a slide-jump slap" or "", hitSomeone and "" or ", a miss"))
  -- a wound-up hand plays on from where it is; a tap is a quick jab
  person.strike(state[person.id].wound and WIND or TAP, { rate = 1.4 + 0.8 * k, face = dir })
  state[person.id].wound = false
  -- loose crates in front fly (build crates take the hit instead, crates.lua)
  for _, c in ipairs(shared.cb.cratesNear(from, reach + 0.8)) do
    local off = c.pos - from
    local flat = Vec(off.x, 0, off.z)
    if c.state == "rest" and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 then
      shared.cb.push(c, (dir + Vec(0, 0.45, 0)):normalized() * push)
    end
  end
  hook.Run("CbSlap", from, dir, push, damage, reach, person.id, { sweet = sweet, air = air, slide = slide })
  if shared.cb.attack then shared.cb.attack(person.id) end -- a slap ends your spawn protection too
  if not hitSomeone and not slide then -- (a slide carries on: no stumble)
    -- a miss: off balance, slowed and a stumble to the side the swing went
    local st = state[person.id]
    st.missUntil = khy.time() + (S.miss_slow_s or 0.5)
    st.stumble = Vec(dir.z, 0, -dir.x) * (k > 0.5 and 1 or -1)
    person.speed(0.5)
  end
  state[person.id].ready = khy.time() + S.recover_s
end

-- For filmed proofs (zz_proof.lua): a slap as if the button was held `held_s`.
shared.cb.slapAs = function(pid, held_s)
  local person = shared.cb.people[pid]
  state[pid] = state[pid] or { charging = false, ready = 0 }
  if not person then return end
  charge.cancel("proof:" .. pid)
  charge.update("proof:" .. pid, held_s, true, CH)
  slap(person, charge.update("proof:" .. pid, 0, false))
end
-- For proof pictures: the wind-up held as at `held_s` (no slap); nil lets go of it.
shared.cb.slapPose = function(pid, held_s)
  local person = shared.cb.people[pid]
  if not person then return end
  if not held_s then if person.id == "p1" and player.endStrike then player.endStrike() end return end
  charge.cancel("pose:" .. pid)
  local cs = charge.update("pose:" .. pid, held_s, true, CH)
  person.windup(WIND, cs.windBack, { twist = TWIST })
  state[pid] = state[pid] or { charging = false, ready = 0 }
  state[pid].wound = true -- a slapAs now plays on from this wind-up
  return cs
end

shared.cb.slapCharge = function(pid)
  local cs = charge.state(key(pid))
  return cs and cs.charging and cs.charge or 0
end

hook.Add("Think", "cb.slap", function(dt)
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local st = state[person.id] or { charging = false, ready = 0 }
    state[person.id] = st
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
      if st.charging then charge.cancel(key(person.id)); st.charging, st.wound = false, false end
      return
    end
    if person.pressed("cb_slap") and khy.time() >= st.ready and not shared.cb.carriedBy(person.id) then
      st.charging = true
    end
    if not st.charging then return end
    local cs = charge.update(key(person.id), math.min(dt or 0, 0.1), person.held("cb_slap"), CH)
    if cs.released then
      st.charging = false
      slap(person, cs)
    elseif cs.windBack > 0 then
      -- the hand goes back (and the chest with it) as the charge builds, facing the crosshair
      person.windup(WIND, cs.windBack, { twist = TWIST, face = aimOf(person) })
      st.wound = true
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
  if camera.shake then camera.shake(math.min(1, push / 12), 0.35) end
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
    if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then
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
hook.Add("CbShot", "cb.slap.people", function(at, dir, damage, who, from)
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
      hurt(person, from, 1.5, damage, "a shot")
    end
  end)
end)
hook.Add("CbBlast", "cb.slap.people", function(at, radius, push, damage)
  shared.cb.each(function(person)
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
