-- speedbumps.lua (test, G439): the pickup with 440 kg of loose bricks (16) in its bed drives the road out of town
-- at KHY_OPTION_BUMP_KMH (65 by default) over the first speed bump (B.speedBumps.at[1]) and brakes after it.
-- TEST lines: its speed coming up to the bump, what the bump shook loose, how many pieces are still in the bed and how
-- many lie on the road once it has stopped, and the cost: the physics module's ms (profile.modules, average of 120
-- frames) and the frame ms (profile.frame) loaded before the bump and 1 s and 2 s after it (the loose pieces).
-- Runs: tests/run.sh speedbumps 2800 (1610 ends before the bump: the pickup starts 78 m back); KHY_OPTION_CARGO_NET=1 (the net: nothing comes loose); KHY_OPTION_BUMP_KMH=25
-- (under the safe speed); KHY_OPTION_SPEED_BUMPS=0 (no bumps: the before).
-- The bumps are off in the game until the phone cost is in (B.speedBumps.on = false); run.sh turns them on for this test.
local f, S, O = 0, shared.state, 520
local B = shared.balance
local id, hitAt, stopAt = nil, nil, nil
local bumpKmh -- how fast it really went over (the pickup tops out near 63 km/h)
local N = 16 -- 16 bricks of about 27 kg: 440 kg, under the pickup's 500 (24 were 660: "too heavy", it never drove off)
-- (G439 r5, BUILD 61bc88178: asked 70, the loaded pickup held 62-67 km/h. 65 is what it can hold; the verdict needs
-- B.speedBumps.fullKmh - 5 = 55.)
local KMH = tonumber(khy.option("bump_kmh") or "") or 65
local SBK = B.speedBumps or {}
local bricks = {} -- the bricks' bodies (G439 r5: followed through the bump)
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  local body = s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  if body then bricks[#bricks + 1] = body end
  return body
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
-- a world point in the pickup's own space (x right, y up from its middle, z forward)
local function toLocal(st, p)
  local r = math.rad(st.yaw or 0)
  local d = p - st.pos
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end
-- G439 r5 (BUILD 61bc88178: "16 pieces loose", then all 16 still in the bed and taken up again; the film shows them
-- jiggle, not fly): what the bump's push did to each brick. The first frame after it: their speed against the
-- pickup's, up and back (the push asks B.speedBumps.kick up and .lag back at full speed). Over the next 1.5 s: how high
-- over the bed floor they went, and how many got behind the tailgate. That tells the push (engine) from the
-- pickup braking under them (test) from the numbers (balance).
local watch -- { up, back, n, rise, behind = {} }
local function followBricks(st, first)
  if not (watch and st and st.pos) then return end
  local P = B.yard.pickup
  local fwd = st.forward or Vec(math.sin(math.rad(st.yaw or 0)), 0, math.cos(math.rad(st.yaw or 0)))
  local carV = fwd * (st.speed or 0)
  for _, body in ipairs(bricks) do
    local at = physics.position(body)
    if at then
      local l = toLocal(st, at)
      watch.rise = math.max(watch.rise, l.y - P.bedFloor)
      if l.z < P.rear then watch.behind[body] = true end
      if first then
        local v = physics.velocity(body) - carV
        watch.up, watch.back, watch.n = watch.up + v.y, watch.back - v:dot(fwd), watch.n + 1
      end
    end
  end
end
-- (G439 on town 1, 14 Dec: the old road out of town, B.speedBumps.at at z 14, lies under town 1's ground and has no road
-- there. The bump is town 1's first drempel (shared.speedBumps.list[1]: the yard avenue's), the pickup put RUN m before it
-- on its street, heading over it; the lane is the line through the drempel along its street.)
local RUN = 70
local bump -- { pos, fwd }
local function along(p) return Vec(p.x - bump.pos.x, 0, p.z - bump.pos.z):dot(bump.fwd) end
local function aside(p) local r = Vec(bump.fwd.z, 0, -bump.fwd.x); return Vec(p.x - bump.pos.x, 0, p.z - bump.pos.z):dot(r) end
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
  if not hitAt then watch = { up = 0, back = 0, n = 0, rise = -1, behind = {} } end
  hitAt = hitAt or f
  bumpKmh = bumpKmh or kmh
end)
hook.Add("Think", "zz_speedbumps", function()
  f = f + 1
  if f == O + 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
    print(("TEST speed %d km/h, cargo net %s, %d bumps"):format(KMH, tostring(S.cargoNet == true), #shared.speedBumps.list))
  elseif f == O + 190 then
    id = shared.pickup.id()
    if not id then return end
    -- (G439, BUILD 15ad44dee: physics 3.5 ms loaded vs 0.69 ms on the old road. The old road had no town; here the
    -- whole of town 1 is in the world. The same cost with the bed empty, 180 frames after the town went up, parted
    -- from the load's: what the bricks add is the loaded figure less this one. Taken BEFORE the pickup is put at the
    -- drempel: BUILD be78b53e6 had bricks dropped 140 frames after the reset and none in the bed (0 kg); they go in
    -- 10 frames after it, as when 438 kg rode (15ad44dee).)
    report("town 1, the bed empty, parked")
  elseif f == O + 200 then
    id = shared.pickup.id()
    bump = shared.speedBumps.list[1]
    if not (id and vehicle.state(id)) then print("TEST no pickup") return end
    if not bump then print("TEST FAIL no drempel (town 1 built? KHY_OPTION_SPEED_BUMPS=1?)"); id = nil; return end
    local start = bump.pos - bump.fwd * RUN
    vehicle.reset(id, Vec(start.x, 0.4, start.z), math.deg(math.atan(bump.fwd.x, bump.fwd.z)))
    print(("TEST drempel at (%.1f, %.1f) heading (%.0f, %.0f); the pickup %d m before it at (%.1f, %.1f)"):format(bump.pos.x, bump.pos.z,
      bump.fwd.x, bump.fwd.z, RUN, start.x, start.z))
  elseif f == O + 210 and id then
    local st = vehicle.state(id)
    local P = B.yard.pickup
    local k, made = 0, 0
    for layer = 0, 1 do for a = 0, 2 do for b = 0, 3 do
      k = k + 1
      if k <= N and piece(world(st, Vec(-0.55 + a * 0.55, P.bedFloor + 0.1 + layer * 0.16, P.rear + 0.3 + b * 0.5)), Vec(0.4, 0.12, 0.3), "brick") then
        made = made + 1
      end
    end end end
    -- (be78b53e6 had 0 in the bed at rest: where they were made and where the pickup stood, to see which went wrong)
    print(("TEST bricks made %d of %d over the bed; the pickup at (%.1f, %.2f, %.1f) yaw %.0f"):format(made, N, st.pos.x, st.pos.y, st.pos.z, st.yaw or 0))
  elseif f == O + 240 and id then
    local list, kg = shared.pickup.load()
    print(("TEST in the bed 30 frames after: %d pieces, %.0f kg"):format(#list, kg))
  elseif f == O + 340 and id then
    local list, kg = shared.pickup.load()
    print(("TEST in the bed at rest: %d pieces, %.0f kg"):format(#list, kg))
    local ok, why = shared.pickup.getIn({ drive = false })
    print(("TEST got in: %s %s; %.0f kg as one load"):format(tostring(ok), tostring(why or ""), vehicle.state(id).load or 0))
    -- (G439, BUILD 64bfb2a0a: it reached the drempel at 50 km/h, not 70: a loaded pickup does not get from standing to
    -- 70 km/h in the RUN m town 1's street has before it. It starts rolling at the test's speed, its load riding as one,
    -- and the throttle below holds it.)
    local st = vehicle.state(id)
    if st and st.forward and st.up then
      vehicle.follow(id, st.pos, st.forward, st.up, st.forward * (KMH / 3.6))
      print(("TEST rolling start at %d km/h, %.0f m before the drempel"):format(KMH, -along(st.pos)))
    end
  elseif f == O + 342 and id then
    -- (G439, BUILD a96545f02: the rolling start's jump from 0 to 70 km/h is a jolt, and a jolt lets the one load go
    -- loose (vehicle.load jolt): it reached the bump with 438 kg loose in the bed and 0 as one load, so the bump had
    -- nothing to shake out. The bed is taken up as one load again here, as getting in does.)
    local list = shared.pickup.load()
    local n, kg = shared.loadBed(id, list)
    print(("TEST after the rolling start: %s pieces, %s kg taken up as one load again; %.0f kg as one load now"):format(tostring(n),
      tostring(kg), vehicle.state(id).load or 0))
  elseif f > O + 340 and id then
    local st = vehicle.state(id)
    if hitAt and f <= hitAt + 90 then
      followBricks(st, f == hitAt + 1)
      if f == hitAt + 1 then
        local n = math.max(1, watch.n)
        print(("TEST the bump's push, first frame: %d bricks, against the pickup %.2f m/s up and %.2f m/s back (asked %.1f up, %.1f back)")
          :format(watch.n, watch.up / n, watch.back / n, SBK.kick or 3.5, SBK.lag or 4))
      elseif f == hitAt + 90 then
        local behind = 0
        for _ in pairs(watch.behind) do behind = behind + 1 end
        print(("TEST 90 frames after the bump: the bricks rose up to %.2f m over the bed floor (its sides %.2f); %d of %d got behind the tailgate")
          :format(watch.rise, B.yard.pickup.bedWall or 0.4, behind, #bricks))
      end
    end
    -- (G439 r5: braking at once after the drempel slowed the pickup under the flying bricks as fast as the push sent
    -- them back (it stopped 26 m on, about 5 m/s^2): they came down in the bed again. It holds its speed 90 frames first, as a
    -- driver who does not slow for the drempel would.)
    local past = along(st.pos) > 4 and (not hitAt or f > hitAt + 90)
    local kmh = (st.speed or 0) * 3.6
    -- holds the lane through the drempel along its street; BUILD 13 Dec: the old gains (0.3, 1/30) swung it off the road
    local yawError = ((math.deg(math.atan(bump.fwd.x, bump.fwd.z)) - st.yaw + 180) % 360) - 180
    local steer = math.max(-1, math.min(1, aside(st.pos) * 0.08 - yawError / 40))
    if not past then
      vehicle.drive(id, { throttle = kmh < KMH and 1 or 0, brake = kmh > KMH + 4 and 0.4 or 0, steer = steer })
      if f % 30 == 0 then print(("TEST f%d: %.1f m to the drempel, %.1f m off the lane, %.0f km/h"):format(f - O, -along(st.pos), aside(st.pos), kmh)) end
      if along(st.pos) > -20 and not hitAt and f % 30 == 0 then report("loaded, before the bump") end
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
      -- the road from 10 m before the drempel to 30 m past where it stopped, 9 m either side (drempels lie along x or z)
      local a, b = bump.pos - bump.fwd * 10, st.pos + bump.fwd * 30
      local lo = Vec(math.min(a.x, b.x) - 9, -1, math.min(a.z, b.z) - 9)
      local hi = Vec(math.max(a.x, b.x) + 9, 3, math.max(a.z, b.z) + 9)
      for _, p in ipairs(carry.inside(lo, hi)) do
        if p.mass > 10 then lying = lying + 1 end
      end
      print(("TEST stopped %.1f m past the drempel: %d pieces loose in the bed (%.0f kg) + %.0f kg as one load; %d brick-sized pieces in the road area (bed included)")
        :format(along(st.pos), #list, kg, carried, lying))
      -- what the row asks (Kees 8 Dec: over a drempel fast the load bounces out; the cargo net keeps it in)
      local out = math.max(0, lying - #list)
      local fast = (SBK.fullKmh or 60) - 5
      local at = bumpKmh or 0
      local verdict
      if S.cargoNet then verdict = (out == 0 and #list == 0) and "PASS" or "FAIL"
      elseif at >= fast then verdict = out > 0 and "PASS" or "FAIL"
      elseif at <= (SBK.safeKmh or 30) then verdict = out == 0 and "PASS" or "FAIL"
      else verdict = "INFO" end -- between the safe speed and full: some may come out
      print(("TEST %s %s at %.0f km/h: %d bricks out on the road (cargo net %s)"):format(verdict,
        S.cargoNet and "the net keeps the load in" or (at >= fast and "the load bounces out" or (verdict == "INFO" and "a part kick" or "the load stays in under the safe speed")),
        at, out, tostring(S.cargoNet == true)))
      shared.pickup.getOut()
      id = nil
    end
  end
end)
