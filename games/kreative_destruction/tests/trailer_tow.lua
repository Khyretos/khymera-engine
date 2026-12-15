-- trailer_tow.lua (test, G435): the pickup with its aanhanger (bought: S.vehicles.trailer) on the town's road, three
-- pieces in the aanhanger's bed. You drive the road to the yard (a simple steer toward the road's points): the aanhanger
-- stays on the hitch, follows round the corner and keeps its load; at the yard it is unhitched and stays put.
-- TEST lines (--frames 2400; the run starts at f520, after the cloud's "Getting the site ready"): the trailer, hitched
-- or not, the gap between the hitch points, the load. Shots (camera held above and behind the pair): f650 parked,
-- f1200 on the road, f1600 round the corner, f2390 unhitched at the yard.
-- (G711: on town 1 the way is its streets from the pickup's parking to the yard, about 900 m, longer than the run: it
-- ends where the run's time does, after the first corner or two; "TEST fN at the way's point" lines give each corner's
-- frame for the shots. KHY_OPTION_TOWN_LAYOUT=old: the old road to the yard, as before.)
local id, tid, pts, leg = nil, nil, nil, 1
local f, S, O = 0, shared.state, 520
local SHOTS = { 650, 1200, 1600, 2390 }
local function shotCam()
  for _, at in ipairs(SHOTS) do
    if f >= at - 8 and f <= at + 1 and tid then
      local a, b = vehicle.state(id), vehicle.state(tid)
      local mid = (a.pos + b.pos) * 0.5
      local r = math.rad(a.yaw or 0)
      local side = Vec(math.cos(r), 0, -math.sin(r))
      camera.hold(mid + side * 9 + Vec(0, 7, 0) - Vec(math.sin(r), 0, math.cos(r)) * 4, mid + Vec(0, 0.6, 0), { blend = 0 })
      return
    elseif f == at + 2 then
      camera.release(0)
    end
  end
end
local worst, turnMax, tidAt = 0, 0, nil
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
-- the gap between the pickup's tow ball and the trailer's drawbar eye (vehicle.state hitchGap: ~0 while the joint
-- holds) and how far the trailer is turned from the pickup
local function gap()
  local a, b = vehicle.state(id), vehicle.state(tid)
  if not (a and b) then return -1, 0 end
  return b.hitchGap or -1, ((a.yaw - b.yaw + 180) % 360) - 180
end
hook.Add("Think", "zz_trailer_tow", function()
  f = f + 1
  shotCam()
  local T = shared.balance.yard.trailer
  if f == O + 10 then
    S.yardAccess, S.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 60 then
    id, tid = shared.pickup.id(), shared.trailer.id()
    local st, tt = id and vehicle.state(id), tid and vehicle.state(tid)
    print(("TEST pickup %s, trailer %s at %s yaw %.0f, hitched to %s, wheels on the ground %s"):format(tostring(id), tostring(tid),
      tostring(tt and tt.pos), tt and tt.yaw or -1, tostring(tt and tt.towedBy), tostring(tt and tt.wheelsOnGround)))
    if st and tt then
      local mid = T.rear + T.bed / 2
      piece(world(tt, Vec(0.3, T.bedFloor + 0.15, mid - 0.6)), Vec(0.3, 0.1, 1.0), "wood")
      piece(world(tt, Vec(-0.4, T.bedFloor + 0.15, mid)), Vec(0.12, 0.12, 0.8), "steel")
      piece(world(tt, Vec(0.3, T.bedFloor + 0.25, mid + 0.6)), Vec(0.4, 0.25, 0.3), "brick")
    end
  elseif f == O + 120 then
    local list, kg = shared.trailer.load()
    print(("TEST loaded in town: %d pieces, %.1f kg in the aanhanger"):format(#list, kg))
  elseif f == O + 140 and id then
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
  elseif f > O + 140 and f < 2200 and id and pts then
    local st = vehicle.state(id)
    local to = pts[leg]
    if to and Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length() < 5 then
      leg = leg + 1; to = pts[leg]
      print(("TEST f%d at the way's point %d, on to %d"):format(f, leg - 1, leg)) -- (the corners' frames, for the shots)
    end
    if to and f < 2050 then
      local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
      local diff = ((aim - st.yaw + 180) % 360) - 180
      local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
      local want = (math.abs(diff) > 20 or (dist < 18 and pts[leg + 1])) and 4 or 9
      local speed = st.speed or 0
      vehicle.drive(id, { throttle = speed < want and 0.6 or 0, brake = speed > want + 1.5 and 0.6 or 0, steer = math.max(-1, math.min(1, -diff / 30)) })
    else
      vehicle.drive(id, { throttle = 0, brake = 1 })
    end
    local g, turn = gap()
    worst = math.max(worst, g)
    turnMax = math.max(turnMax, math.abs(turn or 0))
    if f % 60 == 0 then
      local tt = vehicle.state(tid)
      local _, kg = shared.trailer.load()
      kg = kg + (tt.load or 0) -- G449: towed, the bed's pieces are one load (vehicle.state .load), not loose
      print(("TEST f%d pickup %s speed %.1f, trailer %s hitched %s, gap %.3f m, turned %.0f deg, load %.1f kg"):format(f, tostring(st.pos),
        st.speed or 0, tostring(tt.pos), tostring(tt.towedBy), g, turn or 0, kg))
    end
  elseif f == 2200 and id then
    -- braked since f2050: both stand still before the aanhanger comes off
    print(("TEST stopped: pickup speed %.2f, trailer speed %.2f"):format(vehicle.state(id).speed or 0, vehicle.state(tid).speed or 0))
    vehicle.drive(id, { throttle = 0, brake = 1, handBrake = 1 })
    shared.pickup.getOut()
    local list, kg = shared.trailer.load()
    print(("TEST at the end of the drive: %d pieces, %.1f kg in the aanhanger; worst hitch gap %.3f m, most turned %.0f deg"):format(#list, kg, worst, turnMax))
    vehicle.unhitch(tid)
    tidAt = vehicle.state(tid).pos
  elseif f == 2380 and tid then
    local tt = vehicle.state(tid)
    -- it drops onto its drawbar (its origin, the tip, goes down ~0.6 m): rolling is what counts, along the ground
    local rolled = Vec(tt.pos.x - tidAt.x, 0, tt.pos.z - tidAt.z):length()
    print(("TEST unhitched: towedBy %s, rolled %.2f m, nose down %.2f m"):format(tostring(tt.towedBy), rolled, tidAt.y - tt.pos.y))
    local list, kg = shared.trailer.load()
    for _, p in ipairs(carry.inside(tt.pos - Vec(8, 2, 8), tt.pos + Vec(8, 4, 8))) do
      local d, r = p.pos - tt.pos, math.rad(tt.yaw or 0)
      print(("TEST piece %.0f kg at %s, in the trailer's frame x %.2f y %.2f z %.2f"):format(p.mass, tostring(p.pos),
        d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r)))
    end
    local ok = worst < 0.15 and kg > 5 and tt.towedBy == nil and turnMax > 20 and rolled < 0.3 and tidAt.y - tt.pos.y > -0.1 -- level or on its drawbar, never tipped onto its tail
    print("TEST " .. (ok and "PASS" or "FAIL") .. (" trailer_tow (gap %.3f, load %.1f kg, turned %.0f)"):format(worst, kg, turnMax))
  end
end)
