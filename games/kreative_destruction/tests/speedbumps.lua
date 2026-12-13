-- speedbumps.lua (test, G439): the pickup with 440 kg of loose bricks (16) in its bed drives the road out of town
-- at KHY_OPTION_BUMP_KMH (70 by default) over the first speed bump (B.speedBumps.at[1]) and brakes after it.
-- TEST lines: its speed coming up to the bump, what the bump shook loose, how many pieces are still in the bed and how
-- many lie on the road once it has stopped, and the cost: the physics module's ms (profile.modules, average of 120
-- frames) and the frame ms (profile.frame) loaded before the bump and 1 s and 2 s after it (the loose pieces).
-- Runs: tests/run.sh speedbumps 2600 (1500 ends before the bump: the pickup starts 78 m back); KHY_OPTION_CARGO_NET=1 (the net: nothing comes loose); KHY_OPTION_BUMP_KMH=25
-- (under the safe speed); KHY_OPTION_SPEED_BUMPS=0 (no bumps: the before).
-- The bumps are off in the game until the phone cost is in (B.speedBumps.on = false); run.sh turns them on for this test.
local f, S, O = 0, shared.state, 520
local B = shared.balance
local id, hitAt, stopAt = nil, nil, nil
local N = 16 -- 16 bricks of about 27 kg: 440 kg, under the pickup's 500 (24 were 660: "too heavy", it never drove off)
local KMH = tonumber(khy.option("bump_kmh") or "") or 70
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
local function physicsMs()
  for _, m in ipairs(profile.modules(64)) do
    local n = m.name:lower()
    if n:find("rigid") or n:find("jolt") or n:find("physics") then return m.avg, m.max, m.name end
  end
  return -1, -1, "-"
end
local function report(what)
  local avg, max, name = physicsMs()
  local frame, worst = profile.frame()
  local _, kg = shared.pickup.load()
  local st = vehicle.state(id)
  print(("TEST cost %s: %s %.3f ms avg, %.3f max (120 frames); frame %.2f ms avg, %.2f worst; bed %.0f kg loose + %.0f kg as one load; %d script bodies")
    :format(what, name, avg, max, frame or -1, worst or -1, kg, st.load or 0, physics.count()))
end
hook.Add("SpeedBump", "zz_speedbumps", function(name, kmh, n, kg)
  print(("TEST bump: the %s at %.0f km/h, %d pieces loose of %.0f kg"):format(name, kmh, n, kg))
  hitAt = hitAt or f
end)
hook.Add("Think", "zz_speedbumps", function()
  f = f + 1
  if f == O + 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
    print(("TEST speed %d km/h, cargo net %s, %d bumps"):format(KMH, tostring(S.cargoNet == true), #shared.speedBumps.list))
  elseif f == O + 60 then
    id = shared.pickup.id()
    local st = id and vehicle.state(id)
    if not st then print("TEST no pickup") return end
    local P = B.yard.pickup
    local k = 0
    for layer = 0, 1 do for a = 0, 2 do for b = 0, 3 do
      k = k + 1
      if k <= N then piece(world(st, Vec(-0.55 + a * 0.55, P.bedFloor + 0.1 + layer * 0.16, P.rear + 0.3 + b * 0.5)), Vec(0.4, 0.12, 0.3), "brick") end
    end end end
  elseif f == O + 200 and id then
    local list, kg = shared.pickup.load()
    print(("TEST in the bed at rest: %d pieces, %.0f kg"):format(#list, kg))
    local ok, why = shared.pickup.getIn({ drive = false })
    print(("TEST got in: %s %s; %.0f kg as one load"):format(tostring(ok), tostring(why or ""), vehicle.state(id).load or 0))
  elseif f > O + 200 and id then
    local st = vehicle.state(id)
    local bump = (B.speedBumps.at or {})[1]
    local past = bump and st.pos.x > bump.pos.x + 4
    local kmh = (st.speed or 0) * 3.6
    -- holds the lane at z 14 heading +x (yaw 90); BUILD 13 Dec: the old gains (0.3, 1/30) swung it off the road to z 23
    local yawError = ((90 - st.yaw + 180) % 360) - 180
    local steer = math.max(-1, math.min(1, (st.pos.z - 14) * 0.08 - yawError / 40))
    if not past then
      vehicle.drive(id, { throttle = kmh < KMH and 1 or 0, brake = kmh > KMH + 4 and 0.4 or 0, steer = steer })
      if f % 30 == 0 then print(("TEST f%d: x %.1f, %.0f km/h"):format(f - O, st.pos.x, kmh)) end
      if bump and st.pos.x > bump.pos.x - 20 and not hitAt and f % 30 == 0 then report("loaded, before the bump") end
    else
      vehicle.drive(id, { throttle = 0, brake = 1, steer = steer })
      if not stopAt and math.abs(st.speed or 0) < 0.3 then stopAt = f end
    end
    if hitAt and f == hitAt + 60 then report("1 s after the bump") end
    if hitAt and f == hitAt + 120 then report("2 s after the bump") end
    if stopAt and f == stopAt + 90 then
      local list, kg = shared.pickup.load()
      local carried = st.load or 0
      local lying = 0
      for _, p in ipairs(carry.inside(Vec((bump and bump.pos.x or st.pos.x - 40) - 10, -1, 5), Vec(st.pos.x + 30, 3, 23))) do
        if p.mass > 10 then lying = lying + 1 end
      end
      print(("TEST stopped at x %.1f: %d pieces loose in the bed (%.0f kg) + %.0f kg as one load; %d brick-sized pieces in the road area (bed included)")
        :format(st.pos.x, #list, kg, carried, lying))
      shared.pickup.getOut()
      id = nil
    end
  end
end)
