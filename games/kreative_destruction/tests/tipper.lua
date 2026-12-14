-- tipper.lua (test, G305): the Small tipper's tray. At the yard (level 3, its certificate, money), the tipper comes out
-- of garage 2 as a truck to drive (fleet.lua) with the engine's tray (vehicle.spawn tray, the yard entry's tilt, 90 since Kees 14 Dec), is
-- loaded with about 960 kg of brick and stone in its bed, then tipped standing still (shared.fleet.tip, as E at its
-- tail does). Prints the tray's angle at +150 and +400 frames and the kg in the bed before and after; then lowers it.
-- tests/run.sh tipper 900 with --shots at frames 200, 420 and 700 (pictures a, b and c)
-- Six views at rest first (f30 left, f33 right, f36 front, f39 back, f42 top, f45 bottom) and a "lined up" check.
local f, S = 0, shared.state
local KIND = "Small tipper"
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local v, t0, kg0
local made = {}
local function inBed(st)
  -- what lies over the bed: behind the cab (local z < 0), within its width, above the floor
  local kg, r = 0, math.rad(st.yaw or 0)
  for _, p in ipairs(carry.inside(st.pos - Vec(6, 1, 6), st.pos + Vec(6, 5, 6))) do
    local d = p.pos - st.pos
    local x, z = d.x * math.cos(r) - d.z * math.sin(r), d.x * math.sin(r) + d.z * math.cos(r)
    if math.abs(x) < 1.3 and z < 0.5 and z > -6 and d.y > 0.6 then kg = kg + p.mass end
  end
  return kg
end
-- the drawn tray's hinge and what is under it: the chassis top a hand's width below, through the whole tip
local function hingeLog(what, at)
  local h = shared.fleet.hinge and shared.fleet.hinge(KIND)
  if not h then log("%s (f%d): no hinge (no tipping look on the truck)", what, at) return end
  local hit = physics.raycast(h + Vec(0, 0.3, 0), Vec(0, -1, 0), 2.0)
  local gap = hit and (h.y - hit.pos.y) or -1
  log("%s (f%d): tray %.1f deg, hinge at %s, chassis %.2f m under it%s", what, at, vehicle.tip(v.id) or -1, tostring(h), gap,
      (gap >= -0.05 and gap <= 0.25) and "" or "  <- off the chassis")
end
-- (coordinator 14 Dec: the drawn tray and the engine's tray must turn about one hinge, 2 cm apart at most.) The engine's
-- hinge found by rays: at 0 deg its floor's top under the bed's middle less the 0.08 m floor is the hinge's height; at
-- 90 deg the floor stands on end and a ray from behind meets its underside where the hinge is along the truck.
local function hingeCheck(what)
  local h = shared.fleet.hinge and shared.fleet.hinge(KIND)
  local st = vehicle.state(v.id)
  if not (h and st) then log("hinges %s: nothing to check", what) return end
  local fw = st.forward or Vec(0, 0, 1)
  local off, axis
  if what == "0 deg" then
    local hit = physics.raycast(Vec(h.x, h.y + 3, h.z) + fw * 1.0, Vec(0, -1, 0), 4)
    off, axis = hit and (hit.pos.y - 0.08 - h.y) or nil, "height"
  else
    local from = h - fw * 3 + Vec(0, 1.0, 0)
    local hit = physics.raycast(from, fw, 4)
    off, axis = hit and (hit.pos - h):dot(fw) or nil, "along the truck"
  end
  if not off then log("FAIL hinges %s: the engine's tray floor not found by the ray", what) return end
  log("%s hinges %s: the engine's is %.3f m from the drawn one (%s)", math.abs(off) <= 0.02 and "PASS" or "FAIL", what, off, axis)
end
local shot45, shot90
hook.Add("Think", "zz_tipper", function()
  f = f + 1
  if f == 10 then
    S.yardAccess, S.money, S.yardLevel = true, 100000, math.max(S.yardLevel or 1, 3)
    S.certificates = S.certificates or {}
    S.certificates[KIND] = true
    shared.yard.enter(false)
    local ok, why = shared.yard.bringOut(KIND)
    v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
    log("%s out: %s %s; truck %s, stand-in %s, tray %s", KIND, tostring(ok), tostring(why or ""), tostring(v and v.id),
        tostring(v and v.standIn), tostring(v and v.tray and v.tray.tilt))
    if not (v and v.tray) then log("FAIL tipper: no tray on the %s", KIND) end
  elseif f >= 30 and f <= 45 and (f - 30) % 3 == 0 and v and v.tray then
    -- (G305, Kees 14 Dec 15:48: "left, right, front, back, top, and even down, to see if the bed is actually aligned
    -- with the truck") six views at rest, 12 m out, aimed at the bed's middle; one frame each
    local st = vehicle.state(v.id)
    local fw, rt = st.forward or Vec(0, 0, 1), st.right or Vec(1, 0, 0)
    local mid = st.pos - fw * 1.5 + Vec(0, 1.4, 0)
    local views = { { "left", mid - rt * 12 }, { "right", mid + rt * 12 }, { "front", mid + fw * 14 + Vec(0, 0.5, 0) },
                    { "back", mid - fw * 12 + Vec(0, 0.5, 0) }, { "top", mid + Vec(0, 16, 0) + fw * 0.01 },
                    { "bottom", st.pos - fw * 1.5 + Vec(0, -0.15, 0) + rt * 0.01 } }
    local vw = views[(f - 30) / 3 + 1]
    camera.hold(vw[2], vw[1] == "bottom" and mid + Vec(0, 2, 0) or mid, { blend = 0 })
    log("%s view at rest, shoot this frame (f%d)", vw[1], f)
    if f == 45 then
      local T, axes
      if shared.fleet.trayFit then T, axes = shared.fleet.trayFit(KIND) end
      if not (T and axes) then
        log("FAIL lined up: no seated tray (no tipping look on the truck)")
      else
        local deg = math.deg(math.acos(math.max(-1, math.min(1, axes.along:normalized():dot(fw)))))
        local inside = T.front.z <= (st.bodyMax and st.bodyMax.z or math.huge)
        local ok = deg <= 2 and T.mountOff <= 0.02 and inside
        log("%s lined up: the tray along the truck within %.1f deg, its hinge %.3f m from the engine's, its front %.2f m (the body's %.2f), drawn at %.2f",
            ok and "PASS" or "FAIL", deg, T.mountOff, T.front.z, st.bodyMax and st.bodyMax.z or -1, T.scale)
      end
    end
  elseif f == 50 and v and v.tray then
    hingeCheck("0 deg")
  elseif f == 60 and v and v.tray then
    -- about 960 kg on the bed: 12 blocks of 0.5 x 0.4 x 0.4 m brick and stone, dropped onto its middle
    local st = vehicle.state(v.id)
    local fwd, rt = st.forward or Vec(0, 0, 1), st.right or Vec(1, 0, 0)
    for i = 0, 11 do
      local at = st.pos - fwd * (1.2 + (i % 4) * 0.6) + rt * ((math.floor(i / 4) - 1) * 0.6) + Vec(0, 2.2, 0)
      local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, 0.2, 0), size = Vec(0.5, 0.4, 0.4),
                                      material = i % 2 == 0 and "brick" or "stone", chunk = 0 } } }
      local b = s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
      if b then made[#made + 1] = b end
    end
    log("dropped %d blocks on the bed", #made)
  elseif f == 200 and v and v.tray then
    local st = vehicle.state(v.id)
    kg0 = inBed(st)
    log("load before %.0f kg on the bed; tray %.1f deg", kg0, vehicle.tip(v.id) or -1)
    -- (G305, 5d4b9a34d: proof is the side view at 0, 45 and 90 degrees with the hinge in it: straight from the side,
    -- level with the chassis, aimed at the bed's back)
    local fw, rt = st.forward or Vec(0, 0, 1), st.right or Vec(1, 0, 0)
    local look = st.pos - fw * 2.0 + Vec(0, 1.8, 0)
    camera.hold(look + rt * 11 + Vec(0, 0.6, 0), look, { blend = 0 })
    hingeLog("0 deg", f)
    local ok, why = shared.fleet.tip(KIND, true)
    log("tip: %s %s", tostring(ok), tostring(why or ""))
    t0 = f
  elseif t0 and not shot90 and v and (vehicle.tip(v.id) or 0) >= (shot45 and 89.5 or 45) then
    if not shot45 then shot45 = f; hingeLog("45 deg, shoot this frame", f) else shot90 = f; hingeLog("90 deg, shoot this frame", f); hingeCheck("90 deg") end
    -- (Kees 15:48: the tailgate opens as it tips) the drawn tailgate's joint
    local g = shared.fleet.tailgate and shared.fleet.tailgate(KIND)
    log("%s tailgate at %s: %s", (g and g > 30) and "PASS" or "FAIL", shot90 == f and "90 deg" or "45 deg",
        g and ("%.0f deg open"):format(g) or "no tailgate joint on the drawn tray")
  elseif t0 and (f == t0 + 150 or f == t0 + 400) then
    local st = vehicle.state(v.id)
    local deg = vehicle.tip(v.id) or -1
    log("tray at +%d: %.1f deg (state %s); %.0f kg still on the bed", f - t0, deg, tostring(st.tray), inBed(st))
    if f == t0 + 400 then
      local left = inBed(st)
      local out = kg0 and kg0 > 0 and (kg0 - left) / kg0 or 0
      log("the tray tipped %.0f of %.0f kg off (%.0f%%)", (kg0 or 0) - left, kg0 or 0, out * 100)
      -- (G305, Kees 14 Dec: "the bin needs to rotate 90 degrees": the yard's tippers tip a full quarter turn)
      local want = 90
      if deg < want - 5 or deg > want + 1 then log("FAIL tipper: the tray stands at %.1f deg (wants %d)", deg, want) end
      if out < 0.8 then log("FAIL tipper: only %.0f%% of the load came off", out * 100) end
      if deg >= want - 5 and deg <= want + 1 and out >= 0.8 then log("PASS tipper: %.1f deg, %.0f%% off", deg, out * 100) end
      shared.fleet.tip(KIND, false)
    end
  elseif t0 and f == t0 + 600 then
    log("lowered: tray %.1f deg", vehicle.tip(v.id) or -1)
  end
end)
