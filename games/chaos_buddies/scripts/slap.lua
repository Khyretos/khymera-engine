-- slap.lua: the slap (docs/SPEC.md section 3 row 10, design/05 "Slaps and ragdolls").
-- Tap F (pad X) for a shove, hold up to charge_max_s for a harder slap and
-- let go. Whatever is in front of you within reach_m is pushed: a loose
-- crate flies, a crate someone carries drops, a rival body is thrown
-- (hook "CbSlap" (from, dir, push, damage, reach, who), handled by rival.lua). After a
-- slap you can't slap again for recover_s: a slap is a gamble.
-- All numbers: data/items.json "slap".

local items = assert(cb.data("items"))
local S = items.slap
shared.cb = shared.cb or {}

input.define("cb_slap", "Slap (hold to charge)", "F", "x")

local charging, start, ready = false, 0, 0

local function slap(charge)
  local k = math.min(1, charge / S.charge_max_s)
  local push = S.push_min + (S.push_max - S.push_min) * k
  local damage = S.person[1] + (S.person[2] - S.person[1]) * k
  local from = player.position() + Vec(0, 1.1, 0)
  local dir = player.facing()
  if player.strike then player.strike({ "Punch_Jab", "Melee_Hook", "Punch_Cross" }, { rate = 1.4 }) end
  -- loose crates in front
  for id, c in pairs(shared.cb.crates or {}) do
    if not c.carrier then
      local off = physics.position(id) - from
      local flat = Vec(off.x, 0, off.z)
      if flat:length() < S.reach_m + 0.45 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 then
        physics.setVelocity(id, physics.velocity(id) + (dir + Vec(0, 0.45, 0)):normalized() * push)
      end
    end
  end
  hook.Run("CbSlap", from, dir, push, damage, S.reach_m, "player")
  shared.cb.attacked = true -- a slap ends your spawn protection too
  ready = kke.time() + S.recover_s
end

hook.Add("Think", "cb.slap", function()
  if not player or shared.cb.over then return end
  if input.pressed("cb_slap") and kke.time() >= ready and not shared.cb.carried then
    charging, start = true, kke.time()
  end
  if charging and not input.held("cb_slap") then
    charging = false
    slap(kke.time() - start)
  end
  shared.cb.slapCharge = charging and math.min(1, (kke.time() - start) / S.charge_max_s) or 0
end)

-- Hits on player 1 (from the rival's slap or any blast). Lua can't push the
-- player's body yet (DECISIONS D20), so a hit makes you drop your crate,
-- shakes the camera and the crate flies. Spawn protection keeps you safe.
local function hurt(from, push)
  if shared.cb.protectedFor and shared.cb.protectedFor("player") > 0 then return end
  local me = player.position()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, 1)
  if shared.cb.dropCarried then shared.cb.dropCarried(dir * push * 0.6 + Vec(0, 2, 0)) end
  if camera.shake then camera.shake(math.min(1, push / 12), 0.35) end
end
hook.Add("CbSlap", "cb.slap.me", function(from, dir, push, _, reach, who)
  if who == "player" then return end
  local off = player.position() + Vec(0, 1.1, 0) - from
  if Vec(off.x, 0, off.z):length() < reach + 0.5 then hurt(from, push) end
end)
hook.Add("CbBlast", "cb.slap.me", function(at, radius, push)
  local d = (player.position() + Vec(0, 1, 0) - at):length()
  if d < radius then hurt(at, push * (1 - d / radius)) end
end)
