-- pickup_feel.lua: the KD pickup's drawn motion and handling, as Chaos Buddies' truck check (Kees 16 Dec 00:33/00:43:
-- "stutters when accelerating ... frame by frame", "slippery", "spins round on a sharp left at full speed").
-- Run at a high frame rate so frames fall between physics ticks:
--   KHY_FIXED_DT=144 KHY_VIDEO_RECORD_FPS=144 ... --frames 1150            (after: KHY_VEHICLE_LERP on, arcadeGrip 12)
--   KHY_VEHICLE_LERP=0 KHY_FIXED_DT=144 ...                                (before: drawn at the last tick)
--   KHY_OPTION_TRUCK_CB=0 ...                                              (the tyres alone, no arcadeGrip)
-- Into town; the truck is set on the street and, with nobody in it, driven by the test: full throttle straight
-- (f 150-570, about 3 s), then full left lock at speed (570-860), then braked. Each frame: the drawn step (how far
-- vehicle.state's pos, which follows the drawn body with the CB engine patch, moved since the last frame) and the
-- camera's step.
-- TEST lines: the straight's frames, its mean drawn step, how many frames the truck did not move while driving
-- (FROZE: a stutter) and how many moved over 1.8x the mean (JUMPED); the turn's yaw rate (deg/s, mean and top), its
-- slip (the angle between the way it faces and the way it moves, mean and worst) and the speed it kept.
local f, S = 0, shared.state
local last, lastCam, lastYaw
local A = { n = 0, sum = 0, steps = {} }
local B = { n = 0, rate = 0, top = 0, slip = 0, worst = 0, speed0 = nil, speed1 = nil }
local hist = {} -- positions of the last frames (slip over 6 frames: the step itself is noisy)
hook.Add("Think", "zz_pickupfeel", function(dt)
  f = f + 1
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
  end
  local id = shared.pickup and shared.pickup.id()
  local st = id and vehicle.state(id)
  if not (st and st.pos) then return end
  if f == 120 then
    -- the longest straight street from where it stands: shared.town1.route to the yard avenue's end, its first leg
    local route = shared.town1 and shared.town1.route and shared.town1.route(st.pos)
    local a, b = route and route[1], route and route[2]
    if a and b then
      local d = Vec(b.x - a.x, 0, b.z - a.z)
      vehicle.reset(id, Vec(a.x, (st.pos.y or 0) + 0.6, a.z), math.deg(math.atan(d.x, d.z)))
      print(("TEST start %.1f %.1f, first leg %.0f m"):format(a.x, a.z, d:length()))
    else
      print("TEST no route: driving from where it stands")
    end
  end
  local drive = f >= 150 and f < 860
  if drive then
    if st.parked and vehicle.park then vehicle.park(id, false) end -- (parked: asleep; pedals alone do not wake it, BUILD 16 Dec: speed 0.0)
    vehicle.drive(id, { throttle = 1, brake = 0, steer = f >= 570 and -1 or 0, handBrake = 0 })
  elseif f == 860 then
    vehicle.drive(id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
  end
  local cam = camera.position and camera.position()
  if last and f > 160 and f < 570 then
    local step = (st.pos - last):length()
    A.n, A.sum = A.n + 1, A.sum + step
    A.steps[#A.steps + 1] = step
    if lastCam and cam then A.cam = (A.cam or 0) + (cam - lastCam):length() end
  end
  hist[#hist + 1] = st.pos
  if #hist > 7 then table.remove(hist, 1) end
  if f >= 600 and f < 860 and #hist == 7 and lastYaw then
    local dts = (dt or 1 / 144)
    local dy = (st.yaw - lastYaw + 540) % 360 - 180
    local rate = math.abs(dy) / dts
    B.n, B.rate, B.top = B.n + 1, B.rate + rate, math.max(B.top, rate)
    local mv = hist[7] - hist[1]
    local r = math.rad(st.yaw)
    local fw = Vec(math.sin(r), 0, math.cos(r))
    local ml = math.sqrt(mv.x * mv.x + mv.z * mv.z)
    if ml > 1e-3 then
      local c = math.max(-1, math.min(1, (mv.x * fw.x + mv.z * fw.z) / ml))
      local slip = math.deg(math.acos(c))
      B.slip, B.worst = B.slip + slip, math.max(B.worst, slip)
    end
  end
  if f == 570 then B.speed0 = math.abs(st.speed or 0) end
  if f == 859 then B.speed1 = math.abs(st.speed or 0) end
  last, lastCam, lastYaw = st.pos, cam, st.yaw
  if f == 1100 then
    local mean = A.n > 0 and A.sum / A.n or 0
    local froze, jumped = 0, 0
    for i, s in ipairs(A.steps) do
      if i > 30 then -- (from rest the first steps are tiny anyway)
        if s < mean * 0.05 then froze = froze + 1 end
        if s > mean * 1.8 then jumped = jumped + 1 end
      end
    end
    print(("TEST straight: %d frames, mean drawn step %.4f m, FROZE %d, JUMPED %d, camera moved %.1f m (truck_cb %s; KHY_VEHICLE_LERP is read by the engine: Lua cannot see it)"):format(
      A.n, mean, froze, jumped, A.cam or 0, khy.option("truck_cb") == "0" and "off" or "on"))
    -- (19 Dec: JUMPED above counts steps over 1.8x the whole straight's mean, and the truck speeds up all along it, so
    -- its last, fastest frames count as jumps with no stutter at all: r8 gave 39 both with and without the lerp. A
    -- stutter is a step unlike its neighbours: each step against the mean of the two before and two after it)
    local hitch, spike, worst = 0, 0, 1
    for i = 33, #A.steps - 2 do
      local s = A.steps[i]
      local near = (A.steps[i - 2] + A.steps[i - 1] + A.steps[i + 1] + A.steps[i + 2]) / 4
      if near > 1e-4 then
        local ratio = s / near
        if ratio < 0.5 then hitch = hitch + 1 end
        if ratio > 1.5 then spike = spike + 1 end
        worst = math.max(worst, ratio, ratio > 1e-3 and 1 / ratio or 1000)
      end
    end
    print(("TEST straight against its neighbours: HITCH %d (a step under half of theirs), SPIKE %d (over 1.5x), worst ratio %.2f"):format(
      hitch, spike, worst))
    print(("TEST sharp left: %.1f -> %.1f m/s, yaw rate mean %.0f top %.0f deg/s, slip mean %.1f worst %.1f deg"):format(
      B.speed0 or 0, B.speed1 or 0, B.n > 0 and B.rate / B.n or 0, B.top, B.n > 0 and B.slip / B.n or 0, B.worst))
  end
end)
