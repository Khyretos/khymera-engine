-- pickup.lua: your pickup, a real vehicle you drive between the town and the yard (G304, Kees 2026-12-06 15:13: "load
-- the pickup, drive to the yard, unload into the right bins"). The Synty SK_Veh_Pickup_01 on the engine's vehicle
-- physics (vehicle.spawn) with an open load bed (its bed options), so what you put in the bed lies in it and rides
-- along. E at the driver's door gets in (the move keys drive, jump is the handbrake), E again gets out. A road runs
-- from the town's road to the yard. It is the foreman's gift when he leaves (S.vehicles.pickup); without the model (no
-- Synty pack) yard.lua's stand-in and its cut to the yard stand in.
--
-- The ramp (G304, Kees 2026-12-06 15:13: "plank ramp for the wheelbarrow into the pickup bed"): E at the tailgate lays
-- two planks from the ground up to the tailgate's top (B.yard.pickup.ramp); push the barrow up to the tailgate and tip
-- it, as at the skip, and the load drops into the bed. E again (or getting in) takes it back up.
-- Over its capacity (B.yard.pickup.capacity kg in the bed) it will not drive: take some off (G311).
-- What you can edit, and where: B.yard.pickup (model, where it is parked, the bed's length, floor and sides, its mass,
-- capacity) and B.yard.road (the road's pieces) in 00_balance.lua.

-- the interact button's name in plain text: E on a keyboard, Interact on a phone (02_interact.lua)
local function useKey() return shared.interact and shared.interact.key and shared.interact.key() or "E" end
local B, S = shared.balance, shared.state
local A = shared.assets
local Y = B.yard or {}
local P = Y.pickup or {}
local pk = {}
-- Kees 16 Dec 00:22 (the pickup like CB's truck): RT / W throttle, LT / S brake then reverse, the stick steers, jump the
-- handbrake; get in from anywhere close to it while you look at it (no door); with the barrow in your hands, E at the
-- pickup puts it in the bed, E at the bed gives it back in your hands (no ramp planks); turned over, it is set back on
-- its wheels. KHY_OPTION_TRUCK_CB=0: the door, the ramp, the engine's own driving and no turning back (before).
local TRUCK_CB = khy.option("truck_cb") ~= "0"
shared.pickup = { id = function() return pk.id end, -- tests
  riding = function() return pk.id ~= nil and player.riding and player.riding() == pk.id end }
if not (vehicle and vehicle.spawn) then return end

-- G451: parks a vehicle (vehicle.park: asleep, free) once it has stood still for B.park.seconds while nobody uses it
-- (busy: driven, dragged). It wakes by itself on a hit, a push or a driver. memo: the caller's table, it keeps the timer.
-- trailer.lua uses it too.
shared.parkWhenStill = function(id, busy, memo)
  if not (id and vehicle.park) then return end
  local st = vehicle.state(id)
  if not st or st.parked then memo.still = nil return end
  local K = B.park or {}
  if busy or math.abs(st.speed or 0) > (K.speed or 0.05) then memo.still = nil return end
  memo.still = memo.still or khy.time()
  if khy.time() - memo.still >= (K.seconds or 1.5) then
    vehicle.park(id, true)
    memo.still = nil
  end
end

-- G661: Leo hands you the pickup's keys at the yard (yard_intro.lua), not the foreman as he leaves
local function leoGives()
  local o = khy.option("yard_intro")
  if o == "off" or S.yardIntroDone or (B.yardIntro or {}).givesPickup == false then return false end
  return not (khy.proofRun and khy.proofRun()) or o == "1" or o == "on" -- (G654: not in a test or proof run unless asked)
end
local function hasPickup() return (S.vehicles and S.vehicles.pickup) or (S.foremanGone and not leoGives()) end

-- The road: flat strips on their own (off the land, like the town's and the yard's floors)
local roadMade = false
local function buildRoad()
  if roadMade then return end
  roadMade = true
  local M = audio and audio.materials() or {}
  local roads = Y.road or {}
  local function axisX(r) local e = r.to - r.from; return math.abs(e.x) >= math.abs(e.z) end
  for ri, r in ipairs(roads) do
    local d = r.to - r.from
    local len = Vec(d.x, 0, d.z):length()
    local alongX = math.abs(d.x) >= math.abs(d.z)
    local mid = (r.from + r.to) * 0.5
    local w = r.width or 8
    local size = alongX and Vec(len + w, 0.5, w) or Vec(w, 0.5, len + w)
    -- G628 (BUILD B9 frames: green stripes along the road's edge): its top was at 0, the same height as the town's
    -- grass box (town.lua, top 0, z -33..17), which the first two strips lie on from z 10 to 17: the two tops fought
    -- in stripes. 2 cm up (a tyre or a foot doesn't notice), over the town road's floor box too (top 0.4 cm).
    local lift = Y.roadLift or 0.02
    -- G353 (Kees 6 Dec: "use the Synty road and pavement pieces ... instead of our own black pavement"): the Synty road
    -- tiles down the strip's middle (B.yard.roadTiles: model, width, lift over the strip, as the town's road), the strip
    -- round them the town road floor's light grey as the verge. KHY_OPTION_ROAD_TILES=0: the dark strip alone (before).
    local T = Y.roadTiles
    local tiled = T and T.model and shared.tileRow and khy.option("road_tiles") ~= "0"
    physics.box { pos = Vec(mid.x, -0.25 + lift, mid.z), size = size, color = tiled and (T.color or Vec(0.62, 0.62, 0.64)) or Vec(0.22, 0.22, 0.24),
      material = M.Stone or 0, static = true }
    if tiled then
      -- along the strip from its start to its end; where the next strip turns this one runs on over the corner and the
      -- next starts past it (no two tiles on one spot: their tops would fight in stripes, G628)
      local half = (T.width or 5) / 2
      local prev, nxt = roads[ri - 1], roads[ri + 1]
      local a = (alongX and math.min(r.from.x, r.to.x) or math.min(r.from.z, r.to.z))
      local b = (alongX and math.max(r.from.x, r.to.x) or math.max(r.from.z, r.to.z))
      local up = (alongX and (r.to.x >= r.from.x) or (r.to.z >= r.from.z))
      local startCut = prev and axisX(prev) ~= alongX and half or 0 -- the corner is the previous strip's
      local endRun = nxt and axisX(nxt) ~= alongX and half or 0 -- runs on over the corner
      if up then a, b = a + startCut, b + endRun else a, b = a - endRun, b - startCut end
      local from = alongX and Vec(a, lift, mid.z - half) or Vec(mid.x - half, lift, a)
      local to = alongX and Vec(b, lift, mid.z + half) or Vec(mid.x + half, lift, b)
      -- (a row rounds to whole tiles, so its last may reach a little into the next strip's first: every other strip 4 mm
      -- higher, so the two never share a height)
      local n = shared.tileRow(T.model, from, to, alongX and 0 or 90, (T.lift or 0.03) + (ri % 2) * 0.004)
      print(("pickup.lua: road strip %.0f m: %d tiles of %s"):format(alongX and size.x or size.z, n, T.model))
    end
    -- no grass blades through it where it lies on the land (look.lua)
    shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
    table.insert(shared.bladesKeepOutExtra, { lo = Vec(mid.x - size.x / 2, -1, mid.z - size.z / 2), hi = Vec(mid.x + size.x / 2, 1, mid.z + size.z / 2) })
  end
  if shared.bladesKeepOutRefresh then shared.bladesKeepOutRefresh() end
  local v = Y.verge
  if v then -- dirt under it all: off the road you drive on it, not off the world
    local lo, hi = Vec(math.min(v.from.x, v.to.x), 0, math.min(v.from.z, v.to.z)), Vec(math.max(v.from.x, v.to.x), 0, math.max(v.from.z, v.to.z))
    local top = v.top or -0.35
    local dirt = { color = Vec(0.36, 0.3, 0.22), material = M.Dirt or M.Stone or 0, static = true }
    local function slab(a, b, t, thick) -- a box from corner a to b on the ground, its top at t
      if b.x - a.x < 0.01 or b.z - a.z < 0.01 then return end
      local o = { pos = Vec((a.x + b.x) / 2, t - thick / 2, (a.z + b.z) / 2), size = Vec(b.x - a.x, thick, b.z - a.z) }
      for k, val in pairs(dirt) do o[k] = val end
      physics.box(o)
    end
    local P = Y.pond
    if P and P.lo.x > lo.x and P.hi.x < hi.x and P.lo.z > lo.z and P.hi.z < hi.z then
      -- G438: the verge round a hole for the pond (thick, so the hole's sides are walls), its floor, a ramp down into it
      local deep = (P.depth or 1.8) + 0.5
      slab(lo, Vec(P.lo.x, 0, hi.z), top, deep)
      slab(Vec(P.hi.x, 0, lo.z), hi, top, deep)
      slab(Vec(P.lo.x, 0, lo.z), Vec(P.hi.x, 0, P.lo.z), top, deep)
      slab(Vec(P.lo.x, 0, P.hi.z), Vec(P.hi.x, 0, hi.z), top, deep)
      local floor = top - (P.depth or 1.8)
      slab(Vec(P.lo.x, 0, P.lo.z), Vec(P.hi.x, 0, P.hi.z), floor, 0.5)
      local run, drop = P.ramp or 6, P.depth or 1.8
      local len = math.sqrt(run * run + drop * drop)
      local o = { pos = Vec((P.lo.x + P.hi.x) / 2, (top + floor) / 2 - 0.25, P.lo.z + run / 2), size = Vec(P.hi.x - P.lo.x - 0.1, 0.5, len),
                  rot = Vec(math.deg(math.atan(drop, run)), 0, 0) }
      for k, val in pairs(dirt) do o[k] = val end
      physics.box(o)
      if water and water.lake then
        pk.pond = water.lake { x = (P.lo.x + P.hi.x) / 2, z = (P.lo.z + P.hi.z) / 2, size = math.min(P.hi.x - P.lo.x, P.hi.z - P.lo.z),
                               level = top - (P.below or 0.3), wind = 1 }
      end
      print(("pickup.lua: a pond by the road at (%.0f, %.0f), %.1f m deep"):format((P.lo.x + P.hi.x) / 2, (P.lo.z + P.hi.z) / 2, drop))
    else
      slab(lo, hi, top, 0.5)
    end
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

-- G449: the bed's pieces ride as one load while you drive (B.load); loose again when you get out. trailer.lua too.
shared.loadBed = function(id, list)
  local L = B.load or {}
  if L.on == false or not (id and vehicle.load) or #list == 0 then return 0, 0 end
  return vehicle.load(id, list, { tip = L.tip, jolt = L.jolt })
end
shared.unloadBed = function(id)
  if not (id and vehicle.unload) then return 0 end
  return vehicle.unload(id)
end

-- Town 1 is the town (G645; KHY_OPTION_TOWN_LAYOUT=old: the old placeholder): your pickup parks on its street where
-- you arrive (shared.town1.parking), and its own streets run to the yard (the yard avenue), so the old town's road
-- strips, verge and pond (B.yard.road, verge, pond) are not built: they would lie under town 1's ground (G711: town 1 has
-- its own pond by the yard avenue, B.yard.town1Pond, town1.lua).
local function inTown1() return shared.town1 and shared.town1.parking and khy.option("town_layout") ~= "old" end
-- Before town 1 is built its street has no ground (BUILD on 2059f887c, container: the pickup spawned at town 1's parking
-- from the yard, fell out of the level): then it stands at the yard, beside where you arrive.
local function home()
  if inTown1() then
    if not shared.town1.built or shared.town1.built() then
      local p, yaw = shared.town1.parking()
      if p then return p, yaw end
    end
    local y = shared.yard
    if y and y.arriveAt then
      local a, facing = y.arriveAt()
      local side = Vec(-facing.z, 0, facing.x) * (P.yardSide or 6) -- (beside you, clear of where you stand)
      return a + side, math.deg(math.atan(facing.x, facing.z))
    end
  end
  return P.pos or Vec(184, 0, 9), P.yaw or 90
end
shared.pickup.home = home

local function spawn()
  if pk.id or pk.failed or not hasPickup() then return end
  local name = A and A.path(P.model or "SK_Veh_Pickup_01") or P.model
  local at, yaw = home()
  if not inTown1() then buildRoad() end
  -- Kees 16 Dec 00:22: CB's truck handling: arcadeGrip (the CB final patch's engine option: no sideways slide, no spin;
  -- a build without it ignores the field). KHY_OPTION_TRUCK_CB=0: the tyres alone (before).
  local id, why = vehicle.spawn(name, at + Vec(0, 0.4, 0), { yaw = yaw, bed = P.bed, bedFloor = P.bedFloor, bedWall = P.bedWall, mass = P.mass,
    arcadeGrip = TRUCK_CB and (P.arcadeGrip or 12) or nil })
  if not id then
    pk.failed = true
    print("pickup.lua: no pickup to drive (" .. tostring(why) .. "): the stand-in and its cut to the yard instead")
    return
  end
  pk.id = id
  -- G438: it takes damage (crashes, the pond), mended at the yard (care.lua)
  local care = B.care or {}
  if care.on and vehicle.damage then vehicle.damage(id, { on = true, toughness = care.toughness or 1, wade = care.wade or 0.6 }) end
  vehicle.drive(id, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- parked: it crept 1 m in 5 s on the flat
  pk.sign = sign and sign.add and sign.add { pos = at + Vec(0, 2.8, 0), title = "Your pickup", text = "", reach = 25 }
  print(("pickup.lua: your pickup stands at (%.0f, %.0f), the bed %.1f m long, arcadeGrip %s (spawn option; an engine without the CB patch ignores it)"):format(
    at.x, at.z, P.bed or 0, tostring(TRUCK_CB and (P.arcadeGrip or 12) or "off")))
  hook.Run("PickupReady", id)
end
shared.pickup.spawn = spawn
shared.pickup.stowNear = function() return pk.stowNear == true end -- the barrow in your hands goes in the bed on E
shared.pickup.barrowStowed = function() return pk.barrow ~= nil end -- tests
hook.Add("TownBuilt", "pickup", spawn)
hook.Add("TownEntered", "pickup", spawn)
hook.Add("ForemanBye", "pickup", function(step) if step == "gone" and shared.town and #shared.town > 0 then spawn() end end)

-- The ramp at the tailgate: an unseen wedge the feet and the barrow's wheel go up (static, like the skip's walkway),
-- two planks on it to see; the barrow stops at its top edge (CartModule: the ground drops away) and tips over the
-- tailgate into the bed.
local function quatYawPitch(yawDeg, pitchDeg) -- turned `yaw` about up, then `pitch` about its own x
  local y, p = math.rad(yawDeg) / 2, math.rad(pitchDeg) / 2
  local cy, sy, cp, sp = math.cos(y), math.sin(y), math.cos(p), math.sin(p)
  return { x = cy * sp, y = sy * cp, z = -sy * sp, w = cy * cp }
end
local function rampDown()
  for _, b in ipairs(pk.ramp or {}) do physics.remove(b) end
  pk.ramp = nil
end
local function rampLay()
  local R = P.ramp or {}
  local st = pk.id and vehicle.state(pk.id)
  if not (st and st.pos) or pk.ramp then return false end
  local r = math.rad(st.yaw or 0)
  local fwd = Vec(math.sin(r), 0, math.cos(r))
  local tail = st.pos + fwd * (P.rear or -2.6)
  local hit = physics.raycast(tail - fwd * 1.5 + Vec(0, 3, 0), Vec(0, -1, 0), 8)
  local ground = hit and hit.pos.y or st.pos.y
  local top = st.pos.y + (P.bedFloor or 0.9) + (P.bedWall or 0.4) + (R.over or 0.02) -- just over the tailgate
  local rise = top - ground
  local len = rise / (R.slope or 0.42)
  local width = R.width or 1.2
  local mid = tail - fwd * (len / 2 + (R.gap or 0.05))
  local list = {}
  list[#list + 1] = physics.wedge { pos = Vec(mid.x, ground + rise / 2, mid.z), size = Vec(width, rise, len), yaw = st.yaw or 0,
                                    static = true, visible = false, friction = 0.9 }
  local slant = math.sqrt(len * len + rise * rise)
  local q = quatYawPitch(st.yaw or 0, -math.deg(math.atan(rise, len)))
  local acrossV = Vec(math.cos(r), 0, -math.sin(r))
  local normal = (Vec(0, len, 0) - fwd * rise) * (1 / slant)
  for _, side in ipairs({ -1, 1 }) do
    local c = Vec(mid.x, ground + rise / 2, mid.z) + acrossV * (side * (width / 2 - (R.plank or 0.3) / 2)) - normal * 0.025
    list[#list + 1] = physics.box { pos = c, size = Vec(R.plank or 0.3, 0.05, slant), quat = q, static = true,
                                    color = Vec(0.42, 0.33, 0.24), friction = 0.9 }
  end
  pk.ramp = list
  print(("pickup.lua: the ramp is down (%.2f m up to the tailgate over %.2f m)"):format(rise, len))
  return true
end
shared.pickup.rampLay, shared.pickup.rampDown = rampLay, rampDown
shared.pickup.ramp = function() return pk.ramp ~= nil end

-- Get in / out (E). The driver's door is beside the cab, on the left.
local since = 0
-- Its load limit (G311, Kees 2026-12-06 15:43: "pickup about 500 kg, a full truck pays out"): over capacity kg in the
-- bed it will not drive; the sign and the door say how much to take off.
local function over()
  local _, kg = inBed()
  return kg - (P.capacity or 500), kg
end
shared.pickup.over = over
shared.pickup.getIn = function(opts)
  if not pk.id then return false, "no pickup" end
  local extra = over()
  if extra > 0 then return false, ("too heavy: take %.0f kg off"):format(extra) end
  -- the aanhanger behind it over its own limit (trailer.lua)
  if shared.trailer and shared.trailer.over then return false, ("the aanhanger is too heavy: take %.0f kg off"):format(shared.trailer.over) end
  if carry and carry.held and carry.held() then carry.drop() end
  rampDown() -- the planks go back in the bed before you drive off
  vehicle.drive(pk.id, { throttle = 0, brake = 0, steer = 0, handBrake = 0 })
  local o = {}
  for k, v in pairs(opts or {}) do o[k] = v end
  o.camera = o.camera or P.camera
  if TRUCK_CB and o.drive == nil then o.drive = false; pk.cbDrive = true else pk.cbDrive = false end -- (this script drives: below)
  local ok, why = player.ride(pk.id, o)
  if ok then
    since = khy.time()
    local taken, kg = shared.loadBed(pk.id, (inBed()))
    if taken > 0 then print(("pickup.lua: %d pieces, %.0f kg ride in the bed as one load"):format(taken, kg)) end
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
  vehicle.drive(pk.id, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- parked where you left it
  local loose = shared.unloadBed(pk.id)
  if loose > 0 then print(("pickup.lua: the load in the bed is loose again (%d pieces)"):format(loose)) end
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

-- The point of the pickup's box (halfWidth either side, rear to front along it, the ground to its roof) nearest to you,
-- and how far you are from it (flat).
local function nearestOn(st, fwd, left)
  local me = player.position()
  local d = me - st.pos
  local x = math.max(-(P.halfWidth or 1.05), math.min(P.halfWidth or 1.05, d:dot(left)))
  local z = math.max(P.rear or -3.3, math.min(P.front or 2.2, d:dot(fwd)))
  local at = st.pos + left * x + fwd * z + Vec(0, 1.0, 0)
  return at, Vec(me.x - at.x, 0, me.z - at.z):length()
end
-- the camera looks its way (within B.yard.pickup.lookDeg degrees, 60)
local function lookedAt(at)
  local eye, look = camera.position(), camera.forward()
  local to = at - eye
  local len = to:length()
  if len < 0.5 then return true end
  return look:dot(to * (1 / len)) >= math.cos(math.rad(P.lookDeg or 60))
end
-- the barrow lying in the bed while it is stowed (drawn only: it is no body there)
local function stowedDraw(st, fwd)
  if not st then
    if pk.barrowInst then models.remove(pk.barrowInst); pk.barrowInst = nil end
    return
  end
  if not pk.barrow then return end
  if not pk.barrowInst then
    local path = pk.barrow.model and A and A.path(pk.barrow.model)
    local m = path and models.load(path)
    if m then pk.barrowInst = models.spawn(m, { pos = st.pos, yaw = st.yaw or 0, group = "site" }) end
  end
  if pk.barrowInst then
    local at = st.pos + fwd * ((P.rear or -3.3) + (P.bed or 2.2) * 0.5) + Vec(0, (P.bedFloor or 0.95), 0)
    models.move(pk.barrowInst, at, (st.yaw or 0) + 180)
  end
end
-- CB's truck controls (vehicles.lua there): the triggers read on their own, so a trigger let go lets go
local function pedal(a)
  local ok, v = pcall(input.value, a, "pad")
  v = ok and tonumber(v) or 0
  return v >= 0.06 and v or 0
end
local function cbDrive(st)
  local mx, my = input.axis("move")
  local gas = math.max(pedal("fire"), math.max(0, my or 0))
  local back = math.max(pedal("aim"), math.max(0, -(my or 0)))
  local speed = st.speed or 0
  local throttle, brake = gas, 0
  if back > 0.05 then
    if speed > 0.8 then throttle, brake = 0, back else throttle = -back end -- moving on: brake; stopped: reverse
  end
  vehicle.drive(pk.id, { throttle = throttle, brake = brake, steer = mx or 0, handBrake = input.held("jump") and 1 or 0 })
end
-- Turned over (on its side or roof, B.yard.pickup.flipS s, slow): back on its wheels where it is, facing the same way
local function flipped(st, dt)
  local up = st.up
  if not up or up.y > 0.35 or math.abs(st.speed or 0) > 1.5 then pk.flipT = 0 return end
  pk.flipT = (pk.flipT or 0) + (dt or 0.016)
  if pk.flipT >= (P.flipS or 2.0) then
    pk.flipT = 0
    -- the ground under it: the last spot it stood on its wheels when near (a ray down from over it hits its own body
    -- first), else the terrain's height there
    local safe = pk.safe and (Vec(pk.safe.pos.x - st.pos.x, 0, pk.safe.pos.z - st.pos.z)):length() < 8 and pk.safe
    if safe then
      vehicle.reset(pk.id, safe.pos + Vec(0, 0.4, 0), st.yaw)
    else
      local ok, h = pcall(function() return terrain and terrain.height and terrain.height(st.pos.x, st.pos.z) end)
      vehicle.reset(pk.id, Vec(st.pos.x, (ok and h or st.pos.y) + 0.8, st.pos.z), st.yaw)
    end
    print("pickup.lua: the pickup was on its side: set back on its wheels")
  end
end

hook.Add("Think", "pickup", function(dt)
  if not pk.id then return end
  local st = vehicle.state(pk.id)
  if not (st and st.pos) then return end
  -- Fell off it all the same (over the verge's edge): back where it last stood on the ground
  local v = Y.verge
  if v and st.pos.y < (v.top or -0.35) - (v.fallBack or 15) then
    local hp, hy = home()
    vehicle.reset(pk.id, pk.safe and pk.safe.pos or hp, pk.safe and pk.safe.yaw or hy)
    print("pickup.lua: the pickup fell off the edge: back on the ground")
    return
  elseif (st.wheelsOnGround or 0) >= 4 then
    pk.safe = { pos = st.pos, yaw = st.yaw }
  end
  local r = math.rad(st.yaw or 0)
  local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  if pk.sign and sign then
    local extra, kg = over()
    kg = kg + (st.load or 0) -- G449: what rides as one load is not lying loose in the bed
    sign.move(pk.sign, st.pos + Vec(0, 2.8, 0))
    sign.text(pk.sign, "Your pickup", ("load %.0f / %d kg%s%s"):format(kg, P.capacity or 500,
      extra > 0 and (": too heavy, take %.0f kg off"):format(extra) or shared.pickup.riding() and "" or ": " .. useKey() .. (TRUCK_CB and " by it to drive" or " at the door to drive"),
      shared.care and shared.care.line and shared.care.line(pk.id) or ""))
  end
  shared.parkWhenStill(pk.id, shared.pickup.riding(), pk)
  if TRUCK_CB then flipped(st, dt) end
  if shared.pickup.riding() then
    if pk.cbDrive then cbDrive(st) end
    if khy.time() - since > 0.3 and input.pressed("interact") then shared.pickup.getOut() end
    return
  end
  if shared.interact and TRUCK_CB then
    stowedDraw(st, fwd)
    local near, d = nearestOn(st, fwd, left)
    local looking = near and lookedAt(near)
    pk.stowNear = false
    if shared.pushingCart and shared.pushingCart() then
      -- the barrow in your hands: into the bed
      if pk.barrow == nil and looking and d <= (P.reach or 1.5) then
        pk.stowNear = true
        shared.interact.offer("pickup.stow", near, (P.reach or 1.5) + 0.5, "Put the barrow in the bed")
        if shared.interact.pressed("pickup.stow") and shared.barrowStow then
          pk.barrow = shared.barrowStow()
          print("pickup.lua: the barrow goes in the bed")
        end
      end
      return
    end
    local extra = over()
    if near and looking and d <= (P.reach or 1.5) then
      shared.interact.offer("pickup.drive", near, (P.reach or 1.5) + 0.5, extra > 0 and ("Too heavy to drive: take %.0f kg off"):format(extra) or "Drive the pickup")
      if shared.interact.pressed("pickup.drive") then shared.pickup.getIn() end
    end
    if pk.barrow and not (shared.carrying and shared.carrying()) then
      local bedMid = st.pos + fwd * ((P.rear or -3.3) + (P.bed or 2.2) * 0.5) + Vec(0, (P.bedFloor or 0.95) + 0.4, 0)
      shared.interact.offer("pickup.unstow", bedMid, 2.6, "Take the barrow")
      if shared.interact.pressed("pickup.unstow") and shared.barrowUnstow then
        local me, f = player.position(), player.facing()
        f = Vec(f.x, 0, f.z):normalized()
        if shared.barrowUnstow(pk.barrow, me + f * 1.25, math.deg(math.atan(f.x, f.z))) then
          pk.barrow = nil
          stowedDraw(nil)
          print("pickup.lua: the barrow comes out of the bed into your hands")
        end
      end
    end
    return
  end
  if shared.interact then
    local door = st.pos + left * ((P.halfWidth or 0.9) + 0.5) + fwd * (P.door or 0.6) + Vec(0, 1, 0)
    local extra = over()
    shared.interact.offer("pickup.drive", door, 2.4, extra > 0 and ("Too heavy to drive: take %.0f kg off"):format(extra) or "Drive the pickup")
    if shared.interact.pressed("pickup.drive") then shared.pickup.getIn() end
    -- the ramp at the tailgate, while it stands still
    -- (Not with the aanhanger's drawbar there, hitched or just unhitched: its E won over "Pick up the drawbar" at the
    -- same spot, trailer_drag n135; the ramp can't go down onto a drawbar anyway.)
    local back = st.pos + fwd * ((P.rear or -2.6) - 0.6) + Vec(0, 1, 0)
    local tid = shared.trailer and shared.trailer.id and shared.trailer.id()
    local tst = tid and vehicle.state(tid)
    local drawbar = tst and tst.pos and (Vec(tst.pos.x - back.x, 0, tst.pos.z - back.z)):length() < 1.6
    if math.abs(st.speed or 0) < 0.5 and (pk.ramp or not drawbar) then
      shared.interact.offer("pickup.ramp", back, 2.2, pk.ramp and "Take the ramp up" or "Lay the ramp")
      if shared.interact.pressed("pickup.ramp") then if pk.ramp then rampDown() else rampLay() end end
    end
  end
end)
