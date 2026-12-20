-- zz_vehfit.lua (G669, Kees 13 Dec: "taking a picture of each perspective of the vehicle with the character in it, to see
-- where he's misaligning"): each vehicle in turn is spawned beside the player, the player sits in it, and six views are
-- held (front, back, left, right, top, close) with a shot of each (KHY_SHOTS by frame, below); vehicle.riderFit says which
-- parts of the seated body are through the shell and how deep. Logs one "VFIT" line per vehicle and "VFITP" per part,
-- and one "VFITSHOT <vehicle> | <view> | <frame>" line per shot: tools/vehicles/vehfit_sheet.py makes one labelled
-- sheet per vehicle from them (G669). The close view draws the body 0.3 see-through (models.opacity), so the rider
-- shows inside a big cab (G669: the bus, school bus and town truck close views showed only body panels).
-- KHY_OPTION_VEHFIT=1 runs it; KHY_OPTION_VEHFIT_LIST="a,b" picks the models (pack paths or .obj); a model that is not
-- installed is skipped (logged). KHY_OPTION_VEHFIT_AT="x,y,z": where the player stands first (an open spot); without it
-- open ground near the red base's field is found (G750, "VFITSPOT" line) and every vehicle goes there. Each vehicle takes STEP frames from frame START: spawn, sit at +30, views at +60, +75,
-- +90, +105, +120, +135 (shot 4 frames into each view: +64, +79, +94, +109, +124, +139), off and removed at +155.
-- (G670 round 5, BUILD ad20ba057: shot on each view's LAST frame, every picture was the next view: this script counts
-- Think calls, which start a few frames after the engine's frame 0 that KHY_SHOTS counts, so the shot came 1-5 frames
-- late, past the view's end. Four frames in leaves room both ways and still gives the camera's cut a frame to land.)
if khy.option("vehfit") ~= "1" then return end
local START, STEP = 40, 165
local list = {}
for name in string.gmatch(khy.option("vehfit_list") or "", "[^,]+") do list[#list + 1] = name end
-- each entry: a model, or {model, opts (vehicle.spawn's), look (a model drawn on the body, KD fleet.lua's way)}.
-- G670 (BUILD 322e12fe7: only the pickup was judged; the names here had no pack folder, so every other vehicle was
-- "not installed"): the game's own vehicles (data/items.json: the pickup, the motorbike) and every Synty
-- POLYGON_Construction vehicle with a cab that KD drives (00_balance.lua B.certificates.vehicles: model, tracks, mass,
-- steer, torque), the container truck with its hook-lift container drawn on (SK_Veh_Truck_01 + _DumpsterTray). Every
-- body gets the game's window alpha (Glass, Window 0.3, vehicles.lua), so the windows are judged as the game draws them.
local C = "POLYGON_Construction/"
if #list == 0 then
  list = {
    C .. "SK_Veh_Pickup_01",
    "POLYGON_Street_Racer/SM_Veh_Motorbike_01",
    { model = C .. "SK_Veh_Truck_01", look = C .. "SK_Veh_Truck_01_DumpsterTray", label = "container truck" },
    { model = C .. "SK_Veh_Truck_01_DumpTray_01", label = "tipper" },
    { model = C .. "SK_Veh_Truck_01_DumpTray_02", label = "semi tipper" },
    { model = C .. "SK_Veh_Mini_Loader_01", label = "mini loader" },
    { model = C .. "SK_Veh_Loader_01", opts = { mass = 15000, steer = 35, torque = 5000 }, label = "wheel loader" },
    { model = C .. "SK_Veh_Bulldozer_01", opts = { tracks = { back = -3.0, front = 2.6, gauge = 3.4, radius = 0.55 }, mass = 25000, steer = 30, torque = 9000 }, label = "bulldozer" },
    { model = C .. "SK_Veh_Excavator_01", opts = { tracks = { back = -3.2, front = 1.9, gauge = 2.7, radius = 0.5 }, mass = 20000, steer = 30, torque = 7000 }, label = "excavator" },
    { model = C .. "SK_Veh_Excavator_02", opts = { tracks = { back = -0.8, front = 0.95, gauge = 0.9, radius = 0.22 }, mass = 1800, steer = 45, torque = 600 }, label = "mini digger" },
    { model = C .. "SK_Veh_Roller_01", opts = { tracks = { back = -3.0, front = 2.8, gauge = 2.8, radius = 0.75 }, mass = 8000, steer = 35, torque = 2500 }, label = "roller" },
    { model = C .. "SK_Veh_Telehandler_01", label = "telehandler" },
    { model = C .. "SK_Veh_Cherry_Picker_01", label = "cherry picker" },
    "models/pickup_standin.obj", "models/motorbike_standin.obj",
  }
end
local function entry(e)
  if type(e) == "table" then return e end
  return { model = e }
end
local views = { "front", "back", "left", "right", "top", "close" }
local frame, cur, idx, base = 0, nil, 0, nil
local shots = {}
for i = 1, #list do
  for k = 1, #views do shots[#shots + 1] = START + (i - 1) * STEP + 60 + (k - 1) * 15 + 4 end
end
print("VFITSHOTS " .. table.concat(shots, " "))
print("VFITVIEWS " .. table.concat(views, " "))

local function hold(view, s, d)
  d = d or 5 -- m out (the vehicle's size: its longest half plus 3, at least 5)
  local p, f, r, u = s.pos, s.forward, s.right, s.up
  local eye, look
  if view == "front" then eye, look = p + f * d + u * 1.4, p + u * 0.8
  elseif view == "back" then eye, look = p - f * d + u * 1.6, p + u * 0.8
  elseif view == "left" then eye, look = p - r * d + u * 1.2, p + u * 0.8 -- the driver's side (+X is left)
  elseif view == "right" then eye, look = p + r * d + u * 1.2, p + u * 0.8
  elseif view == "top" then eye, look = p + u * (d + 1) + f * 0.05, p
  else -- close: from beside the seat, a little out and above the head, looking at the rider (the body see-through, below)
    local seat = s.seat or p
    eye, look = seat + r * 1.4 + u * 1.0 + f * 0.8, seat + u * 0.4
  end
  camera.hold(eye, look, { fov = view == "close" and 70 or 50, blend = 0 })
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
-- m: how far a point of the square may sit above or below its middle (0.4 -> 0.08, BUILD 64bfb2a0a G670: the
-- vehicles stood half over the field's kerb, a step under 0.4 m, and the telehandler tilted on it)
local FLAT_M = 0.08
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
-- (G670 FAIL on dcd9e5c32 and a00c71acb: "bad spawn: the bulldozer stands inside another body" at 1.9 m and 1.4 m off the
-- middle, 2.25 m up, with you 5.3 m away [proven: VFITCLEAR]: a tree or post between the 4 m sample points. The floor is
-- now sampled every metre: anything over the ground there is a floor too high, and the square is not bare)
local STEP_M = 1
local function bare(c)
  for a = -HALF, HALF, STEP_M do
    for b = -HALF, HALF, STEP_M do
      local y = floorAt(c.x + a, c.z + b)
      if not (y and math.abs(y - c.y) < FLAT_M) then fails.flat = fails.flat + 1; return false end
    end
  end
  -- (and a trunk or post is found by level rays every half metre across the square, also at 2.3 m: the a00c71acb touch)
  for _, y in ipairs({ 0.5, 1.5, 2.3, 3.0 }) do
    for o = -HALF, HALF, 0.5 do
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
local pending = nil -- G670: the vehicle to spawn 2 frames after you were moved off its spot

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
    local e = entry(list[i])
    local name = e.model
    local ok = models.load(name)
    if not ok then print("VFITSKIP " .. name .. " (not installed)"); cur = nil; return end
    -- the views stand off by its size: 5 m, or its longest half plus 3 m (a 9 m loader's front view was inside it)
    local reach = 5
    local okB, lo, hi = pcall(models.bounds, ok)
    if okB and lo and hi then reach = math.max(5, math.max(hi.x - lo.x, hi.z - lo.z) * 0.5 + 3) end
    local f = player.facing()
    local at = spot or (base + Vec(f.x, 0, f.z):normalized() * 6)
    if spot then player.teleport(spot + Vec(-(reach - 2), 0, 0), Vec(1, 0, 0)) end -- beside it, off its footprint
    -- (G670, BUILD dcd9e5c32: "bad spawn: the bulldozer stands inside another body", exit 3: the spawn came in the same
    -- frame as the teleport, so the body was still where you got off the wheel loader. It spawns 2 frames later now)
    pending = { name = name, e = e, at = at, reach = reach }
    cur = nil
    return
  end
  if t == 2 and pending then
    local name, e, at, reach = pending.name, pending.e, pending.at, pending.reach
    pending = nil
    local me = player.position()
    if me then
      print(string.format("VFITCLEAR %s: you are %.1f m from its spot", name, Vec(me.x - at.x, 0, me.z - at.z):length()))
    end
    local o = { yaw = 0, alpha = { Glass = 0.3, Window = 0.3 }, seeThrough = false }
    for k, v in pairs(e.opts or {}) do o[k] = v end
    local id, why = vehicle.spawn(name, at + Vec(0, 0.4, 0), o)
    if not id then print("VFITSKIP " .. name .. " " .. tostring(why)); cur = nil; return end
    local label = e.label and (name .. " (" .. e.label .. ")") or name
    cur = { id = id, name = label, reach = reach }
    for k = 1, #views do print(string.format("VFITSHOT %s | %s | %d", label, views[k], frame + 58 + (k - 1) * 15 + 4)) end
    local lookModel = e.look and models.load(e.look)
    if e.look and not lookModel then print("VFITLOOK " .. e.look .. " not installed: the bare body") end
    if lookModel then
      local st = vehicle.state(id)
      local d0 = (at + Vec(0, 0.4, 0)) - st.pos -- the model's origin from the body's position (yaw 0: its own axes)
      cur.look = { inst = models.spawn(lookModel, { pos = at, yaw = 0 }), off = d0 }
      print("VFITLOOK " .. label .. " drawn with " .. e.look)
    end
  end
  if not cur then return end
  if cur.look and cur.look.inst then -- the look follows the body (KD fleet.lua "fleet.look")
    local st = vehicle.state(cur.id)
    if st and st.pos then
      local okP, pos, y = false, nil, nil
      if st.body then okP, pos, y = pcall(models.position, st.body) end
      if not (okP and pos and y) then
        local r, o = math.rad(st.yaw or 0), cur.look.off
        pos = st.pos + Vec(o.x * math.cos(r) + o.z * math.sin(r), o.y, -o.x * math.sin(r) + o.z * math.cos(r))
        y = st.yaw or 0
      end
      models.move(cur.look.inst, pos, y)
    end
  end
  if t == 30 then
    local ok, why = player.ride(cur.id, { drive = false })
    if not ok then print("VFITSKIP " .. cur.name .. " ride: " .. tostring(why)) end
  end
  if t >= 60 and t < 150 then
    local k = math.floor((t - 60) / 15) + 1
    local s = vehicle.state(cur.id)
    if s then hold(views[k], s, cur.reach) end
    if (t - 60) % 15 == 0 then print(string.format("VFITVIEW %s %s from script frame %d", cur.name, views[k], frame)) end
    -- the close view: the body (and a drawn-on look) 0.3 see-through, so the seated rider shows inside any cab
    local see = views[k] == "close" and 0.3 or 1
    if s and s.body and see ~= cur.see then
      models.opacity(s.body, see)
      if cur.look and cur.look.inst then models.opacity(cur.look.inst, see) end
      cur.see = see
    end
    if t == 60 and s and s.up then
      -- (G670: how far it leans once settled, so a tilt is in the log and not only in the picture)
      local lean = math.deg(math.acos(math.max(-1, math.min(1, s.up.y / math.max(1e-4, s.up:length())))))
      local fy = s.forward and s.forward.y / math.max(1e-4, s.forward:length()) or 0
      print(string.format("VFITTILT %s leans %.1f deg (nose %s %.1f deg)", cur.name, lean, fy >= 0 and "up" or "down",
        math.abs(math.deg(math.asin(math.max(-1, math.min(1, fy)))))))
    end
    if t == 60 then
      local body = player.rideBody and player.rideBody()
      if body then
        local fit = vehicle.riderFit(cur.id, body)
        print(string.format("VFIT %s fits %s worst %.3f checked %d parts %d hidden %d", cur.name, tostring(fit.fits), fit.worst, fit.checked,
          #fit.parts, fit.hidden or 0))
        for _, p in ipairs(fit.parts) do
          print(string.format("VFITP %s %s depth %.3f bone %s count %d at %.2f %.2f %.2f", cur.name, p.part, p.depth, p.bone, p.count, p.pos.x, p.pos.y, p.pos.z))
        end
      else
        print("VFIT " .. cur.name .. " no seated body")
      end
    end
  end
  if t == 155 then
    camera.release()
    player.ride()
    vehicle.remove(cur.id)
    if cur.look and cur.look.inst then models.remove(cur.look.inst) end
    cur = nil
  end
end)
