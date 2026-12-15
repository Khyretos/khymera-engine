-- pickup_load.lua (test, G449): the pickup's bed full of loose pieces (40 wood blocks), you get in and drive the road
-- to the yard (a simple steer toward the road's points), you get out there. With the load on (B.load, the default)
-- the bed rides as one load while you drive and is loose again when you get out; KHY_OPTION_LOAD=0 the before run
-- (B.load.on = false: every piece rides loose). tests/run.sh pickup_load 1900 (the run starts at f520, after the
-- cloud's "Getting the site ready"). TEST lines: the pieces in the bed before, while driving and after; the physics
-- module's ms (profile.modules, average of 120 frames) standing loaded and on the road; the awake bodies.
-- (G711: on town 1 the way is its streets from the pickup's parking to the yard, about 900 m, longer than the run: it
-- ends where the run's time does, after the first corner or two; "TEST fN at the way's point" lines give each corner's
-- frame for the shots. KHY_OPTION_TOWN_LAYOUT=old: the old road to the yard, as before.)
local f, S, O = 0, shared.state, 520
local id, pts, leg = nil, nil, 1
local useLoad = khy.option("load") ~= "0"
local N = 40
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
local listed = false
local function physicsMs()
  local list = profile.modules(64)
  if not listed then
    listed = true
    local names = {}
    for _, m in ipairs(list) do names[#names + 1] = ("%s %.2f"):format(m.name, m.avg) end
    print("TEST modules: " .. table.concat(names, ", "))
  end
  for _, m in ipairs(list) do
    local n = m.name:lower()
    if n:find("rigid") or n:find("jolt") or n:find("physics") then return m.avg, m.name end
  end
  return -1, "-"
end
local function report(what)
  local ms, name = physicsMs()
  local _, kg = shared.pickup.load()
  local st = vehicle.state(id)
  print(("TEST %s f%d: %s %.3f ms (avg 120 frames), bed %.0f kg loose + %.0f kg as one load (%d pieces), speed %.1f m/s")
    :format(what, f - O, name, ms, kg, st.load or 0, st.loadPieces or 0, st.speed or 0))
end
hook.Add("Think", "zz_pickup_load", function()
  f = f + 1
  local P = shared.balance.yard.pickup
  if f == O + 10 then
    shared.balance.load = shared.balance.load or {}
    shared.balance.load.on = useLoad
    print(("TEST the load %s (B.load.on)"):format(useLoad and "on" or "off"))
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
  elseif f == O + 60 then
    id = shared.pickup.id()
    local st = id and vehicle.state(id)
    if not st then print("TEST no pickup") return end
    -- 40 blocks in two layers: 4 across, 5 along, 2 high
    local k = 0
    for layer = 0, 1 do for a = 0, 3 do for b = 0, 4 do
      k = k + 1
      if k <= N then
        local l = Vec(-0.6 + a * 0.4, P.bedFloor + 0.1 + layer * 0.2, P.rear + 0.25 + b * 0.4)
        piece(world(st, l), Vec(0.3, 0.12, 0.3), "wood")
      end
    end end end
  elseif f == O + 200 then
    local list, kg = shared.pickup.load()
    print(("TEST in the bed at rest: %d pieces, %.1f kg"):format(#list, kg))
    report("standing, loose")
    local ok, why = shared.pickup.getIn({ drive = false })
    print(("TEST got in: %s %s"):format(tostring(ok), tostring(why or "")))
    -- G711: town 1's streets from where it stands to the yard (shared.town1.route); the old road with
    -- KHY_OPTION_TOWN_LAYOUT=old
    pts = khy.option("town_layout") ~= "old" and shared.town1 and shared.town1.route and shared.town1.route(vehicle.state(id).pos) or nil
    if not pts then
      pts = {}
      for _, r in ipairs(shared.balance.yard.road) do pts[#pts + 1] = r.to end
    end
    for i, p in ipairs(pts) do print(("TEST the way %d: %s"):format(i, tostring(p))) end
  elseif f > O + 200 and id and pts then
    local st = vehicle.state(id)
    local to = pts[leg]
    if to and Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length() < 5 then
      leg = leg + 1; to = pts[leg]
      print(("TEST f%d at the way's point %d, on to %d"):format(f, leg - 1, leg)) -- (the corners' frames, for the shots)
    end
    if to and f < O + 1300 then
      local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
      local diff = ((aim - st.yaw + 180) % 360) - 180
      local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
      local want = (math.abs(diff) > 20 or (dist < 18 and pts[leg + 1])) and 4 or 9
      local speed = st.speed or 0
      vehicle.drive(id, { throttle = speed < want and 0.6 or 0, brake = speed > want + 1.5 and 0.6 or 0,
                          steer = math.max(-1, math.min(1, -diff / 30)) })
    else
      vehicle.drive(id, { throttle = 0, brake = 1 })
    end
    if f == O + 500 or f == O + 800 or f == O + 1100 then report("driving") end
    if f == O + 1300 then report("stopped") end
    if f == O + 1360 then
      shared.pickup.getOut()
      local list, kg = shared.pickup.load()
      print(("TEST got out: %d pieces, %.1f kg loose in the bed; %.0f kg still as one load"):format(#list, kg, vehicle.state(id).load or 0))
    end
    if f == O + 1360 + 15 then
      local list, kg = shared.pickup.load()
      local ok = #list >= N - 2
      print(("TEST at the end of the drive, settled: %d of %d pieces in the bed (%.1f kg)"):format(#list, N, kg))
      print(("TEST load: %s"):format(ok and "PASS" or "FAIL (pieces lost on the way)"))
    end
  end
end)
