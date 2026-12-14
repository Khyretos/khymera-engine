-- zz_vehfit.lua (G669, Kees 13 Dec: "taking a picture of each perspective of the vehicle with the character in it, to see
-- where he's misaligning"): each vehicle in turn is spawned beside the player, the player sits in it, and five views are
-- held (front, side, back, top, cockpit) with a shot of each (KHY_SHOTS by frame, below); vehicle.riderFit says which
-- parts of the seated body are through the shell and how deep. Logs one "VFIT" line per vehicle and "VFITP" per part.
-- KHY_OPTION_VEHFIT=1 runs it; KHY_OPTION_VEHFIT_LIST="a,b" picks the models (pack paths or .obj); a model that is not
-- installed is skipped (logged). KHY_OPTION_VEHFIT_AT="x,y,z": where the player stands first (an open spot); without it
-- open ground near the red base's field is found (G750, "VFITSPOT" line) and every vehicle goes there. Each vehicle takes STEP frames from frame START: spawn, sit at +30, views at +60, +75,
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
-- view): without KHY_OPTION_VEHFIT_AT the vehicles go on open ground: a square with flat bare ground under 25 points
-- (no roof, wall or prop: the ray from 30 m up meets the floor within 0.4 m of the square's middle) and no wall across
-- it at 0.5, 1.5 and 3 m (rays along its edges and middles), so every view (5-6 m out) sees only the vehicle.
-- BUILD 8c2c8d126 logged "no open ground found": the floor height came from one ray straight above the player, which
-- meets the player's own body first (about 1.8 m too high, so no square was ever flat), and the rays through the first
-- squares met the player too. Now each square takes its floor from its own middle, rays step past the player's body,
-- the search starts on the red base's field (zz_parked.lua's 24-bike rows stand there) and tries 16 m, then 12 m
-- squares; with none found the vehicles go on that field, never in front of you inside the base.
local HALF = 8
local fails = { flat = 0, wall = 0 }
local function nearMe(pos) -- inside the player's capsule: within 0.6 m of its axis, above the feet (the floor is not it)
  local me = player.position()
  if not (me and pos) then return false end
  return Vec(pos.x - me.x, 0, pos.z - me.z):length() < 0.6 and pos.y > me.y + 0.1 and pos.y < me.y + 2.2
end
local function ray(from, dir, len) -- the first hit that is not the player's own body, or nil
  local d = dir:normalized()
  for _ = 1, 3 do
    local hit = physics.raycast(from, d, len)
    if not (hit and hit.pos) then return nil end
    if not nearMe(hit.pos) then return hit end
    -- past the body: a ray down goes on from just above the feet, a level one 1.2 m past the hit (the capsule is
    -- under 1 m across)
    local gone = d.y < -0.9 and from.y - (player.position().y + 0.05) or (hit.pos - from):length() + 1.2
    from, len = from + d * gone, len - gone
    if len <= 0 then return nil end
  end
  return nil
end
local function floorAt(x, z)
  local hit = ray(Vec(x, 30, z), Vec(0, -1, 0), 40)
  return hit and hit.pos and hit.pos.y or nil
end
local function bare(c)
  for a = -HALF, HALF, HALF / 2 do
    for b = -HALF, HALF, HALF / 2 do
      local y = floorAt(c.x + a, c.z + b)
      if not (y and math.abs(y - c.y) < 0.4) then fails.flat = fails.flat + 1; return false end
    end
  end
  for _, y in ipairs({ 0.5, 1.5, 3.0 }) do
    for _, o in ipairs({ -HALF, 0, HALF }) do
      if ray(Vec(c.x - HALF, c.y + y, c.z + o), Vec(1, 0, 0), 2 * HALF) or ray(Vec(c.x + o, c.y + y, c.z - HALF), Vec(0, 0, 1), 2 * HALF) then
        fails.wall = fails.wall + 1
        return false
      end
    end
  end
  return true
end
local function search(from)
  for r = 0, 80, 4 do
    for k = 0, (r == 0 and 0 or 23) do
      local a = k * math.pi / 12
      local x, z = from.x + math.cos(a) * r, from.z + math.sin(a) * r
      local y = floorAt(x, z)
      if y then
        local c = Vec(x, y, z)
        if bare(c) then return c end
      end
    end
  end
  return nil
end
local function field() -- the red base's field, 26 m out of its gate (zz_parked.lua), or nil
  local b = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not (b and b.gate and b.gate.pos and b.gate.out) then return nil end
  local p = Vec(b.gate.pos.x, 0, b.gate.pos.z) + b.gate.out * 26
  local y = floorAt(p.x, p.z)
  return Vec(p.x, y or b.gate.pos.y or 0, p.z)
end
local function openSpot(from)
  local f = field()
  for _, half in ipairs({ 8, 6 }) do
    HALF = half
    local c = (f and search(f)) or search(from)
    if c then return c, "open ground" end
  end
  if f then return f, "no open square (failed " .. fails.flat .. " flat, " .. fails.wall .. " wall): the red base's field" end
  return nil, "no open square and no red base (failed " .. fails.flat .. " flat, " .. fails.wall .. " wall)"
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
      local what
      spot, what = openSpot(player.position())
      print(spot and string.format("VFITSPOT %s %d x %d m at %.1f %.1f %.1f", what, 2 * HALF, 2 * HALF, spot.x, spot.y, spot.z)
        or ("VFITSPOT " .. what .. ": in front of you as before"))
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
