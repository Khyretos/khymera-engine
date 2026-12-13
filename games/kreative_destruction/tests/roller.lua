-- roller.lua (test, G446): the roller over a wooden house. At the yard (shared.yard.enter, as every vehicle test), town 1
-- built: a small wooden house of boards (shared.roller.woodenHouse, B.roller.house) stands on town 1's yard avenue (its
-- side to the road, between the cross street and the avenue's drempel, on town 1's ground), the roller comes out 18 m up
-- the avenue from it facing toward the cross street, you get in, and it rolls through the house at about 3 km/h and 8 m on
-- past it. A side camera films the pass. (Was the old yard road at x 204, z 14: no ground there in town 1, BUILD batch 5.)
-- TEST lines: the roller (tracks or the stand-in), its speed and place each second, what it crushed, and the house's
-- destroyed % (1 - breakable.standing / total) before, every 2 s and after. FAIL when it ends under 70%.
-- Before: KHY_OPTION_ROLLER=0 (it rolls into the house and is stopped by it).
-- tests/run.sh roller 2400
local f = 0
local S = shared.state
local B = shared.balance
local R = B.roller or {}
local KIND = R.kind or "Roller"
local HOUSE_AT, ROLLER_AT -- on town 1's yard avenue (avenue() below), set at f20
local DIR, YAW = Vec(0, 0, -1), 180 -- the roller's way: down the avenue toward the cross street (yaw 180: -z)
local HOUSE_Z, ROLLER_Z = 528, 546 -- m along the avenue in town 1's own space (its drempel at 556, the cross street at 453.6)
-- A place on town 1's yard avenue, `z` m along it in town 1's own space (levels/town1.layout.json), in the world.
local function avenue(z)
  local L = shared.town1 and shared.town1.layout
  if not (L and L.origin and L.streets) then return nil end
  for _, st in ipairs(L.streets) do
    if st.id == "yard_avenue" then return Vec(L.origin[1] + st.points[1][1], 0, L.origin[3] + z) end
  end
end
local function along(p) return (p - HOUSE_AT):dot(DIR) end -- m past the house's middle along the roller's way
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
  local want = HOUSE_AT + Vec(-14, 4.5, 4) -- beside the avenue, a little up it: the house and the roller's way in view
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
    local ids = shared.town1 and shared.town1.build and shared.town1.build()
    log("town 1 built: %d houses", ids and #ids or -1)
  elseif f == 20 then
    HOUSE_AT, ROLLER_AT = avenue(HOUSE_Z), avenue(ROLLER_Z)
    if not HOUSE_AT then log("FAIL roller: no town 1 yard avenue") phase = "done" return end
    local why
    hid, why = shared.roller.woodenHouse(HOUSE_AT, 90, "test_wood_house") -- yaw 90: its sides face up and down the avenue
    log("wooden house at %s: %s %s", tostring(HOUSE_AT), tostring(hid), tostring(why or ""))
    if not hid then log("FAIL roller: no wooden house") phase = "done" return end
  elseif f == 30 and HOUSE_AT then
    local ok, why = shared.fleet.spawn(KIND, ROLLER_AT, YAW)
    local v = shared.fleet.list()[KIND]
    vid = v and v.id
    log("roller out at %s yaw %d: %s %s (stand-in %s, model %s)", tostring(ROLLER_AT), YAW, tostring(ok), tostring(why),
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
    if (f - t0) % 60 == 0 then
      log("rolling: %.1f m past the house's middle (at %s), %.1f km/h; parked %s, rpm %s, gear %s, wheels on the ground %s, riding %s",
          along(st.pos), tostring(st.pos), kmh, tostring(st.parked), tostring(st.rpm), tostring(st.gear), tostring(st.wheelsOnGround),
          tostring(player.riding and player.riding() == vid))
    end
    -- (it stood still with nothing seen ahead at 0.15 and 0.4 m on 6fd119ca7 and d83173c4b: a parked roller (G451) wakes on
    -- a changed input only; wake it when it stands)
    if math.abs(kmh) < 0.3 and st.parked and vehicle.park then log("parked while driven at f%d: woken", f) vehicle.park(vid, false) end
    if (f - t0) % 120 == 0 then log("house destroyed %s", pct(destroyed())) end
    if along(st.pos) > 8 or f - t0 > 2100 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      local after, s = destroyed(), shared.roller.state()
      log("looks: %d, %d hit the roller itself, %d hit something not crushed (last: %s)", s.looks or 0, s.own or 0, s.other or 0, tostring(s.otherLast or s.otherFamily))
      local by = {}
      for h, n in pairs(s.otherAt or {}) do by[#by + 1] = ("%.2f m: %d"):format(h, n) end
      table.sort(by)
      log("not crushed by look height: %s", #by > 0 and table.concat(by, ", ") or "none")
      log("pass done %.1f m past the house after %d frames: %d bonds crushed in %d blasts; destroyed %s -> %s", along(st.pos), f - t0, s.crushed,
          s.blasts, pct(before), pct(after))
      if along(st.pos) <= 8 then log("FAIL roller: it did not get through the house (stopped %.1f m past its middle)", along(st.pos)) end
      if not after or after < 70 then log("FAIL roller: the house is not flat (%s destroyed)", pct(after)) end
      phase = "done"
    end
  end
end)
