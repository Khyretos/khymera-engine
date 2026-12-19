-- zz_trucktown.lua: KHY_OPTION_PROOF=trucktown, a real town lamp post (BUILD 16 Dec r4: the truck check's floor has
-- none). Not part of the game. The pickup dropped for red is put on a street 10 m before one of town.lua's lamp posts
-- (shared.cb.knockables, kind "lamp"), driven at it at full gas along the pavement, and braked once it is down.
-- Lines start "town check:": which lamp, the model the town uses (the pack's SM_Prop_LampPost_01 or the stand-in, see
-- town.lua's own line), the hit, the dents and health. Shots: "shot lamp_before", "lamp_hit", "lamp_after".
-- KHY_OPTION_KNOCK=0 (the lamps stay up: a solid post) / KHY_OPTION_VEHICLE_DENTS=0: the befores. The town needs
-- KHY_OPTION_LEVEL=ring (BUILD 16 Dec r5: without it no town, 0 lamp posts). A "town f" line every frame of the run:
-- speed, the distance from the bumper to the post, whether player 1 rides it.
if khy.option("proof") ~= "trucktown" then return end
shared.cb = shared.cb or {}
local KEY = khy.option("truck_key") or "pickup_truck"
local items = shared.cb.file and shared.cb.file("items")
local it = items and items[KEY]
if not (it and shared.cb.dropVehicle and vehicle) then print("zz_trucktown.lua: needs vehicles.lua and items." .. KEY); return end

local function say(fmt, ...) print("town check: " .. string.format(fmt, ...)) end
local frame, T0, v, id, dropped = 0, nil, nil, nil, false
local lamp, downAt, brakeTill, reported, gasTill, gasFrame, retries = nil, nil, nil, false, nil, nil, 0
local place -- (below)
local function shot(name) say("shot %s at %.2f s, frame %d", name, khy.time() - (T0 or 0), frame) end
-- from 3 m over the pavement down (r2 cast from 30 m: a sign, a light or a roof edge over the street can be "ground")
local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, p.y + 3, p.z), Vec(0, -1, 0), 10)
  return hit and hit.pos and hit.pos.y or p.y
end

-- a lamp with 10 m of clear pavement before it, along its street (either way)
local tried = {}
local function pick()
  local hw = it.half_width_m or 1
  for _, e in ipairs(shared.cb.knockables or {}) do
    if e.kind == "lamp" and not e.down and e.foot and not tried[e] then
      local r = math.rad(e.yaw or 0)
      local toStreet = Vec(math.sin(r), 0, math.cos(r))
      local along = Vec(-toStreet.z, 0, toStreet.x)
      for _, way in ipairs({ along, -along }) do
        -- the truck's middle 0.5 m out toward the street, so the post meets its bumper inside its width
        local start = e.foot + toStreet * math.min(0.5, hw * 0.5) - way * 10
        start = Vec(start.x, groundUnder(start), start.z)
        local hit = physics.raycast(start + Vec(0, 1.0, 0), way, 9.0)
        local hitSide = physics.raycast(start + Vec(0, 1.0, 0) + toStreet * (hw * 0.9), way, 9.0)
        local hitOther = physics.raycast(start + Vec(0, 1.0, 0) - toStreet * (hw * 0.9), way, 9.0)
        if not (hit or hitSide or hitOther) then return e, start, way end
      end
    end
  end
  return nil
end

-- the truck 10 m before the next lamp post not tried yet, awake (BUILD r5: it sat at 0 m/s on full gas)
place = function()
  local start, way
  lamp, start, way = pick()
  if not lamp then say("no lamp post with 10 m of clear pavement before it: FAIL"); say("done"); return false end
  tried[lamp] = true
  vehicle.reset(id, start + Vec(0, 0.6, 0), math.deg(math.atan(way.x, way.z)))
  if vehicle.park then pcall(vehicle.park, id, false) end
  say("the lamp at %.1f %.1f %.1f; the %s 10 m before it at ground %.2f, facing it", lamp.foot.x, lamp.foot.y, lamp.foot.z, KEY, start.y)
  return true
end

hook.Add("CbVehicleLanded", "cb.trucktown", function(team, key, vid)
  if T0 or team ~= "red" or key ~= KEY then return end
  for _, rec in ipairs(shared.cb.vehicles or {}) do if rec.id == vid then v = rec end end
  id, T0 = vid, khy.time()
  local n = 0
  for _, e in ipairs(shared.cb.knockables or {}) do if e.kind == "lamp" then n = n + 1 end end
  say("%d lamp posts in the town knock over", n)
  place()
end)

local steps = {
  { t = 1.0, fn = function() if v and shared.cb.rideVehicle then shared.cb.rideVehicle(v) end end },
  { t = 1.5, fn = function()
    local mine = shared.cb.myVehicle and shared.cb.myVehicle("p1")
    say("player 1 rides it: %s", tostring(mine ~= nil and mine == v))
  end },
  { t = 1.8, fn = function() shot("lamp_before") end },
  -- full gas from this script, every frame (it runs after vehicles.lua, so this is what the truck gets: BUILD r5 saw
  -- it never set off on the ride's own pedals)
  { t = 2.0, fn = function() gasTill = khy.time() + 4 end },
}
local nextStep = 1

hook.Add("Think", "cb.trucktown", function()
  frame = frame + 1
  if not T0 then
    local base = shared.cb.bases and shared.cb.bases.red
    if not dropped and frame >= 30 and base and base.pad and base.gate then
      dropped = true
      shared.cb.dropVehicle("red", KEY, base.pad.centre)
      say("dropping a %s for red", KEY)
    end
    return
  end
  if not lamp then return end
  local now = khy.time() - T0
  while steps[nextStep] and now >= steps[nextStep].t do steps[nextStep].fn(); nextStep = nextStep + 1 end
  local ok, s = pcall(vehicle.state, id)
  if gasTill and khy.time() < gasTill and not downAt then
    if not gasFrame then
      gasFrame = frame
      if vehicle.park then pcall(vehicle.park, id, false) end
      say("first full-gas frame %d: parked %s, wheels on the ground %s, at y %.2f", frame, tostring(ok and s and s.parked),
        tostring(ok and s and s.wheelsOnGround), ok and s and s.pos and s.pos.y or -1)
    end
    vehicle.drive(id, { throttle = 1, brake = 0, steer = 0, handBrake = 0 })
    -- stuck a second on full gas: say why, then the next lamp (up to 3)
    if ok and s and khy.time() - gasTill > -3 and math.abs(s.speed or 0) < 0.2 and retries < 3 then
      retries = retries + 1
      say("STUCK on full gas: speed %.2f, parked %s, wheels on the ground %s, y %.2f; the next lamp (%d)", s.speed or 0,
        tostring(s.parked), tostring(s.wheelsOnGround), s.pos.y, retries)
      if place() then gasTill, gasFrame = khy.time() + 4, nil end
    end
  end
  if ok and s and s.pos and now >= 1.8 and not reported and lamp then
    local hl = it.half_length_m or 2.7
    local f = s.forward or Vec(0, 0, 1)
    local toPost = lamp.foot - s.pos
    print(string.format("town f %d t %.2f speed %.2f bumper-to-post %.2f across %.2f y %.2f wheels %s parked %s riding %s%s", frame, now, s.speed or 0,
      toPost:dot(f) - hl, toPost:dot(s.right or Vec(1, 0, 0)), s.pos.y, tostring(s.wheelsOnGround), tostring(s.parked), tostring(shared.cb.myVehicle and shared.cb.myVehicle("p1") ~= nil),
      lamp.down and " DOWN" or ""))
  end
  if not lamp then return end
  if lamp.down and not downAt then
    downAt = khy.time()
    gasTill = nil
    brakeTill = downAt + 2
    say("the lamp post goes over at %.1f m/s", ok and s and math.abs(s.speed or 0) or -1)
    shot("lamp_hit")
  end
  if brakeTill and khy.time() < brakeTill then vehicle.drive(id, { throttle = 0, brake = 1, steer = 0 }) end
  if downAt and khy.time() - downAt >= 1.2 and not lamp.shotAfter then lamp.shotAfter = true; shot("lamp_after") end
  if not reported and lamp and (now >= 8 + retries * 4 or (downAt and khy.time() - downAt >= 2.5)) then
    reported = true
    shared.cb.autoDrive = nil
    local d = vehicle.damage and vehicle.damage(id) or nil
    say("lamp: %s; truck dents %s, health %s", lamp.down and "knocked over (PASS)" or "STILL STANDING (FAIL)",
      d and tostring(d.dents) or "?", d and string.format("%.2f", d.health or -1) or "?")
    say("done")
  end
end)
print("zz_trucktown.lua: a real town lamp post (KHY_OPTION_PROOF=trucktown)")
