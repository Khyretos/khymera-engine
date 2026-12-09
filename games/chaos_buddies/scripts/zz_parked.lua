-- zz_parked.lua: KHY_OPTION_PROOF=parked, the parked-vehicles run (G451: many vehicles at once must cost nothing
-- while parked). Not part of the game: it only runs with that option.
--
--    0.5 s  KHY_OPTION_PARKED_N bikes (default 24) in rows on the field in front of the red base
--    2 s    all parked (vehicle.park), unless KHY_OPTION_PARK=0 (the "before" run: they stand unparked)
--    3-12 s the measuring window (KHY_BENCHMARK=9 KHY_BENCH_WARMUP=3)
--   13 s    a heavy ball dropped on one bike: the hit wakes it
--   18 s    player 1 gets on another one and rides it off: the driver wakes it
--   26 s    done ("proof parked: done")
-- Every second it logs how many are parked and which woke (vehicle.woke). Fixed timetable on the game clock.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local mode = khy.option and khy.option("proof")
if mode ~= "parked" then return end

local base = shared.cb and shared.cb.bases and shared.cb.bases.red
local me = shared.cb and shared.cb.people and shared.cb.people.p1
if not (base and me and shared.cb.equip and shared.cb.useHeld) then
  print("zz_parked.lua: the parked run needs the red base and items.lua")
  return
end
local N = tonumber(khy.option("parked_n") or "") or 24
local park = khy.option("park") ~= "0"
local out = base.gate.out
local side = Vec(-out.z, 0, out.x)
local gate = Vec(base.gate.pos.x, 0, base.gate.pos.z)
local field = gate + out * 26 -- the middle of the bike rows
local yawOut = math.deg(math.atan(out.x, out.z))

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end

local bikes = {}
local function spot(i) -- rows of 8 along the wall, 2.5 m apart, rows 4 m apart
  local row, col = (i - 1) // 8, (i - 1) % 8
  return field + side * ((col - 3.5) * 2.5) + out * (row * 4)
end

local steps, nextStep = {}, 1
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end

at(0.5, "bikes out", function()
  local model = "models/motorbike_standin.obj"
  for i = 1, N do
    local p = spot(i)
    -- facing out of the base (the first film's bikes faced the wall with yawOut)
    local id, why = vehicle.spawn(model, Vec(p.x, groundUnder(p) + 0.4, p.z), { yaw = yawOut + 180 })
    if id then bikes[#bikes + 1] = id else print("zz_parked.lua: no bike: " .. tostring(why)) end
  end
  player.teleport(field - out * 5, out)
  player.view("third", -25, math.deg(math.atan(out.x, -out.z)))
end)
-- how far the most tilted bike leans (degrees off upright), and the fastest one (m/s): parked bikes must stand still
local function stance(label)
  local lean, speed = 0, 0
  for _, id in ipairs(bikes) do
    local s = vehicle.state(id)
    lean = math.max(lean, math.deg(math.acos(math.min(1, s.up.y))))
    speed = math.max(speed, math.abs(s.speed))
  end
  print(string.format("proof parked: %s: most lean %.1f deg, fastest %.2f m/s", label, lean, speed))
end
at(1.9, nil, function() stance("before parking") end)
at(2, park and "all parked" or "left unparked (KHY_OPTION_PARK=0)", function()
  if park then for _, id in ipairs(bikes) do vehicle.park(id, true) end end
end)
at(12, nil, function() stance("at 12 s") end)
local ball
local hitBike, rideBike = 4, 20 -- front row, fourth; back row, fourth (rides out into the open)
at(12.5, "a heavy ball dropped on a bike", function()
  local target = vehicle.state(bikes[hitBike]).pos
  ball = physics.sphere{ pos = target + Vec(0, 4, 0), radius = 0.35, density = 3000,
    velocity = Vec(0, -2, 0), color = Vec(0.85, 0.25, 0.1) }
end)
at(17.5, "on a parked bike", function()
  local s = vehicle.state(bikes[rideBike])
  player.teleport(s.pos - out * 1.2, out)
end)
at(18, "rides it", function()
  local ok, why = player.ride(bikes[rideBike], { drive = false })
  if not ok then print("zz_parked.lua: can't get on: " .. tostring(why)) end
end)
for k = 0, 40 do -- 4 s of gentle throttle out of the row
  at(18.5 + k * 0.1, nil, function() vehicle.drive(bikes[rideBike], { throttle = 0.5, steer = 0 }) end)
end
at(22.6, nil, function() vehicle.drive(bikes[rideBike], { brake = 1 }) end)
local length = 26

local start, lastSecond = khy.time(), -1
hook.Add("Tick", "cb.parked", function()
  if not start then return end
  local now = khy.time() - start
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then print(string.format("proof parked: %.1f s %s", now, s.what)) end
    nextStep = nextStep + 1
  end
  for _, id in ipairs(vehicle.woke()) do
    for i, b in ipairs(bikes) do
      if b == id then
        local bp = ball and physics.valid(ball) and physics.position(ball)
        print(string.format("proof parked: %.2f s bike %d woke%s; ball %s from it", now, i,
          i == hitBike and " (the one the ball fell on)" or i == rideBike and " (the ridden one)" or "",
          bp and string.format("%.1f m", (bp - vehicle.state(b).pos):length()) or "not out"))
      end
    end
  end
  local second = math.floor(now)
  if second ~= lastSecond and #bikes > 0 then
    lastSecond = second
    local parked = 0
    for _, id in ipairs(bikes) do if vehicle.park(id) then parked = parked + 1 end end
    print(string.format("proof parked: %d s %d of %d parked", second, parked, #bikes))
  end
  if not steps[nextStep] and now >= length then
    print("proof parked: done")
    start = nil
  end
end)
print(string.format("zz_parked.lua: parked-vehicles run, %d bikes, %s", N, park and "parked" or "not parked"))
