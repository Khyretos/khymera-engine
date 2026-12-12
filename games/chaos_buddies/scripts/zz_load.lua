-- zz_load.lua: KHY_OPTION_PROOF=load, the debris-load run (G449: a bed full of loose rubble carried as one load costs
-- what one body does while it drives, and goes loose again when tipped). Not part of the game: it only runs with that
-- option. Needs models/pickup_standin.obj (a box-and-cylinder stand-in pickup).
--
--    0.5 s  the pickup on the field in front of the red base, KHY_OPTION_LOAD_N rubble pieces (default 48) dropped in
--           its bed
--    3.5 s  vehicle.load on what lies in the bed, unless KHY_OPTION_LOAD=0 (the "before" run: they ride loose)
--    4 s    it drives off slowly (about 4 m/s) straight out of the base
--    5-10 s the measuring window (KHY_BENCHMARK=5 KHY_BENCH_WARMUP=5)
--   10 s    a narrow ramp put down ahead under its right wheels (KHY_OPTION_TIP_RAMP): its right side climbs it, it
--           leans past 25 degrees (or the bump shakes it: the jolt rule), the load goes loose and spills out
--   13 s    braked (before the blue base's wall)
--   20 s    done ("proof load: done")
-- Every half second it logs speed, lean, the load (kg, pieces) and how many pieces still lie in the bed.
local mode = khy.option and khy.option("proof")
if mode ~= "load" then return end

local base = shared.cb and shared.cb.bases and shared.cb.bases.red
if not base then
  print("zz_load.lua: the load run needs the red base")
  return
end
local N = tonumber(khy.option("load_n") or "") or 48
local useLoad = khy.option("load") ~= "0"
local out = base.gate.out
local side = Vec(-out.z, 0, out.x)
local gate = Vec(base.gate.pos.x, 0, base.gate.pos.z)
local start0 = gate + out * 14
local yawOut = math.deg(math.atan(out.x, out.z))

-- the stand-in's bed, in the vehicle's own space (z forward, the bed at the back): see the spawn options below
local BED = { rear = -2.5, length = 2.2, floor = 0.85, wall = 0.45, halfWidth = 0.85 }

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
local function toLocal(st, p)
  local r = math.rad(st.yaw or 0)
  local d = p - st.pos
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end

local id, pieces, offset = nil, {}, {}
-- A rubble body's origin is its structure's (its shape sits off it): its middle is that origin plus where its part lay
-- in the structure, turned as the body is turned.
local function middle(b)
  local _, q = physics.rotation(b)
  local v = offset[b] or Vec(0, 0, 0)
  local tx, ty, tz = 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x)
  return physics.position(b) + Vec(v.x + q.w * tx + q.y * tz - q.z * ty, v.y + q.w * ty + q.z * tx - q.x * tz,
    v.z + q.w * tz + q.x * ty - q.y * tx)
end
-- the pieces whose centre lies over the bed (in its box, in the pickup's space), loaded or loose
local function overBed()
  local st = vehicle.state(id)
  local list = {}
  for _, b in ipairs(pieces) do
    if physics.valid(b) then
      local l = toLocal(st, middle(b))
      if math.abs(l.x) < BED.halfWidth + 0.1 and l.z >= BED.rear - 0.1 and l.z <= BED.rear + BED.length + 0.1
         and l.y > BED.floor - 0.4 and l.y < BED.floor + 1.5 then
        list[#list + 1] = b
      end
    end
  end
  return list
end

local steps, nextStep = {}, 1
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end

local function shot()
  local st = id and vehicle.state(id)
  if not st then return end
  local r = math.rad(st.yaw or 0)
  local right = Vec(math.cos(r), 0, -math.sin(r))
  local back = Vec(-math.sin(r), 0, -math.cos(r))
  camera.hold(st.pos + right * 7 + back * 5 + Vec(0, 5, 0), st.pos + Vec(0, 0.8, 0), { blend = 0 })
end

at(0.5, "pickup out, rubble dropped in its bed", function()
  local p = start0
  local why
  id, why = vehicle.spawn("models/pickup_standin.obj", Vec(p.x, groundUnder(p) + 0.5, p.z),
    { yaw = yawOut, mass = 1800, bed = BED.length, bedFloor = BED.floor, bedWall = BED.wall, bedWidth = BED.halfWidth * 2 })
  if not id then
    print("zz_load.lua: no pickup: " .. tostring(why))
    return
  end
  local st = vehicle.state(id)
  local parts = {}
  local mats = { "brick", "concrete", "wood", "stone" }
  for i = 0, N - 1 do -- rows of 6 across, 4 along, layer on layer: chunks 22-30 cm
    local layer, k = i // 24, i % 24
    local x, z = (k % 4) - 1.5, (k // 4) - 2.5
    local s = 0.22 + ((i * 7) % 5) * 0.02
    local l = Vec(x * 0.38, BED.floor + 0.2 + layer * 0.32, BED.rear + BED.length / 2 + z * 0.33)
    parts[#parts + 1] = { pos = world(st, l) - st.pos, size = Vec(s, s * 0.8, s), material = mats[i % 4 + 1], chunk = 0 }
  end
  local s = breakable.structure { pos = st.pos, ground = false, parts = parts }
  for k = 1, #parts do
    for _, b in ipairs(s and breakable.release(s, k, Vec(0, 0, 0)) or {}) do
      pieces[#pieces + 1] = b
      offset[b] = parts[k].pos
    end
  end
  player.teleport(gate + out * 4 - side * 6, out)
end)
at(3.4, nil, function()
  if not id then return end
  print(string.format("proof load: settled: %d of %d pieces lie in the bed", #overBed(), #pieces))
  local st = vehicle.state(id)
  if pieces[1] and physics.valid(pieces[1]) then
    print("proof load: piece ids " .. tostring(pieces[1]) .. ", " .. tostring(pieces[2]) .. ", " .. tostring(pieces[#pieces]) .. "; piece 1 at " .. tostring(toLocal(st, middle(pieces[1]))) .. " in the pickup's space; pickup at " .. tostring(st.pos) .. " yaw " .. tostring(st.yaw) .. " forward " .. tostring(st.forward))
  else
    print("proof load: piece 1 is " .. tostring(pieces[1]))
  end
end)
at(3.5, useLoad and "loaded (vehicle.load)" or "left loose (KHY_OPTION_LOAD=0)", function()
  if not (id and useLoad) then return end
  local taken, kg = vehicle.load(id, overBed())
  print(string.format("proof load: vehicle.load took %d pieces, %.0f kg", taken, kg))
end)
local driving = false
at(4, "drives off", function() driving = true end)
at(13, "brakes", function() driving = false end)
-- What tips it: a narrow ramp under its right wheels only, KHY_OPTION_TIP_RAMP m high (default 1.6) over 3 m, put
-- down 7.5 m ahead at 10 s while it drives: the right side climbs it, the left stays on the ground, and past 25 degrees
-- of lean the load has tipped out
local rampHigh = tonumber(khy.option("tip_ramp") or "") or 1.6
at(10, string.format("a %.1f m ramp under its right wheels, 7.5 m ahead", rampHigh), function()
  if not id then return end
  local st = vehicle.state(id)
  local r = math.rad(st.yaw or 0)
  local right = Vec(math.cos(r), 0, -math.sin(r))
  local ahead = Vec(math.sin(r), 0, math.cos(r))
  local at0 = st.pos + ahead * 7.5 + right * 0.85
  physics.wedge { pos = Vec(at0.x, groundUnder(at0) + rampHigh / 2, at0.z), size = Vec(0.7, rampHigh, 3), yaw = st.yaw,
    static = true, color = Vec(0.85, 0.25, 0.1) }
end)
local length = 20

table.sort(steps, function(a, b) return a.t < b.t end) -- in time order, whatever order they were written in
local start, lastHalf = khy.time(), -1
hook.Add("Tick", "cb.load", function()
  if not start then return end
  local now = khy.time() - start
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then print(string.format("proof load: %.1f s %s", now, s.what)) end
    nextStep = nextStep + 1
  end
  if not id then return end
  shot()
  local st = vehicle.state(id)
  if driving then
    local speed = st.speed or 0
    vehicle.drive(id, { throttle = speed < 4 and 0.35 or 0, brake = speed > 5 and 0.4 or 0, steer = 0 })
  elseif now >= 13 then
    vehicle.drive(id, { throttle = 0, brake = 1, handBrake = 1 })
  end
  local half = math.floor(now * 2)
  if half ~= lastHalf then
    lastHalf = half
    print(string.format("proof load: %.1f s speed %.1f m/s, lean %.0f deg, load %.0f kg in %d pieces, %d of %d pieces over the bed, %d bodies",
      now, st.speed or 0, math.deg(math.acos(math.max(-1, math.min(1, st.up.y)))), st.load or 0, st.loadPieces or 0,
      #overBed(), #pieces, physics.count and physics.count() or -1))
  end
  if not steps[nextStep] and now >= length then
    print("proof load: done")
    start = nil
  end
end)
print(string.format("zz_load.lua: debris-load run, %d pieces, %s", N, useLoad and "loaded" or "loose"))
