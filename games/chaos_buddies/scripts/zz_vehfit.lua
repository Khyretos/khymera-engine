-- zz_vehfit.lua (G669, Kees 13 Dec: "taking a picture of each perspective of the vehicle with the character in it, to see
-- where he's misaligning"): each vehicle in turn is spawned beside the player, the player sits in it, and five views are
-- held (front, side, back, top, cockpit) with a shot of each (KHY_SHOTS by frame, below); vehicle.riderFit says which
-- parts of the seated body are through the shell and how deep. Logs one "VFIT" line per vehicle and "VFITP" per part.
-- KHY_OPTION_VEHFIT=1 runs it; KHY_OPTION_VEHFIT_LIST="a,b" picks the models (pack paths or .obj); a model that is not
-- installed is skipped (logged). KHY_OPTION_VEHFIT_AT="x,y,z": where the player stands first (an open spot); without it
-- the nearest 16 x 16 m of open ground is found (G750, "VFITSPOT" line) and every vehicle goes there. Each vehicle takes STEP frames from frame START: spawn, sit at +30, views at +60, +75,
-- +90, +105, +120 (shot on the last frame of each view: +74, +89, +104, +119, +134), off and removed at +140.
if khy.option("vehfit") ~= "1" then return end
local START, STEP = 40, 150
local list = {}
for name in string.gmatch(khy.option("vehfit_list") or "", "[^,]+") do list[#list + 1] = name end
if #list == 0 then
  list = { "POLYGON_Construction/SK_Veh_Pickup_01", "POLYGON_Street_Racer/SM_Veh_Motorbike_01", "SM_Veh_Loader_01",
           "SM_Veh_Truck_01", "SM_Veh_Pickup_Light_01", "SM_Veh_Bulldozer_01", "SM_Veh_Excavator_01", "SM_Veh_Convertable_01",
           "SM_Veh_Bus_01", "SM_Veh_SchoolBus_01", "SM_Veh_Firetruck_01", "models/pickup_standin.obj", "models/motorbike_standin.obj" }
end
local views = { "front", "side", "back", "top", "cockpit" }
local frame, cur, idx, base = 0, nil, 0, nil
local shots = {}
for i = 1, #list do
  for k = 1, #views do shots[#shots + 1] = START + (i - 1) * STEP + 60 + k * 15 - 1 end
end
print("VFITSHOTS " .. table.concat(shots, " "))

local function hold(view, s)
  local p, f, r, u = s.pos, s.forward, s.right, s.up
  local eye, look
  if view == "front" then eye, look = p + f * 5 + u * 1.4, p + u * 0.8
  elseif view == "side" then eye, look = p - r * 5 + u * 1.2, p + u * 0.8 -- the driver's side (left, +X is left)
  elseif view == "back" then eye, look = p - f * 5 + u * 1.6, p + u * 0.8
  elseif view == "top" then eye, look = p + u * 6 + f * 0.05, p
  else -- cockpit: from beside the seat, at the head, looking across the body
    local seat = s.seat or p
    eye, look = seat + r * 0.9 + u * 0.9 + f * 0.6, seat + u * 0.3
  end
  camera.hold(eye, look, { fov = view == "cockpit" and 70 or 50, blend = 0 })
end

-- G750 (BUILD e9955afe5: the truck stood partly inside the yard wall and a brick wall cut through the pickup's side
-- view): without KHY_OPTION_VEHFIT_AT the vehicles go on the nearest open ground: a 16 x 16 m square with bare ground
-- under 25 points (no roof, wall or prop: the ray from 30 m up meets the floor) and no wall across it at 0.5, 1.5 and
-- 3 m (rays along its edges and middles), so every view (5-6 m out) sees only the vehicle
local HALF = 8
local function bare(c)
  for a = -HALF, HALF, HALF / 2 do
    for b = -HALF, HALF, HALF / 2 do
      local hit = physics.raycast(Vec(c.x + a, 30, c.z + b), Vec(0, -1, 0), 40)
      if not (hit and hit.pos and math.abs(hit.pos.y - c.y) < 0.4) then return false end
    end
  end
  for _, y in ipairs({ 0.5, 1.5, 3.0 }) do
    for _, o in ipairs({ -HALF, 0, HALF }) do
      if physics.raycast(Vec(c.x - HALF, c.y + y, c.z + o), Vec(1, 0, 0), 2 * HALF) then return false end
      if physics.raycast(Vec(c.x + o, c.y + y, c.z - HALF), Vec(0, 0, 1), 2 * HALF) then return false end
    end
  end
  return true
end
local function openSpot(from)
  local floor = physics.raycast(Vec(from.x, 30, from.z), Vec(0, -1, 0), 40)
  local y = floor and floor.pos and floor.pos.y or from.y
  for r = 0, 80, 6 do
    for k = 0, (r == 0 and 0 or 23) do
      local a = k * math.pi / 12
      local c = Vec(from.x + math.cos(a) * r, y, from.z + math.sin(a) * r)
      if bare(c) then return c end
    end
  end
  return nil
end
local spot = nil

hook.Add("Think", "vehfit", function()
  frame = frame + 1
  if frame < START then return end
  local i = math.floor((frame - START) / STEP) + 1
  local t = (frame - START) % STEP
  if i > #list then
    if t == 0 and i == #list + 1 then print("VFITDONE") end
    return
  end
  if t == 0 then
    -- KHY_OPTION_VEHFIT_AT="x,y,z": an open spot to stand (walls round the start hide the views)
    local x, y, z = string.match(khy.option("vehfit_at") or "", "([-%d.]+),([-%d.]+),([-%d.]+)")
    if x and i == 1 then player.teleport(Vec(tonumber(x), tonumber(y), tonumber(z))) end
    if not x and i == 1 then
      spot = openSpot(player.position())
      print(spot and string.format("VFITSPOT open ground %d x %d m at %.1f %.1f %.1f", 2 * HALF, 2 * HALF, spot.x, spot.y, spot.z)
        or "VFITSPOT no open ground found: in front of you as before")
    end
    base = player.position()
    local name = list[i]
    local ok = models.load(name)
    if not ok then print("VFITSKIP " .. name .. " (not installed)"); cur = nil; return end
    local f = player.facing()
    local at = spot or (base + Vec(f.x, 0, f.z):normalized() * 6)
    if spot then player.teleport(spot + Vec(-3, 0, 0), Vec(1, 0, 0)) end -- beside it, off its footprint
    local id, why = vehicle.spawn(name, at + Vec(0, 0.4, 0), { yaw = 0 })
    if not id then print("VFITSKIP " .. name .. " " .. tostring(why)); cur = nil; return end
    cur = { id = id, name = name }
  end
  if not cur then return end
  if t == 30 then
    local ok, why = player.ride(cur.id, { drive = false })
    if not ok then print("VFITSKIP " .. cur.name .. " ride: " .. tostring(why)) end
  end
  if t >= 60 and t < 135 then
    local k = math.floor((t - 60) / 15) + 1
    local s = vehicle.state(cur.id)
    if s then hold(views[k], s) end
    if t == 60 then
      local body = player.rideBody and player.rideBody()
      if body then
        local fit = vehicle.riderFit(cur.id, body)
        print(string.format("VFIT %s fits %s worst %.3f checked %d parts %d", cur.name, tostring(fit.fits), fit.worst, fit.checked, #fit.parts))
        for _, p in ipairs(fit.parts) do
          print(string.format("VFITP %s %s depth %.3f bone %s count %d at %.2f %.2f %.2f", cur.name, p.part, p.depth, p.bone, p.count, p.pos.x, p.pos.y, p.pos.z))
        end
      else
        print("VFIT " .. cur.name .. " no seated body")
      end
    end
  end
  if t == 140 then
    camera.release()
    player.ride()
    vehicle.remove(cur.id)
    cur = nil
  end
end)
