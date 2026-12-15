-- vehicle_wheels.lua (test, G724): every wheel of every multi-axle vehicle turns while it drives (Kees 13 Dec: the
-- container truck's middle wheels did not seem to rotate). On town 1's yard avenue (rule: vehicles on a street or the
-- yard only), one vehicle at a time, each 20 m further along the avenue than the last (they drive away from the ones
-- already parked): out with shared.fleet.spawn, in, driven 8 m at about 4 m/s, braked, out.
-- TEST lines per vehicle: its wheel count, then every 10 frames while it drives each wheel's spin (rad/s, from
-- vehicle.state wheels) and whether it is on the ground; the verdict names any wheel that stood still on the ground.
-- The film: a camera held beside the vehicle's back half (where the middle axle is), moving with it; for 20 frames of
-- each drive the drawn look (the container truck's DumpsterTray, the tipper's tray) is hidden, so the shots tell a wheel
-- the engine turns from art of the look drawn over it.
-- KHY_OPTION_VWHEELS_LIST="Container truck,Flatbed": only those kinds.
-- tests/run.sh vehicle_wheels 1250. Shots per vehicle k = 0, 1, 2, ... (F = 60 + 220 k): F+140 with the look, F+165
-- without it (Container truck k 0: f200 and f225; Small tipper k 1: f420 and f445).
local f, S = 0, shared.state
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local KINDS = { "Container truck", "Small tipper", "Flatbed", "Semi tipper", "Wheel loader" }
do
  local o = khy.option and khy.option("vwheels_list")
  if o and o ~= "" then
    KINDS = {}
    for k in o:gmatch("[^,]+") do KINDS[#KINDS + 1] = k:match("^%s*(.-)%s*$") end
  end
end
local START, STEP, DRIVE, SLOT = 548, 20, 8, 220 -- m along town 1's yard avenue (its own space: drempel 556, cross street 453.6); frames a vehicle
local YAW = 180 -- toward the cross street (-z)
local MIN_SPIN = 1.0 -- rad/s: a wheel on the ground at over 2 m/s turns at least this (a 0.67 m wheel at 2 m/s: 3 rad/s)
-- A place on town 1's yard avenue, `z` m along it in town 1's own space (levels/town1.layout.json), in the world.
local function avenue(z)
  local L = shared.town1 and shared.town1.layout
  if not (L and L.origin and L.streets) then return nil end
  for _, st in ipairs(L.streets) do
    if st.id == "yard_avenue" then return Vec(L.origin[1] + st.points[1][1], 0, L.origin[3] + z) end
  end
end
local cur -- { kind, id, from, still = {wheel = frames seen still on the ground while moving}, seen, n, look }
local failed, done = {}, {}
local function begin(k)
  local kind = KINDS[k]
  local at = avenue(START - STEP * (k - 1))
  if not at then log("FAIL vehicle_wheels: no town 1 yard avenue") return nil end
  local ok, why = shared.fleet.spawn(kind, at, YAW)
  local v = shared.fleet.list()[kind]
  if not (ok and v and v.id) then log("vwheels %s: not out (%s)", kind, tostring(why)) return nil end
  local st = vehicle.state(v.id)
  local n = st.wheels and #st.wheels or 0
  log("vwheels %s: out at %s, %d wheel(s)%s%s", kind, tostring(st.pos), n, v.standIn and ", the pickup stands in" or "",
      v.look and ", drawn with a look" or "")
  if not st.wheels then log("FAIL vehicle_wheels: vehicle.state has no 'wheels' (engine without G724)") end
  return { kind = kind, id = v.id, from = st.pos, still = {}, seen = 0, n = n, look = v.look and v.look.inst, standIn = v.standIn }
end
local function beside(st)
  -- 6 m off its left side, 1.2 m up, level with a point 1.5 m behind its middle (a truck's middle axle), moving with it
  local r = math.rad(st.yaw or 0)
  local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
  local at = st.pos - fwd * 1.5
  camera.hold(at + left * 6 + Vec(0, 1.2, 0), at + Vec(0, 0.6, 0), { blend = 0 })
end
local function finish()
  if not cur then return end
  local bad = {}
  for i = 1, cur.n do
    if (cur.still[i] or 0) * 2 >= cur.seen and cur.seen > 0 then bad[#bad + 1] = tostring(i) end
  end
  local moved = (vehicle.state(cur.id).pos - cur.from):length()
  log("vwheels %s: drove %.1f m, %d sample(s) over 2 m/s, still wheel(s): %s", cur.kind, moved, cur.seen, #bad > 0 and table.concat(bad, " ") or "none")
  if cur.seen == 0 then failed[#failed + 1] = cur.kind .. " (never over 2 m/s)"
  elseif #bad > 0 then failed[#failed + 1] = cur.kind .. " wheel(s) " .. table.concat(bad, " ") end
  done[#done + 1] = cur.kind
  cur = nil
end
hook.Add("Think", "zz_vehicle_wheels", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.yardAccess = true
    shared.yard.enter()
    local ids = shared.town1 and shared.town1.build and shared.town1.build()
    log("town 1 built: %d houses", ids and #ids or -1)
    return
  end
  if f < 60 then return end
  local k = math.floor((f - 60) / SLOT) + 1
  local t = (f - 60) % SLOT
  if k > #KINDS then
    if f == 60 + SLOT * #KINDS then
      camera.release(0.5)
      if #failed > 0 then log("FAIL vehicle_wheels: %s", table.concat(failed, "; "))
      else log("PASS vehicle_wheels: every wheel of %s turned while it drove", table.concat(done, ", ")) end
      log("vehicle_wheels done")
    end
    return
  end
  if t == 0 then cur = begin(k) return end
  if not cur then return end
  local st = vehicle.state(cur.id)
  if t == 20 then
    log("vwheels %s: in: %s", cur.kind, tostring(shared.fleet.getIn(cur.kind, { drive = false })))
  elseif t > 20 and t < 185 then
    local gone = (st.pos - cur.from):length()
    local speed = math.abs(st.speed or 0)
    vehicle.drive(cur.id, { throttle = (gone < DRIVE and speed < 4) and 0.6 or 0, brake = gone >= DRIVE and 1 or 0, steer = 0, handBrake = 0 })
    if t >= 100 then beside(st) end
    if cur.look and t == 155 then models.visible(cur.look, false) end
    if cur.look and t == 175 then models.visible(cur.look, true) end
    if t % 10 == 0 and st.wheels then
      local parts = {}
      for i, w in ipairs(st.wheels) do parts[#parts + 1] = ("%d %+.1f%s"):format(i, w.spin or 0, w.contact and "" or " air") end
      log("vwheels %s f%d speed %.1f m/s: %s", cur.kind, f, speed, table.concat(parts, ", "))
      if speed > 2 then
        cur.seen = cur.seen + 1
        for i, w in ipairs(st.wheels) do
          if w.contact and math.abs(w.spin or 0) < MIN_SPIN then cur.still[i] = (cur.still[i] or 0) + 1 end
        end
      end
    end
  elseif t == 190 then
    vehicle.drive(cur.id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
    shared.fleet.getOut()
  elseif t == 200 then
    finish()
  end
end)
