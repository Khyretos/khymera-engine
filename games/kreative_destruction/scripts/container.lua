-- container.lua: the container (hook-lift) truck (G436, LIST 13 Dec: "an unlock after about 20-50 pickup hauls. It
-- carries 1-2 t and has its own ramp so the wheelbarrow rolls in; unload at the yard").
-- Hauls: each pickup load paid out at the yard's bins (yard.lua "YardPaid"; payouts closer than B.containerTruck.gap s
-- are one load) counts in S.hauls (saved). Until B.containerTruck.hauls, the yard's computer shows the truck as a dark
-- silhouette with no price and "Locked: N more hauls" (certificates.lua), and yard.bringOut won't sell it.
-- Bought, it drives through fleet.lua. Standing still, E at its back lays the ramp (planks up to the container's floor:
-- push the barrow up it) or takes it up; it won't drive over its capacity (the yard catalogue's, kg). At the yard, E
-- "Unload" puts the container's load down behind the ramp, and its sign says the kg.
-- What you can edit: B.containerTruck (hauls, gap, ramp, dump, reach) and the container's size in
-- B.certificates.vehicles["Container truck"] (00_balance.lua); its price in B.vehicles. KHY_OPTION_HAULS=n starts with n
-- hauls (tests, proof).

local B, S = shared.balance, shared.state
local T = B.containerTruck or {}
local KIND = T.kind or "Container truck"
local D = (B.certificates or {}).vehicles and B.certificates.vehicles[KIND] or {}

shared.hauls = {
  -- hauls still to do before `kind` unlocks (0: open)
  left = function(kind)
    if kind ~= KIND then return 0 end
    return math.max(0, (T.hauls or 20) - (S.hauls or 0))
  end,
  count = function() return S.hauls or 0 end,
}
local lastPaid = -math.huge
hook.Add("YardPaid", "container.hauls", function(_, kg)
  if (kg or 0) <= 0 then return end
  local now = khy.time()
  if now - lastPaid > (T.gap or 90) then
    S.hauls = (S.hauls or 0) + 1
    print(("container.lua: haul %d to the yard (%s at %d)"):format(S.hauls, KIND, T.hauls or 20))
    if S.hauls == (T.hauls or 20) and callout and callout.show and shared.yard and shared.yard.computerAt then
      local at = shared.yard.computerAt()
      if at then callout.show("container.unlock", { pos = at + Vec(0, 2.2, 0), name = "New at the computer", label = "yard",
                                                   detail = "the " .. KIND:lower() .. ": get its certificate" }) end
    end
  end
  lastPaid = now
end)
hook.Add("Init", "container.option", function()
  local n = tonumber(khy.option("hauls") or "")
  if n then S.hauls = n; print(("container.lua: starting with %d hauls (KHY_OPTION_HAULS)"):format(n)) end
end)

local function truck()
  local f = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
  local st = f and vehicle.state(f.id)
  if st and st.pos then return f, st end
end
local function vecs(st)
  local r = math.rad(st.yaw or 0)
  return Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r)), r
end
local function toLocal(st, p)
  local r = math.rad(st.yaw or 0)
  local d = p - st.pos
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end
local REAR, LEN, FLOOR = D.rear or -3.9, D.bed or 4.2, D.bedFloor or 1.15
-- G672: the truck's own engine ramp (vehicle.spawn ramp, vehicle.ramp) in place of the planks, when B.containerTruck.ramp.engine
-- or KHY_OPTION_TRUCK_RAMP=engine says so; fleet.lua hands shared.fleetRamps[kind] to vehicle.spawn (not written into
-- D: that is data/certificates.json's table, which data.load fills again when the file changes)
local ENGINE_RAMP = (T.ramp or {}).engine == true
if khy.option("truck_ramp") == "engine" then ENGINE_RAMP = true elseif khy.option("truck_ramp") == "planks" then ENGINE_RAMP = false end
shared.fleetRamps = shared.fleetRamps or {}
shared.fleetRamps[KIND] = ENGINE_RAMP and { length = (T.ramp or {}).engineLength or 3.4, width = (T.ramp or {}).width or 1.4 } or nil
-- what lies in the container: the pieces, kg
local function inside(st)
  if not carry then return {}, 0 end
  local reach = LEN + 3
  local list, kg = {}, 0
  for _, p in ipairs(carry.inside(st.pos - Vec(reach, 1, reach), st.pos + Vec(reach, 5, reach))) do
    local l = toLocal(st, p.pos)
    if math.abs(l.x) < (D.halfWidth or 1.1) and l.z >= REAR + 0.15 and l.z <= REAR + LEN and l.y > FLOOR - 0.3
       and l.y < FLOOR + (D.bedWall or 1.2) + 1 then
      list[#list + 1] = p
      kg = kg + p.mass
    end
  end
  return list, kg
end
local function capacity()
  for _, e in ipairs(shared.yard and shared.yard.catalogue or {}) do
    if e.kind == KIND then return tonumber(e.capacity) or 1800 end
  end
  return 1800
end
shared.container = { load = function() local _, st = truck(); if st then return inside(st) end return {}, 0 end, capacity = capacity }

-- ---- the ramp: planks from the ground up to the container's floor, behind it
local ramp
local function quatYawPitch(yawDeg, pitchDeg)
  local y, p = math.rad(yawDeg) / 2, math.rad(pitchDeg) / 2
  local cy, sy, cp, sp = math.cos(y), math.sin(y), math.cos(p), math.sin(p)
  return { x = cy * sp, y = sy * cp, z = -sy * sp, w = cy * cp }
end
local function rampUp()
  if ramp and ramp.engine then vehicle.ramp(ramp.engine, false) end
  for _, b in ipairs(ramp or {}) do physics.remove(b) end
  ramp = nil
end
local function rampLay(st)
  if ramp then return false end
  local R = T.ramp or {}
  local fwd, across = vecs(st)
  if ENGINE_RAMP then
    local f = truck()
    if not f then return false end
    local t, why = vehicle.ramp(f.id, true)
    if not t then print("container.lua: the truck's ramp won't come down: " .. tostring(why)); return false end
    local tail = st.pos + fwd * REAR
    ramp = { engine = f.id, foot = tail - fwd * (R.engineLength or 3.4) }
    print(("container.lua: the truck's own ramp is coming down (%.1f m, onto the container's floor)"):format(R.engineLength or 3.4))
    return true
  end
  local tail = st.pos + fwd * REAR
  local hit = physics.raycast(tail - fwd * 1.5 + Vec(0, 3, 0), Vec(0, -1, 0), 8)
  local ground = hit and hit.pos.y or st.pos.y
  local rise = st.pos.y + FLOOR + (R.toTop ~= false and (D.bedWall or 0.7) or 0) + (R.over or 0.02) - ground
  local len = rise / (R.slope or 0.36)
  local width = R.width or 1.4
  local mid = tail - fwd * (len / 2 + (R.gap or 0.05))
  local centre = Vec(mid.x, ground + rise / 2, mid.z)
  local list = { physics.wedge { pos = centre, size = Vec(width, rise, len), yaw = st.yaw or 0, static = true, visible = false,
                                 friction = 0.9 } }
  local slant = math.sqrt(len * len + rise * rise)
  local q = quatYawPitch(st.yaw or 0, -math.deg(math.atan(rise, len)))
  local normal = (Vec(0, len, 0) - fwd * rise) * (1 / slant)
  for _, side in ipairs({ -1, 1 }) do
    local c = centre + across * (side * (width / 2 - (R.plank or 0.42) / 2)) - normal * 0.025
    list[#list + 1] = physics.box { pos = c, size = Vec(R.plank or 0.42, 0.05, slant), quat = q, static = true,
                                    color = Vec(0.42, 0.43, 0.45), friction = 0.9 }
  end
  -- the lip (as the skip ramp's, wheelbarrow.lua): boards from the ramp's top on over the tailgate, `lip` m in, so the
  -- barrow's wheel stops over the container and what the tray tips falls in, not down the tailgate's outside (BUILD on
  -- 2059f887c: one board of three landed outside). Its underside on the ramp's top, 2 cm (`over`) clear of the tailgate.
  local lip = R.lip or 0.4
  if lip > 0 and R.toTop ~= false then
    local lipMid = tail + fwd * ((lip - (R.gap or 0.05)) / 2)
    list[#list + 1] = physics.box { pos = Vec(lipMid.x, ground + rise + 0.025, lipMid.z), size = Vec(width, 0.05, lip + (R.gap or 0.05)),
                                    yaw = st.yaw or 0, static = true, color = Vec(0.42, 0.43, 0.45), friction = 0.9 }
  end
  ramp = list
  ramp.foot = tail - fwd * (len + (R.gap or 0.05))
  print(("container.lua: the ramp is down (%.2f m up to the container's %s over %.2f m)"):format(rise, R.toTop ~= false and "tailgate" or "floor", len))
  return true
end

-- ---- unload at the yard: the load goes down in rows behind the ramp's foot
local function atYard(st)
  local y = shared.yard
  local c = y and y.computerAt and y.computerAt()
  return y and (y.here or (c and (st.pos - c):length() < (T.yardReach or 80)))
end
local function unload(st)
  local list, kg = inside(st)
  if #list == 0 then return 0, 0 end
  if carry.held and carry.held() then carry.drop() end
  local fwd, across = vecs(st)
  local base = (ramp and ramp.foot or st.pos + fwd * REAR) - fwd * (T.dump or 2.0)
  local n, put = 0, 0
  for _, p in ipairs(list) do
    local row, col = n // 4, n % 4
    local at = base - fwd * (row * 0.9) + across * ((col - 1.5) * 0.8)
    local hit = physics.raycast(at + Vec(0, 4, 0), Vec(0, -1, 0), 10)
    if carry.pickUp(p.body) and carry.place((hit and hit.pos or at) + Vec(0, 0.4, 0)) then put = put + 1 end
    n = n + 1
  end
  print(("container.lua: unloaded %d pieces, %.0f kg at the yard"):format(put, kg))
  if callout and callout.show then
    callout.show("container.unload", { pos = base + Vec(0, 2.2, 0), name = ("%.0f kg"):format(kg), label = "container",
                                       detail = "unloaded: sort it into the bins" })
  end
  hook.Run("ContainerUnloaded", put, kg)
  return put, kg
end
shared.container.unload = function() local _, st = truck(); if st then return unload(st) end return 0, 0 end
shared.container.rampLay = function() local _, st = truck(); if st then return rampLay(st) end return false end
shared.container.rampUp = rampUp
shared.container.ramp = function() return ramp ~= nil end
shared.container.rampFoot = function() return ramp and ramp.foot end -- tests

-- fleet.lua asks before you drive it (guard): not over its capacity; the ramp comes up and the load rides along.
-- note: its sign's line while it stands.
shared.fleetHooks = shared.fleetHooks or {}
shared.fleetHooks[KIND] = {
  guard = function(v)
    local st = vehicle.state(v.id)
    if not (st and st.pos) then return true end
    local list, kg = inside(st)
    if kg > capacity() then return false, ("too heavy: take %.0f kg off"):format(kg - capacity()) end
    rampUp()
    if shared.loadBed then shared.loadBed(v.id, list) end
    return true
  end,
  note = function(_, st)
    local _, kg = inside(st)
    return ("%.0f / %d kg in the container"):format(kg, capacity())
  end,
}
hook.Add("FleetRide", "container.ride", function(kind, on)
  if kind ~= KIND or on then return end
  local f = truck()
  if f and shared.unloadBed then shared.unloadBed(f.id) end
end)

hook.Add("Think", "container", function()
  local f, st = truck()
  if not f or not shared.interact or (player.riding and player.riding()) then return end
  if math.abs(st.speed or 0) > 0.5 then return end
  local fwd, across = vecs(st)
  local back = st.pos + fwd * (REAR - 0.6) + Vec(0, 1, 0)
  local list, kg = inside(st)
  shared.interact.offer("container.ramp", back, T.reach or 2.4, ramp and "Take the ramp up" or "Lay the ramp")
  if shared.interact.pressed("container.ramp") then if ramp then rampUp() else rampLay(st) end end
  if #list > 0 and atYard(st) then
    local side = back + across * 1.6
    shared.interact.offer("container.unload", side, T.reach or 2.4, ("Unload the container (%.0f kg)"):format(kg))
    if shared.interact.pressed("container.unload") then unload(st) end
  end
end)
