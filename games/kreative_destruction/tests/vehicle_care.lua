-- vehicle_care.lua (test, G438 KD): crash, pond, repair at the yard. In town you get in the pickup and drive it into a
-- wall (a test wall on the road), then down the ramp into the pond by the road and keep the throttle on (it drowns in
-- about 8 s); you get out, go to the yard and press E at the repair bay: it is towed in and mended; you drive it off.
-- KHY_OPTION_CARE=0: B.care.on false (the before run: no damage). --frames 1900; the run starts at f520.
-- TEST lines: the damage after the crash, in the pond every second, after the repair; speed with full throttle.
local f, O = 0, 520
local S = shared.state
local pressE = false
local realPressed = shared.interact.pressed
shared.interact.pressed = function(key)
  if pressE and key:find("Repair bay", 1, true) and shared.interact.winner() == key then
    pressE = false; print("TEST E -> " .. key); return true
  end
  return realPressed(key)
end
-- (G438 on town 1, 14 Dec: the old road at z 14 with its test wall and the pond by it (B.yard.pond) lie under town 1's
-- ground: nothing is built there. The crash is on the yard avenue (town 1's street to the yard): the pickup put on it
-- 40 m before a test wall across it. G711: the pond is now by the yard avenue too (town1.lua, B.yard.town1Pond), the
-- drowning runs there; town 1's park lake stays a puddle (0.03 m).)
local wallAt, ahead -- the wall across the avenue, the way along it
local a0 -- the avenue's start (its middle line's x: the pond run starts on it)
local function avenue()
  local L = shared.town1 and shared.town1.layout
  if not (L and L.streets and L.origin) then return nil end
  for _, st in ipairs(L.streets) do
    if st.id == "yard_avenue" then
      local a, b = st.points[1], st.points[#st.points]
      local O = Vec(L.origin[1], 0, L.origin[3])
      return O + Vec(a[1], 0, a[2]), O + Vec(b[1], 0, b[2])
    end
  end
end
local id, wall, leg, phase, phase0 = nil, nil, 1, "start", 0
local pts
local function d() return vehicle.damage(id) end
local function report(what)
  local x, st = d(), vehicle.state(id)
  print(("TEST %s f%d: health %.2f, drowned %s, hits %d, bent %.2f/%.2f, power %.2f, speed %.1f m/s, at (%.0f, %.1f, %.0f)")
    :format(what, f - O, x.health or -1, tostring(x.drowned), x.hits or 0, (x.bent or {})[1] or 0, (x.bent or {})[2] or 0,
      x.power or 0, st.speed or 0, st.pos.x, st.pos.y, st.pos.z))
end
local function steerTo(to, want)
  local st = vehicle.state(id)
  local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
  local diff = ((aim - st.yaw + 180) % 360) - 180
  local speed = st.speed or 0
  vehicle.drive(id, { throttle = speed < want and 0.8 or 0, brake = speed > want + 1.5 and 0.5 or 0, steer = math.max(-1, math.min(1, -diff / 30)) })
  return Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
end
hook.Add("Think", "zz_vehicle_care", function()
  f = f + 1
  if f == O + 10 then
    if khy.option("care") == "0" then shared.balance.care.on = false end
    S.yardAccess, S.vehicles, S.money = true, { pickup = true }, 2000
    shared.enterTown()
  elseif f == O + 60 then
    id = shared.pickup.id()
    local a, b = avenue()
    a0 = a
    if a and khy.option("town_layout") ~= "old" then
      ahead = (b - a):normalized()
      local start = a + ahead * 30
      wallAt = start + ahead * 40
      vehicle.reset(id, Vec(start.x, 0.4, start.z), math.deg(math.atan(ahead.x, ahead.z)))
      local across = Vec(math.abs(ahead.z), 0, math.abs(ahead.x))
      wall = physics.box { pos = Vec(wallAt.x, 1.0, wallAt.z), size = across * 7 + ahead * 0.6 + Vec(0, 2.0, 0),
                           color = Vec(0.6, 0.6, 0.62), static = true }
      print(("TEST town 1: on the yard avenue at (%.0f, %.0f), the wall 40 m on at (%.0f, %.0f)"):format(start.x, start.z, wallAt.x, wallAt.z))
    else
      wall = physics.box { pos = Vec(206, 1.0, 14), size = Vec(0.6, 2.0, 7), color = Vec(0.6, 0.6, 0.62), static = true }
    end
    print(("TEST got in: %s"):format(tostring(shared.pickup.getIn({ drive = false }))))
    report("start")
    phase = "crash"
  elseif phase == "crash" then
    vehicle.drive(id, { throttle = 1, brake = 0, steer = 0 })
    local st = vehicle.state(id)
    local atWall = wallAt and Vec(st.pos.x - wallAt.x, 0, st.pos.z - wallAt.z):dot(ahead) > -8 or (not wallAt and st.pos.x > 199)
    if atWall and (st.speed or 0) < 1 and f > O + 100 or f > O + 400 then
      report("after the crash")
      physics.remove(wall)
      if wallAt then
        -- G711: town 1's pond by the yard avenue (town1.lua, B.yard.town1Pond), its ramp down from its -z side: put on
        -- the avenue 14 m before it, then off the road to the ramp's top and down it
        local P = shared.town1.pond and shared.town1.pond()
        if not P then
          print("TEST FAIL vehicle_care: no pond in town 1 (shared.town1.pond)")
          phase = "out"
          return
        end
        local mx = (P.lo.x + P.hi.x) / 2
        local road = a0 and a0.x or wallAt.x
        vehicle.reset(id, Vec(road, 0.4, P.lo.z - 14), 0)
        phase, leg = "pond", 1
        pts = { Vec(road, 0, P.lo.z - 8), Vec(mx, 0, P.lo.z - 3), Vec(mx, 0, P.lo.z + 10) }
        print(("TEST town 1 pond at (%.0f, %.0f), water at %.2f, floor %.2f"):format(mx, (P.lo.z + P.hi.z) / 2, P.level, P.floor))
        return
      end
      -- (on down the road: put back past the wall, as backing off it takes a player a few seconds)
      vehicle.reset(id, Vec(226, 0.4, 14), 90)
      phase, leg = "pond", 1
      pts = { Vec(240, 0, 15), Vec(250, 0, 19), Vec(250, 0, 32) }
    end
  elseif phase == "pond" then
    local to = pts[leg]
    local want = leg >= 2 and 4 or 7
    local left = to and steerTo(to, want) or 0
    if to and left < 3 then leg = leg + 1 end
    if not pts[leg] then phase = "water"; phase0 = f; report("in the pond") end
  elseif phase == "water" then
    vehicle.drive(id, { throttle = 1, brake = 0, steer = 0 })
    if (f - phase0) % 60 == 0 then report("in the water") end
    if f - phase0 >= 480 then
      report("after 8 s in the water")
      shared.pickup.getOut()
      phase = "out"
    end
  elseif phase == "out" then
    shared.yard.enter()
    local p = shared.yard.repairAt and shared.yard.repairAt()
    if p then player.teleport(p + Vec(-3.0, 0, 0.2), Vec(0, 0, -1)) end
    print(("TEST money before the repair: $%.0f"):format(S.money))
    phase, phase0 = "repair", f
  elseif phase == "repair" then
    if f - phase0 == 40 then pressE = true end
    if f - phase0 == 80 then report("after the repair"); print(("TEST money after: $%.0f"):format(S.money)) end
    if f - phase0 == 100 then print(("TEST got in again: %s"):format(tostring(shared.pickup.getIn({ drive = false })))) end
    if f - phase0 > 100 and f - phase0 < 280 then vehicle.drive(id, { throttle = 1, brake = 0, steer = 0 }) end
    if f - phase0 == 280 then report("driving off the bay"); phase = "done" end
  end
  -- the camera: on the pickup from its side
  if id and phase ~= "start" and phase ~= "done" then
    local st = vehicle.state(id)
    if st then
      local r = math.rad(st.yaw or 0)
      local right = Vec(math.cos(r), 0, -math.sin(r))
      camera.hold(st.pos + right * 9 + Vec(0, 4, 0) - Vec(math.sin(r), 0, math.cos(r)) * 3, st.pos + Vec(0, 0.8, 0), { blend = 0 })
    end
  end
end)
