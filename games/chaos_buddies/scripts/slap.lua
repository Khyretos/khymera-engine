-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- slap.lua: the slap (docs/SPEC.md section 3 row 10, design/05 "Slaps and ragdolls"),
-- for every player (scripts/_people.lua).
-- Tap F (pad X) for a shove, hold up to charge_max_s for a harder slap and
-- let go. Whatever is in front of you within reach_m is pushed: a loose
-- crate flies, a crate someone carries drops, a rival body is thrown
-- (hook "CbSlap" (from, dir, push, damage, reach, who): the rival and the
-- other player react). After a
-- slap you can't slap again for recover_s: a slap is a gamble.
-- All numbers: data/items.json "slap".

local items = assert(cb.data("items"))
local S = items.slap
shared.cb = shared.cb or {}

input.define("cb_slap", "Slap (hold to charge)", "F", "x")

local state = {} -- person id -> {charging, start, ready}

local function slap(person, charge)
  local k = math.min(1, charge / S.charge_max_s)
  local push = S.push_min + (S.push_max - S.push_min) * k
  local damage = S.person[1] + (S.person[2] - S.person[1]) * k
  local from = person.pos() + Vec(0, 1.1, 0)
  local dir = person.facing()
  person.strike({ "Punch_Jab", "Melee_Hook", "Punch_Cross" }, { rate = 1.4 })
  -- loose crates in front fly (build crates take the hit instead, crates.lua)
  for _, c in ipairs(shared.cb.cratesNear(from, S.reach_m + 0.8)) do
    local off = c.pos - from
    local flat = Vec(off.x, 0, off.z)
    if c.state == "rest" and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 then
      shared.cb.push(c, (dir + Vec(0, 0.45, 0)):normalized() * push)
    end
  end
  hook.Run("CbSlap", from, dir, push, damage, S.reach_m, person.id)
  if shared.cb.attack then shared.cb.attack(person.id) end -- a slap ends your spawn protection too
  state[person.id].ready = kke.time() + S.recover_s
end

shared.cb.slapCharge = function(pid)
  local st = state[pid]
  return st and st.charging and math.min(1, (kke.time() - st.start) / S.charge_max_s) or 0
end

hook.Add("Think", "cb.slap", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local st = state[person.id] or { charging = false, start = 0, ready = 0 }
    state[person.id] = st
    if shared.cb.isDown and shared.cb.isDown(person.id) then st.charging = false; return end -- knocked out
    if person.pressed("cb_slap") and kke.time() >= st.ready and not shared.cb.carriedBy(person.id) then
      st.charging, st.start = true, kke.time()
    end
    if st.charging and not person.held("cb_slap") then
      st.charging = false
      slap(person, kke.time() - st.start)
    end
  end)
end)

-- Hits on players (another player's or the rival's slap, any blast). Lua
-- can't push a player's body yet (DECISIONS D20), so a hit makes you drop
-- your crate, shakes the camera and the crate flies. Spawn protection keeps
-- you safe.
local function hurt(person, from, push)
  if shared.cb.protectedFor and shared.cb.protectedFor(person.id) > 0 then return end
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, 1)
  shared.cb.dropCarried(person.id, dir * push * 0.6 + Vec(0, 2, 0))
  if camera.shake then camera.shake(math.min(1, push / 12), 0.35) end
end
hook.Add("CbSlap", "cb.slap.people", function(from, dir, push, _, reach, who)
  shared.cb.each(function(person)
    if person.id == who then return end
    local off = person.pos() + Vec(0, 1.1, 0) - from
    local flat = Vec(off.x, 0, off.z)
    if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then hurt(person, from, push) end
  end)
end)
hook.Add("CbBlast", "cb.slap.people", function(at, radius, push)
  shared.cb.each(function(person)
    local d = (person.pos() + Vec(0, 1, 0) - at):length()
    if d < radius then hurt(person, at, push * (1 - d / radius)) end
  end)
end)
