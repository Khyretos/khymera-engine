-- zz_vdamage.lua: KHY_OPTION_PROOF=vdamage, the vehicle damage run (G438). Not part of the game: it only runs with that option.
--
--    0.5 s  KHY_OPTION_VDAMAGE_N bikes (default 1) with damage on (KHY_OPTION_VDAMAGE=0: the "before" run, damage off)
--    1.5 s  the first one is ridden at the base wall at full throttle
--    6 s    the damage state; the bike is put in a lake (water.lake, level 1.3 m up) and driven
--    12 s   vehicle.repair, driven again: the power is back
--   16 s    done ("proof vdamage: done")
-- Every half second it logs speed, health and power. Fixed timetable on the game clock.
local mode = khy.option and khy.option("proof")
if mode ~= "vdamage" then return end

local base = shared.cb and shared.cb.bases and shared.cb.bases.red
if not (base and shared.cb.useHeld) then
  print("zz_vdamage.lua: the run needs the red base and items.lua")
  return
end
local N = tonumber(khy.option("vdamage_n") or "") or 1
local damageOn = khy.option("vdamage") ~= "0"
local out = base.gate.out
local side = Vec(-out.z, 0, out.x)
local gate = Vec(base.gate.pos.x, 0, base.gate.pos.z)
local yawOut = math.deg(math.atan(out.x, out.z))

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end

local dentRun = khy.option("vdamage_dent") == "1" -- the dent picture run: no ride, side shots of a still bike
local bikes, hero, still = {}, nil, nil
local steps, nextStep = {}, 1
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end
local throttle = 0

local function report(label)
  local s, d = vehicle.state(hero), vehicle.damage(hero)
  print(string.format("proof vdamage: %s: speed %.1f m/s, health %.2f, hits %d, dents %d, bent %.2f/%.2f, power %.2f, drowned %s",
    label, s.speed, d.health, d.hits, d.dents, d.bent[1], d.bent[2], d.power, tostring(d.drowned)))
end

at(0.5, "bikes out", function()
  local model = "models/motorbike_standin.obj"
  for i = 1, N do
    local p = gate + out * 16 + side * (10 + (i - 1) * 3)
    local id, why = vehicle.spawn(model, Vec(p.x, groundUnder(p) + 0.4, p.z), { yaw = yawOut })
    if id then
      bikes[#bikes + 1] = id
      vehicle.damage(id, { on = damageOn })
    else
      print("zz_vdamage.lua: no bike: " .. tostring(why))
    end
  end
  hero = bikes[1]
  local s = vehicle.state(hero)
  -- a wall of its own across the way, 28 m ahead (the base's walls run along the way the bike goes)
  local fwd = Vec(s.forward.x, 0, s.forward.z):normalized()
  local wallAt = s.pos + fwd * 28
  physics.box{ pos = Vec(wallAt.x, groundUnder(wallAt) + 1.5, wallAt.z), size = Vec(10, 3, 10), static = true, color = Vec(0.55, 0.5, 0.45) }
  player.teleport(s.pos - out * 2 + side * 3, out)
  player.view("third", -15, math.deg(math.atan(out.x, -out.z)))
end)
-- A still second bike for the dent picture: the same side-on shot before and after six hits from the script (vehicle.hit)
at(0.6, dentRun and "a still bike for the dent picture" or nil, function()
  if not dentRun then return end
  local s = vehicle.state(hero)
  local p = s.pos + s.right * 6
  still = vehicle.spawn("models/motorbike_standin.obj", Vec(p.x, groundUnder(p) + 0.4, p.z), { yaw = yawOut })
  vehicle.damage(still, { on = damageOn })
end)
local function sideShot()
  if not dentRun then return end
  local s = vehicle.state(still)
  local look = -s.right -- the camera looks at the bike from its right side
  player.teleport(s.pos + s.right * 3.2 + s.forward * 1.6, look)
  player.view("third", -5, math.deg(math.atan(look.x, -look.z)))
  print(string.format("proof vdamage: side shot: bike at %.1f %.1f %.1f, player at %.1f %.1f %.1f", s.pos.x, s.pos.y, s.pos.z,
    (s.pos + s.right * 3.2).x, (s.pos + s.right * 3.2).y, (s.pos + s.right * 3.2).z))
end
at(3.0, dentRun and "side shot, before" or nil, sideShot)
at(3.5, dentRun and "six hits from the script" or nil, function()
  if not dentRun then return end
  local s = vehicle.state(still)
  for i = 1, 6 do
    local at = s.pos + s.forward * (0.9 - 0.3 * (i % 3)) + s.up * (0.5 + 0.1 * (i // 3)) + s.right * 0.2
    vehicle.hit(still, 14 + i, at, -s.right)
  end
end)
at(4.2, dentRun and "side shot, after" or nil, sideShot)
at(1.0, "on the first bike", function() if not dentRun then player.ride(hero, { drive = false }) end end)
at(1.5, "full throttle at the wall", function() if not dentRun then throttle = 1 end end)
at(5.5, "throttle off", function() throttle = 0 end)
at(5.9, "a close look at the bike", function()
  local s = vehicle.state(hero)
  player.teleport(s.pos - s.forward * 3.5 + s.right * 2.5, s.forward)
  player.view("third", -10, math.deg(math.atan(-s.forward.x, s.forward.z)) + 20)
end)
at(6.0, nil, function() report("after the wall") end)
at(6.5, "into the lake", function()
  local s = vehicle.state(hero)
  local lake = Vec(gate.x, 0, gate.z) + out * 40
  local g = groundUnder(lake)
  water.lake({ x = lake.x, z = lake.z, size = 30, level = g + 1.3 })
  vehicle.reset(hero, Vec(lake.x, g + 0.6, lake.z), yawOut + 180)
  throttle = 0.6
end)
at(11.5, nil, function() report("in the lake") end)
at(12.0, "repair", function() throttle = 0; vehicle.reset(hero, Vec(gate.x, 0, gate.z) + out * 20, yawOut + 180); vehicle.repair(hero) end)
at(12.5, "full throttle again", function() throttle = 1 end)
at(15.0, nil, function() report("after the repair") end)
local length = 16

local start, lastHalf = khy.time(), -1
hook.Add("Tick", "cb.vdamage", function()
  if not start then return end
  local now = khy.time() - start
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then print(string.format("proof vdamage: %.1f s %s", now, s.what)) end
    nextStep = nextStep + 1
  end
  if hero then vehicle.drive(hero, { throttle = throttle, steer = 0 }) end
  for _, h in ipairs(vehicle.hits()) do
    print(string.format("proof vdamage: %.2f s hit at %.1f m/s cost %.0f%% health", now, h.speed, h.hurt * 100))
  end
  local half = math.floor(now * 2)
  if half ~= lastHalf and hero then
    lastHalf = half
    report(string.format("%.1f s", now))
  end
  if not steps[nextStep] and now >= length then
    print("proof vdamage: done")
    start = nil
  end
end)
print(string.format("zz_vdamage.lua: vehicle damage run, %d bikes, damage %s", N, damageOn and "on" or "off"))
