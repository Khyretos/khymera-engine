-- vehicle_park.lua (test, G451): the pickup and its aanhanger go to sleep (vehicle.park) once they stand still
-- (B.park), and wake by themselves when something needs them: a brick dropped into the aanhanger's bed (a hit), a
-- driver in the pickup (it drives off, pulling the aanhanger along), the drawbar picked up. tests/run.sh vehicle_park 1700
-- (the run starts at f520, after the cloud's "Getting the site ready"). TEST lines: every second which are parked and
-- which woke (vehicle.woke); the checks at the end: "park: PASS" or what failed.
local f, S, O = 0, shared.state, 520
local id, tid
local log, seen = {}, {}
local function parked(v) local st = v and vehicle.state(v) return st and st.parked or false end
local function note(what) print("TEST " .. what); log[#log + 1] = what end
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local want = {} -- the checks: name -> passed
hook.Add("Think", "zz_vehicle_park", function()
  f = f + 1
  if f == O + 10 then
    S.yardAccess, S.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 20 then
    id, tid = shared.pickup.id(), shared.trailer.id()
    note(("pickup %s, aanhanger %s"):format(tostring(id), tostring(tid)))
  end
  if not (id and tid) then return end
  for _, w in ipairs(vehicle.woke and vehicle.woke() or {}) do
    seen[w] = (seen[w] or 0) + 1
    note(("f%d woke: %s"):format(f - O, w == id and "pickup" or w == tid and "aanhanger" or tostring(w)))
  end
  if (f - O) % 60 == 0 and f - O <= 1150 then
    note(("f%d parked: pickup %s, aanhanger %s"):format(f - O, tostring(parked(id)), tostring(parked(tid))))
  end
  if f == O + 300 then -- both have stood still since the start
    want["both parked at the start"] = parked(id) and parked(tid)
    local T = shared.balance.yard.trailer
    local tt = vehicle.state(tid)
    local r = math.rad(tt.yaw or 0)
    local mid = T.rear + T.bed / 2
    piece(tt.pos + Vec(math.sin(r) * mid, T.bedFloor + 0.8, math.cos(r) * mid), Vec(0.4, 0.25, 0.3), "brick")
    note("f300 a brick dropped into the aanhanger's bed")
  elseif f == O + 420 then
    want["the brick woke the aanhanger"] = (seen[tid] or 0) >= 1
    -- (the pickup wakes with it: the hitch joins the two, so a hit on one moves the other)
  elseif f == O + 560 then
    want["the aanhanger asleep again after the brick"] = parked(tid)
    local ok, why = shared.pickup.getIn({ drive = false })
    note(("f560 in the pickup: %s %s"):format(tostring(ok), tostring(why or "")))
  elseif f > O + 560 and f < O + 760 then
    vehicle.drive(id, { throttle = 0.5, brake = 0, steer = 0 })
  elseif f == O + 760 then
    vehicle.drive(id, { throttle = 0, brake = 1, steer = 0 })
    local a, b = vehicle.state(id), vehicle.state(tid)
    want["driving: the pickup awake"] = not parked(id)
    want["driving: the aanhanger awake (pulled)"] = not parked(tid) and (b.towedBy ~= nil)
    note(("f760 driving: pickup %.1f m/s, aanhanger %.1f m/s, hitch gap %.2f"):format(a.speed or 0, b.speed or 0, b.hitchGap or -1))
  elseif f == O + 820 then
    shared.pickup.getOut()
  elseif f == O + 1150 then
    want["both parked again after getting out"] = parked(id) and parked(tid)
  end
  if f == O + 1151 then
    local bad = {}
    for k, v in pairs(want) do note(("check %s: %s"):format(k, v and "ok" or "FAIL")); if not v then bad[#bad + 1] = k end end
    note(#bad == 0 and "park: PASS" or ("park: FAIL (%s)"):format(table.concat(bad, "; ")))
  end
end)
