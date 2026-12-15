-- pickup_drive.lua (test, G304): your pickup on the town's road, three pieces in its open bed (wood, steel, brick), you
-- get in and it drives the road to the yard (a simple steer toward the road's points), you get out there. TEST lines:
-- (--frames 1800) the pickup, the load before and after, its way every 60 frames. Shots: f130 loaded, f600 on the road, f1080 round the corner, f1790 at the yard.
-- (G711: on town 1 the way is its streets from the pickup's parking to the yard, about 900 m, longer than the run: it
-- ends where the run's time does, after the first corner or two; "TEST fN at the way's point" lines give each corner's
-- frame for the shots. KHY_OPTION_TOWN_LAYOUT=old: the old road to the yard, as before.)
local f, S = 0, shared.state
local id, pts, leg = nil, nil, 1
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function world(st, l)
  local r = math.rad(st.yaw or 0)
  return st.pos + Vec(l.x * math.cos(r) + l.z * math.sin(r), l.y, -l.x * math.sin(r) + l.z * math.cos(r))
end
hook.Add("Think", "zz_pickup_drive", function()
  f = f + 1
  local P = shared.balance.yard.pickup
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
  elseif f == 60 then
    id = shared.pickup.id()
    local st = id and vehicle.state(id)
    print(("TEST pickup %s at %s yaw %.0f, wheels on the ground %s"):format(tostring(id), tostring(st and st.pos), st and st.yaw or -1, tostring(st and st.wheelsOnGround)))
    if st then
      local mid = P.rear + P.bed / 2
      piece(world(st, Vec(0.3, P.bedFloor + 0.15, mid - 0.4)), Vec(0.3, 0.1, 1.0), "wood")
      piece(world(st, Vec(-0.4, P.bedFloor + 0.15, mid)), Vec(0.12, 0.12, 0.8), "steel")
      piece(world(st, Vec(0.3, P.bedFloor + 0.25, mid + 0.5)), Vec(0.4, 0.25, 0.3), "brick")
    end
  elseif f == 120 then
    local list, kg = shared.pickup.load()
    print(("TEST loaded in town: %d pieces, %.1f kg"):format(#list, kg))
  elseif f >= 121 and f <= 130 and id then
    local st = vehicle.state(id)
    camera.hold(st.pos + Vec(-4, 6, 5), st.pos + Vec(0, 1, 0), { blend = 0 })
  elseif f == 140 and id then
    camera.release(0)
    local ok, why = shared.pickup.getIn({ drive = false })
    print(("TEST got in: %s %s, riding %s"):format(tostring(ok), tostring(why or ""), tostring(shared.pickup.riding())))
    -- G711: town 1's streets from where it stands to the yard (shared.town1.route); the old road with
    -- KHY_OPTION_TOWN_LAYOUT=old
    pts = khy.option("town_layout") ~= "old" and shared.town1 and shared.town1.route and shared.town1.route(vehicle.state(id).pos) or nil
    if not pts then
      pts = {}
      for _, r in ipairs(shared.balance.yard.road) do pts[#pts + 1] = r.to end
    end
    for i, p in ipairs(pts) do print(("TEST the way %d: %s"):format(i, tostring(p))) end
  elseif f > 140 and id and pts then
    local st = vehicle.state(id)
    local to = pts[leg]
    if to and Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length() < 5 then
      leg = leg + 1; to = pts[leg]
      print(("TEST f%d at the way's point %d, on to %d"):format(f, leg - 1, leg)) -- (the corners' frames, for the shots)
    end
    if to then
      local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
      local diff = ((aim - st.yaw + 180) % 360) - 180
      -- a driver's pace: 9 m/s on the straight, 4 m/s into a corner (within 18 m of a road point) or while turning
      local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
      local want = (math.abs(diff) > 20 or (dist < 18 and pts[leg + 1])) and 4 or 9
      local speed = st.speed or 0
      vehicle.drive(id, { throttle = speed < want and 0.6 or 0, brake = speed > want + 1.5 and 0.6 or 0,
                          steer = math.max(-1, math.min(1, -diff / 30)) }) -- (steer -1, the car's left, makes its yaw grow)
    else
      vehicle.drive(id, { throttle = 0, brake = 1 })
    end
    if f % 20 == 0 and camera.forward then -- G493: where the ride camera looks against where the pickup points
      local cf = camera.forward()
      local camYaw = math.deg(math.atan(cf.x, cf.z))
      print(("TEST cam f%d pickup yaw %.0f, camera yaw %.0f, off %.0f"):format(f, st.yaw, camYaw, ((camYaw - st.yaw + 180) % 360) - 180))
    end
    if f % 60 == 0 then
      local _, kg = shared.pickup.load()
      kg = kg + (st.load or 0) -- G449: while you ride, the bed's pieces are one load (vehicle.state .load), not loose
      print(("TEST f%d at %s yaw %.0f speed %.1f m/s, leg %d, load %.1f kg"):format(f, tostring(st.pos), st.yaw, st.speed or 0, leg, kg))
    end
    if f == 1780 then
      local list, kg = shared.pickup.load()
      print(("TEST at the end of the drive: %d pieces, %.1f kg in the bed; pickup at %s"):format(#list, kg, tostring(st.pos)))
      shared.pickup.getOut()
      print(("TEST got out, riding %s, player at %s"):format(tostring(shared.pickup.riding()), tostring(player.position())))
    end
  end
end)
