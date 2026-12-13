-- vehicle_loader.lua (test, G443): the mini loader goes up the aanhanger's ramp, is strapped down, rides along behind the
-- pickup, and comes down the ramp at the other end. On town 1's yard avenue (rule: vehicles on a street or the yard only;
-- between the cross street and the avenue's drempel, on town 1's ground; was the old yard road at z 14, which has no ground
-- in town 1, BUILD batch 5): the pickup facing toward the cross street with the big aanhanger hitched behind it, the loader
-- 6 m behind the ramp's foot. The ramp out, the loader driven up to the deck's middle, out of it (strapped), the ramp in; the pickup drives
-- 15 m on along the road and stops; the ramp out, into the loader (straps off), backed down the ramp and 4 m on.
-- TEST lines: where each stands, the loader on the deck and how far it moved on it during the drive, strapped, the end.
-- KHY_OPTION_VEHICLE_LOADER=0 (the before): no straps; the loader slides about on the deck or falls off as the trailer moves.
-- tests/run.sh vehicle_loader 2400. Shots: f400 the loader at the ramp's foot, f700 going up, f1000 on the deck strapped,
-- f1400 towed, f1900 coming down, f2300 down.
local f, S = 0, shared.state
local KIND = "Mini loader"
local phase, at = "setup", 0
local pid, tid, lid, T
local onDeckAt -- the loader's place in the trailer's own space when it was strapped
local PICKUP_Z, YAW = 512, 180 -- m along town 1's yard avenue (its own space: drempel 556, cross street 453.6); yaw 180: -z
local TOW = 15 -- m the pickup tows the loaded aanhanger on
local towFrom -- where the pickup was when it set off
-- A place on town 1's yard avenue, `z` m along it in town 1's own space (levels/town1.layout.json), in the world.
local function avenue(z)
  local L = shared.town1 and shared.town1.layout
  if not (L and L.origin and L.streets) then return nil end
  for _, st in ipairs(L.streets) do
    if st.id == "yard_avenue" then return Vec(L.origin[1] + st.points[1][1], 0, L.origin[3] + z) end
  end
end
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function yawVecs(yaw)
  local r = math.rad(yaw or 0)
  return Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
end
local function toLocal(st, p)
  local d = p - st.pos
  if st.right then return Vec(d:dot(st.right), d:dot(st.up), d:dot(st.forward)) end
  local r = math.rad(st.yaw or 0)
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end
local function side(st, back, up)
  local fwd, left = yawVecs(st.yaw)
  camera.hold(st.pos + left * 9 + fwd * back + Vec(0, up or 3.5, 0), st.pos + fwd * back + Vec(0, 0.8, 0), { blend = 0.4 })
end
hook.Add("VehicleLoader", "zz_vehicle_loader", function(what, kind) log("VehicleLoader %s %s at f%d", what, kind, f) end)
hook.Add("Think", "zz_vehicle_loader", function()
  f = f + 1
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true, trailer = "big" }
    shared.yard.enter()
    local ids = shared.town1 and shared.town1.build and shared.town1.build()
    log("town 1 built: %d houses", ids and #ids or -1)
    if shared.pickup.spawn then shared.pickup.spawn() end
  elseif f == 60 then
    pid, tid = shared.pickup.id(), shared.trailer.id()
    if not (pid and tid) then log("FAIL vehicle_loader: no pickup (%s) or aanhanger (%s)", tostring(pid), tostring(tid)) phase = "end" return end
    T = shared.balance.yard.trailer
    -- on town 1's yard avenue, facing along it
    local at = avenue(PICKUP_Z)
    if not at then log("FAIL vehicle_loader: no town 1 yard avenue") phase = "end" return end
    vehicle.unhitch(tid)
    vehicle.reset(pid, at + Vec(0, 0.4, 0), YAW)
    vehicle.drive(pid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
    local ok, why = vehicle.hitch(pid, tid)
    log("pickup at %s, aanhanger hitched again: %s %s", tostring(vehicle.state(pid).pos), tostring(ok), tostring(why or ""))
  elseif f == 120 then
    local ts = vehicle.state(tid)
    local fwd = yawVecs(ts.yaw)
    local foot = ts.pos + fwd * ((T.rear or -6.4) - (T.ramp and T.ramp.length or 2.6))
    local start = Vec(foot.x, 0, foot.z) - fwd * 6
    local ok, why = shared.fleet.spawn(KIND, start, ts.yaw)
    lid = ok and shared.fleet.list()[KIND] and shared.fleet.list()[KIND].id
    log("aanhanger at %s yaw %.0f; ramp foot %s; loader %s at %s (%s)", tostring(ts.pos), ts.yaw, tostring(foot), tostring(lid), tostring(start), tostring(why or "ok"))
    if not lid then log("FAIL vehicle_loader: no mini loader") phase = "end" return end
    local t, rwhy = vehicle.ramp(tid, true)
    log("ramp out: %s %s", tostring(t), tostring(rwhy or ""))
    side(ts, -8)
    phase, at = "up", f + 150
  elseif phase == "up" and f == at then
    local ok, why = shared.fleet.getIn(KIND, { drive = false })
    log("into the loader: %s %s (ramp %.2f)", tostring(ok), tostring(why or ""), vehicle.state(tid).ramp or -1)
  elseif phase == "up" and f > at then
    local ts, ls = vehicle.state(tid), vehicle.state(lid)
    local l = toLocal(ts, ls.pos)
    local mid = (T.rear or -6.4) + (T.bed or 4.4) / 2
    local diff = ((ts.yaw - ls.yaw + 180) % 360) - 180
    local speed = ls.speed or 0
    if l.z < mid - 0.1 then
      -- full throttle while it is held up (BUILD on 0bcb45b9a: at 0.5 it stalled on the ramp at z -8.07, behind the deck's
      -- rear end -6.4, for 15 s, and was never strapped)
      local th = speed < 0.4 and 1 or (speed < 1.2 and 0.5 or 0)
      vehicle.drive(lid, { throttle = th, brake = 0, steer = math.max(-1, math.min(1, -diff / 20 - l.x * 0.8)) })
    else
      vehicle.drive(lid, { throttle = 0, brake = 1 })
    end
    if f % 30 == 0 then log("f%d loader in the aanhanger's space x %.2f y %.2f z %.2f (deck middle z %.2f), speed %.2f", f, l.x, l.y, l.z, mid, speed) end
    if (l.z >= mid - 0.1 and math.abs(speed) < 0.1) or f > at + 900 then
      shared.fleet.getOut()
      log("out of the loader at f%d: on the deck %s, strapped to %s", f, tostring(shared.vehicleLoader and shared.vehicleLoader.onDeck(KIND)),
          tostring(shared.vehicleLoader and shared.vehicleLoader.strapped(KIND)))
      if not (shared.vehicleLoader and shared.vehicleLoader.strapped(KIND)) and khy.option("vehicle_loader") ~= "0" then log("FAIL vehicle_loader: not strapped down on the deck") end
      onDeckAt = l
      vehicle.ramp(tid, false)
      side(ts, -4)
      phase, at = "tow", f + 120
    end
  elseif phase == "tow" and f == at then
    local ok, why = shared.pickup.getIn({ drive = false })
    towFrom = vehicle.state(pid).pos
    log("into the pickup: %s %s", tostring(ok), tostring(why or ""))
  elseif phase == "tow" and f > at then
    local ps, ts, ls = vehicle.state(pid), vehicle.state(tid), vehicle.state(lid)
    local l = toLocal(ts, ls.pos)
    local moved = Vec(l.x - onDeckAt.x, l.y - onDeckAt.y, l.z - onDeckAt.z):length()
    local towed = towFrom and (ps.pos - towFrom):length() or 0
    if towed < TOW then
      vehicle.drive(pid, { throttle = (ps.speed or 0) < 3 and 0.5 or 0, brake = 0, steer = 0 })
    else
      vehicle.drive(pid, { throttle = 0, brake = 1 })
    end
    if f % 30 == 0 then
      log("f%d towing: pickup %s speed %.1f; loader %.2f m from where it was strapped on the deck (x %+.2f y %+.2f z %+.2f in the aanhanger's space; strapped %s, on the deck %s)",
          f, tostring(ps.pos), ps.speed or 0, moved, l.x - onDeckAt.x, l.y - onDeckAt.y, l.z - onDeckAt.z,
          tostring(shared.vehicleLoader and shared.vehicleLoader.strapped(KIND)), tostring(shared.vehicleLoader and shared.vehicleLoader.onDeck(KIND)))
      side(ts, -4, 4)
    end
    if (towed >= TOW and math.abs(ps.speed or 0) < 0.1) or f > at + 900 then
      shared.pickup.getOut()
      log("stopped at f%d: loader %.2f m from where it was strapped (on the deck %s)", f, moved, tostring(shared.vehicleLoader and shared.vehicleLoader.onDeck(KIND)))
      if moved > 0.25 and khy.option("vehicle_loader") ~= "0" then log("FAIL vehicle_loader: the loader moved on the deck while towed") end
      local t, why = vehicle.ramp(tid, true)
      log("ramp out: %s %s", tostring(t), tostring(why or ""))
      phase, at = "down", f + 150
    end
  elseif phase == "down" and f == at then
    local ok, why = shared.fleet.getIn(KIND, { drive = false })
    log("into the loader: %s %s; strapped %s", tostring(ok), tostring(why or ""), tostring(shared.vehicleLoader and shared.vehicleLoader.strapped(KIND)))
    side(vehicle.state(tid), -8)
  elseif phase == "down" and f > at then
    local ts, ls = vehicle.state(tid), vehicle.state(lid)
    local l = toLocal(ts, ls.pos)
    local foot = (T.rear or -6.4) - (T.ramp and T.ramp.length or 2.6)
    local speed = ls.speed or 0
    local diff = ((ts.yaw - ls.yaw + 180) % 360) - 180
    if l.z > foot - 4 then
      vehicle.drive(lid, { throttle = speed > -1.0 and -0.5 or 0, brake = 0, steer = math.max(-1, math.min(1, diff / 20 + l.x * 0.8)) })
    else
      vehicle.drive(lid, { throttle = 0, brake = 1 })
    end
    if f % 30 == 0 then log("f%d backing down: loader z %.2f y %.2f (ramp foot z %.2f), speed %.2f", f, l.z, l.y, foot, speed) end
    if (l.z <= foot - 4 and math.abs(speed) < 0.1) or f > at + 900 then
      shared.fleet.getOut()
      log("end at f%d: loader at %s, %.2f m behind the ramp's foot, %.2f m up from the trailer's middle; on the deck %s",
          f, tostring(ls.pos), foot - l.z, l.y, tostring(shared.vehicleLoader and shared.vehicleLoader.onDeck(KIND)))
      if l.z > foot then log("FAIL vehicle_loader: the loader did not come down the ramp") end
      camera.release(0.5)
      phase = "end"
    end
  end
  if phase == "end" then phase = "over"; log("vehicle_loader done at f%d", f) end
end)
