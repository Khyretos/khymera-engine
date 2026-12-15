-- town1_trip.lua (test, G711): the real game's way between the yard and town 1, driven: your pickup put on the yard
-- avenue just outside the yard's south gate, facing town, and driven along town 1's streets (shared.town1.route) to
-- where it parks by the first lot (shared.town1.parking): past the pond by the avenue, over the avenue's drempel, round
-- the corners. The game's own ride camera (what you see), no held camera.
-- TEST lines: the way's points, each corner's frame, each drempel driven over, the pond passed, every 120 frames where
-- it is and how fast, what is ahead when it stands still for 2 s; at the end "PASS town1_trip" (within 8 m of the
-- parking) or "FAIL town1_trip" with where it got to.
-- tests/run.sh town1_trip 8000. Shots: the frames of the "TEST f... pond", "drempel" and "corner" lines, and the last.
local f, S = 0, shared.state
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local GATE_Z = 685 -- m along town 1's yard avenue (its own space): 8 m outside the yard's south gate (world z 83.5)
local id, pts, leg, goal, startF = nil, nil, 1, nil, 0
local overSet, overN, pondSeen, still = {}, 0, false, nil
local phase = "setup"
local function avenueAt(z)
  local L = shared.town1 and shared.town1.layout
  if not (L and L.origin and L.streets) then return nil end
  for _, st in ipairs(L.streets) do
    if st.id == "yard_avenue" then return Vec(L.origin[1] + st.points[1][1], 0, L.origin[3] + z) end
  end
end
hook.Add("Think", "zz_town1_trip", function()
  f = f + 1
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.yard.enter()
    local ids = shared.town1 and shared.town1.build and shared.town1.build()
    log("town 1 built: %d houses", ids and #ids or -1)
    if shared.pickup.spawn then shared.pickup.spawn() end
  elseif f == 60 then
    id = shared.pickup.id()
    local from = avenueAt(GATE_Z)
    goal = shared.town1.parking and shared.town1.parking()
    pts = from and goal and shared.town1.route and shared.town1.route(from, goal)
    if not (id and pts and #pts >= 2) then
      log("FAIL town1_trip: no pickup (%s), avenue (%s), parking (%s) or way (%s)", tostring(id), tostring(from), tostring(goal), tostring(pts and #pts))
      phase = "end"
      return
    end
    for i, p in ipairs(pts) do log("the way %d: %s", i, tostring(p)) end
    local d = pts[2] - pts[1]
    vehicle.reset(id, pts[1] + Vec(0, 0.4, 0), math.deg(math.atan(d.x, d.z)))
    local P = shared.town1.pond and shared.town1.pond()
    log("pickup at %s, parking at %s; pond %s", tostring(pts[1]), tostring(goal), P and tostring((P.lo + P.hi) * 0.5) or "none")
  elseif f == 90 and phase == "setup" then
    log("into the pickup: %s", tostring(shared.pickup.getIn({ drive = false })))
    phase, startF, leg = "drive", f, 2
  elseif phase == "drive" then
    local st = vehicle.state(id)
    local to = pts[leg]
    if to and Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length() < 5 then
      log("f%d corner: at the way's point %d of %d, at %s", f, leg, #pts, tostring(st.pos))
      leg = leg + 1
      to = pts[leg]
    end
    local left = Vec(goal.x - st.pos.x, 0, goal.z - st.pos.z):length()
    if not to or left < 8 then
      vehicle.drive(id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
      local ok = overN > 0 and pondSeen
      log((ok and "PASS" or "FAIL") .. " town1_trip: from the yard gate to the first lot's parking in %.0f s (%d frames), %.1f m from it, over %d drempel(s), past the pond %s",
          (f - startF) / 60, f - startF, left, overN, tostring(pondSeen))
      if overN == 0 then log("FAIL town1_trip: over no drempel (the avenue's at its z 556)") end
      if not pondSeen then log("FAIL town1_trip: never by the pond") end
      phase = "end"
      return
    end
    local aim = math.deg(math.atan(to.x - st.pos.x, to.z - st.pos.z))
    local diff = ((aim - st.yaw + 180) % 360) - 180
    local dist = Vec(to.x - st.pos.x, 0, to.z - st.pos.z):length()
    -- 10 m/s on the straight, 4 m/s into a corner (within 18 m of a way point) or while turning, slow over a drempel
    local near = false
    for i, b in ipairs(shared.town1.drempels and shared.town1.drempels() or {}) do
      local db = Vec(b.pos.x - st.pos.x, 0, b.pos.z - st.pos.z):length()
      if db < 15 then near = true end
      if db < 2.5 and not overSet[i] then overSet[i] = true; overN = overN + 1; log("f%d drempel %d: over it at %.1f m/s", f, i, st.speed or 0) end
    end
    local want = (math.abs(diff) > 20 or (dist < 18 and pts[leg + 1]) or near) and 4 or 10
    local speed = st.speed or 0
    vehicle.drive(id, { throttle = speed < want and 0.7 or 0, brake = speed > want + 1.5 and 0.6 or 0,
                        steer = math.max(-1, math.min(1, -diff / 30)) })
    local P = shared.town1.pond and shared.town1.pond()
    if P and not pondSeen and Vec((P.lo.x + P.hi.x) / 2 - st.pos.x, 0, (P.lo.z + P.hi.z) / 2 - st.pos.z):length() < 30 then -- (its middle is 21 m off the avenue's)
      pondSeen = true
      log("f%d pond: driving past it at %s", f, tostring(st.pos))
    end
    if f % 120 == 0 then log("f%d at %s yaw %.0f speed %.1f m/s, leg %d, %.0f m to the parking", f, tostring(st.pos), st.yaw, speed, leg, left) end
    -- standing still with the throttle on: what is in the way (tool_haul, G662: blocked at the avenue/cross corner)
    if speed < 0.3 then
      still = still or f
      if f - still == 120 then
        local fw = st.forward or Vec(0, 0, 1)
        local hit = physics.raycast(st.pos + Vec(0, 0.8, 0) + fw * 2.8, fw, 6)
        log("f%d stuck at %s: ahead %s", f, tostring(st.pos), hit and ("body %s at %s"):format(tostring(hit.body), tostring(hit.pos)) or "nothing within 6 m")
      end
      if f - still > 600 then
        log("FAIL town1_trip: stuck 10 s at %s, %.0f m from the parking, leg %d", tostring(st.pos), left, leg)
        phase = "end"
      end
    else
      still = nil
    end
    if f - startF > 7600 then
      log("FAIL town1_trip: not there in time: at %s, %.0f m from the parking", tostring(st.pos), left)
      phase = "end"
    end
  end
end)
