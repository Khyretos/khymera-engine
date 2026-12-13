-- roller.lua (test, G446): the roller over a wooden house. At the yard (shared.yard.enter, as every vehicle test): a
-- small wooden house of boards (shared.roller.woodenHouse, B.roller.house) stands on the yard road's west stretch at
-- x 204 (z 14, its side to the road), the roller comes out 18 m west of it on the same road facing east, you get in,
-- and it rolls through the house at about 3 km/h and 8 m on past it. A side camera on its left films the pass.
-- TEST lines: the roller (tracks or the stand-in), its speed and place each second, what it crushed, and the house's
-- destroyed % (1 - breakable.standing / total) before, every 2 s and after. FAIL when it ends under 70%.
-- Before: KHY_OPTION_ROLLER=0 (it rolls into the house and is stopped by it).
-- tests/run.sh roller 2400
local f = 0
local S = shared.state
local B = shared.balance
local R = B.roller or {}
local KIND = R.kind or "Roller"
local HOUSE_AT, ROLLER_AT = Vec(204, 0, 14), Vec(186, 0, 14)
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local phase, t0, vid, hid, before = "setup", 0, nil, nil, nil
local function destroyed()
  if not hid then return nil end
  local left, all = breakable.standing(hid)
  return all and all > 0 and (1 - left / all) * 100 or nil
end
local function pct(v) return v and ("%.1f%%"):format(v) or "?" end
local function sideCamera(st)
  if not (camera and camera.hold and st and st.pos) then return end
  local look = HOUSE_AT + Vec(0, 1.3, 0)
  local want = HOUSE_AT + Vec(-4, 4.5, -14) -- south-west of the house, the road and the roller's way in view
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end
  camera.hold(eye, look, { blend = 0.6 })
  log("side camera at %s looking at %s", tostring(eye), tostring(look))
end
hook.Add("RollerCrushed", "zz_roller", function(n, total) log("crushed %d bonds (%d in all)", n, total) end)
hook.Add("Think", "zz_roller", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates[KIND] = true
    log("at the yard: %s", tostring(shared.yard and shared.yard.enter and shared.yard.enter()))
  elseif f == 20 then
    local why
    hid, why = shared.roller.woodenHouse(HOUSE_AT, 0, "test_wood_house")
    log("wooden house at %s: %s %s", tostring(HOUSE_AT), tostring(hid), tostring(why or ""))
    if not hid then log("FAIL roller: no wooden house") phase = "done" return end
  elseif f == 30 then
    local ok, why = shared.fleet.spawn(KIND, ROLLER_AT, 90)
    local v = shared.fleet.list()[KIND]
    vid = v and v.id
    log("roller out at %s yaw 90: %s %s (stand-in %s, model %s)", tostring(ROLLER_AT), tostring(ok), tostring(why),
        tostring(v and v.standIn), tostring((B.certificates.vehicles[KIND] or {}).model))
    if not vid then log("FAIL roller: no roller") phase = "done" return end
  elseif f == 90 and vid then -- (the house settled first: its arm second passes)
    log("getIn: %s", tostring(shared.fleet.getIn(KIND, { drive = false })))
    before = destroyed()
    log("before the pass: destroyed %s", pct(before))
    sideCamera(vehicle.state(vid))
    phase, t0 = "roll", f
  elseif phase == "roll" then
    local st = vehicle.state(vid)
    if not (st and st.pos) then log("FAIL roller: the roller is gone at f%d", f) phase = "done" return end
    local kmh = (st.speed or 0) * 3.6
    vehicle.drive(vid, { throttle = kmh < 3 and 0.5 or 0, brake = 0, steer = 0, handBrake = 0 })
    if (f - t0) % 60 == 0 then log("rolling: x %.1f, %.1f km/h", st.pos.x, kmh) end
    if (f - t0) % 120 == 0 then log("house destroyed %s", pct(destroyed())) end
    if st.pos.x > HOUSE_AT.x + 8 or f - t0 > 2100 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      local after, s = destroyed(), shared.roller.state()
      log("pass done at x %.1f after %d frames: %d bonds crushed in %d blasts; destroyed %s -> %s", st.pos.x, f - t0, s.crushed,
          s.blasts, pct(before), pct(after))
      if st.pos.x <= HOUSE_AT.x + 8 then log("FAIL roller: it did not get through the house (stopped at x %.1f)", st.pos.x) end
      if not after or after < 70 then log("FAIL roller: the house is not flat (%s destroyed)", pct(after)) end
      phase = "done"
    end
  end
end)
