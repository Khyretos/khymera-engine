-- pickup.lua: your pickup, a real vehicle you drive between the town and the yard (G304, Kees 2026-12-06 15:13: "load
-- the pickup, drive to the yard, unload into the right bins"). The Synty SK_Veh_Pickup_01 on the engine's vehicle
-- physics (vehicle.spawn) with an open load bed (its bed options), so what you put in the bed lies in it and rides
-- along. E at the driver's door gets in (the move keys drive, jump is the handbrake), E again gets out. A road runs
-- from the town's road to the yard. It is the foreman's gift when he leaves (S.vehicles.pickup); without the model (no
-- Synty pack) yard.lua's stand-in and its cut to the yard stand in.
--
-- What you can edit, and where: B.yard.pickup (model, where it is parked, the bed's length, floor and sides, its mass)
-- and B.yard.road (the road's pieces) in 00_balance.lua.

local B, S = shared.balance, shared.state
local A = shared.assets
local Y = B.yard or {}
local P = Y.pickup or {}
local pk = {}
shared.pickup = { id = function() return pk.id end, -- tests
  riding = function() return pk.id ~= nil and player.riding and player.riding() == pk.id end }
if not (vehicle and vehicle.spawn) then return end

local function hasPickup() return (S.vehicles and S.vehicles.pickup) or S.foremanGone end

-- The road: flat strips on their own (off the land, like the town's and the yard's floors)
local roadMade = false
local function buildRoad()
  if roadMade then return end
  roadMade = true
  local M = audio and audio.materials() or {}
  for _, r in ipairs(Y.road or {}) do
    local d = r.to - r.from
    local len = Vec(d.x, 0, d.z):length()
    local alongX = math.abs(d.x) >= math.abs(d.z)
    local mid = (r.from + r.to) * 0.5
    local w = r.width or 8
    local size = alongX and Vec(len + w, 0.5, w) or Vec(w, 0.5, len + w)
    physics.box { pos = Vec(mid.x, -0.25, mid.z), size = size, color = Vec(0.22, 0.22, 0.24), material = M.Stone or 0, static = true }
    -- no grass blades through it where it lies on the land (look.lua)
    shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
    table.insert(shared.bladesKeepOutExtra, { lo = Vec(mid.x - size.x / 2, -1, mid.z - size.z / 2), hi = Vec(mid.x + size.x / 2, 1, mid.z + size.z / 2) })
  end
  if shared.bladesKeepOutRefresh then shared.bladesKeepOutRefresh() end
  local v = Y.verge
  if v then -- dirt under it all: off the road you drive on it, not off the world
    local lo, hi = Vec(math.min(v.from.x, v.to.x), 0, math.min(v.from.z, v.to.z)), Vec(math.max(v.from.x, v.to.x), 0, math.max(v.from.z, v.to.z))
    physics.box { pos = Vec((lo.x + hi.x) / 2, (v.top or -0.35) - 0.25, (lo.z + hi.z) / 2), size = Vec(hi.x - lo.x, 0.5, hi.z - lo.z),
                  color = Vec(0.36, 0.3, 0.22), material = M.Dirt or M.Stone or 0, static = true }
  end
end

-- Where the bed is on the pickup, in its own space (+Z its front): x across, z from the tail
local function toLocal(st, p)
  local r = math.rad(st.yaw or 0)
  local d = p - st.pos
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end
-- What lies in the bed: the pieces, kg
local function inBed()
  if not (pk.id and carry) then return {}, 0 end
  local st = vehicle.state(pk.id)
  if not (st and st.pos) then return {}, 0 end
  local reach = (P.bed or 2) + 3
  local list, kg = {}, 0
  for _, p in ipairs(carry.inside(st.pos - Vec(reach, 1, reach), st.pos + Vec(reach, 4, reach))) do
    local l = toLocal(st, p.pos)
    if math.abs(l.x) < (P.halfWidth or 0.9) and l.z >= (P.rear or -2.6) and l.z <= (P.rear or -2.6) + (P.bed or 2)
       and l.y > (P.bedFloor or 0.9) - 0.3 and l.y < (P.bedFloor or 0.9) + 2 then
      list[#list + 1] = p
      kg = kg + p.mass
    end
  end
  return list, kg
end
shared.pickup.load = inBed

local function spawn()
  if pk.id or pk.failed or not hasPickup() then return end
  local name = A and A.path(P.model or "SK_Veh_Pickup_01") or P.model
  local at = P.pos or Vec(184, 0, 9)
  buildRoad()
  local id, why = vehicle.spawn(name, at + Vec(0, 0.4, 0), { yaw = P.yaw or 90, bed = P.bed, bedFloor = P.bedFloor, bedWall = P.bedWall, mass = P.mass })
  if not id then
    pk.failed = true
    print("pickup.lua: no pickup to drive (" .. tostring(why) .. "): the stand-in and its cut to the yard instead")
    return
  end
  pk.id = id
  pk.sign = sign and sign.add and sign.add { pos = at + Vec(0, 2.8, 0), title = "Your pickup", text = "", reach = 25 }
  print(("pickup.lua: your pickup stands at (%.0f, %.0f), the bed %.1f m long"):format(at.x, at.z, P.bed or 0))
  hook.Run("PickupReady", id)
end
shared.pickup.spawn = spawn
hook.Add("TownBuilt", "pickup", spawn)
hook.Add("TownEntered", "pickup", spawn)
hook.Add("ForemanBye", "pickup", function(step) if step == "gone" and shared.town and #shared.town > 0 then spawn() end end)

-- Get in / out (E). The driver's door is beside the cab, on the left.
local since = 0
shared.pickup.getIn = function(opts)
  if not pk.id then return false, "no pickup" end
  if carry and carry.held and carry.held() then carry.drop() end
  local ok, why = player.ride(pk.id, opts)
  if ok then
    since = khy.time()
    -- the camera fade (G339) would fade the pickup round you while you sit in it: off while you drive
    if player.cameraFade then pk.fade = { player.cameraFade() }; player.cameraFade(false) end
    print("pickup.lua: you drive the pickup")
    hook.Run("PickupRide", true)
  end
  return ok, why
end
shared.pickup.getOut = function()
  if not shared.pickup.riding() then return false end
  player.ride()
  -- out by the driver's door, on the ground, facing along the pickup (the engine's "beside it" read the model's own
  -- sides, and this model is turned: it put you on the bed)
  local st = vehicle.state(pk.id)
  if st and st.pos then
    local r = math.rad(st.yaw or 0)
    local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
    local door = st.pos + left * ((P.halfWidth or 0.9) + 0.7) + fwd * (P.door or 0.6)
    local ground = physics.raycast(door + Vec(0, 3, 0), Vec(0, -1, 0), 8)
    player.teleport(ground and ground.pos or Vec(door.x, st.pos.y, door.z), fwd)
  end
  if pk.fade and player.cameraFade then player.cameraFade(table.unpack(pk.fade)); pk.fade = nil end
  print("pickup.lua: you got out of the pickup")
  hook.Run("PickupRide", false)
  return true
end

hook.Add("Think", "pickup", function()
  if not pk.id then return end
  local st = vehicle.state(pk.id)
  if not (st and st.pos) then return end
  -- Fell off it all the same (over the verge's edge): back where it last stood on the ground
  local v = Y.verge
  if v and st.pos.y < (v.top or -0.35) - (v.fallBack or 15) then
    vehicle.reset(pk.id, pk.safe and pk.safe.pos or P.pos, pk.safe and pk.safe.yaw or P.yaw)
    print("pickup.lua: the pickup fell off the edge: back on the ground")
    return
  elseif (st.wheelsOnGround or 0) >= 4 then
    pk.safe = { pos = st.pos, yaw = st.yaw }
  end
  local r = math.rad(st.yaw or 0)
  local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  if pk.sign and sign then
    local _, kg = inBed()
    sign.move(pk.sign, st.pos + Vec(0, 2.8, 0))
    sign.text(pk.sign, "Your pickup", ("load %.0f / %d kg%s"):format(kg, P.capacity or 500, shared.pickup.riding() and "" or ": E at the door to drive"))
  end
  if shared.pickup.riding() then
    if khy.time() - since > 0.3 and input.pressed("interact") then shared.pickup.getOut() end
    return
  end
  if shared.interact then
    local door = st.pos + left * ((P.halfWidth or 0.9) + 0.5) + fwd * (P.door or 0.6) + Vec(0, 1, 0)
    shared.interact.offer("pickup.drive", door, 2.4, "Drive the pickup")
    if shared.interact.pressed("pickup.drive") then shared.pickup.getIn() end
  end
end)
