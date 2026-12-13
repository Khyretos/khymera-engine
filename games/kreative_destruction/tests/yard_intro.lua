-- yard_intro.lua (test, G427): level 2, the foreman gone from the first house: at the yard Leo waits 2.6 m in front of you.
-- You walk up to him, press E, and E again for each line; the last one hands you the helmet. TEST lines: where he
-- stands, each line and its frame, the helmet, the keys (G661: the pickup beside him, its paint, the wheelbarrow in
-- its bed), done; then you walk 25 m off along the yard and he has gone. tests/run.sh yard_intro 1900
local f, S = 0, shared.state
local phase, at = "go", 0
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
hook.Add("YardIntro", "zz_yard_intro", function(n) log("Leo's line %d at f%d", n, f) end)
-- the proof's side camera (BUILD 13 Dec: from behind the player Leo hid at 1.7 m and the bed's barrow did not show):
-- 8 m off the line from Leo to the pickup, 3.5 m up, looking at the middle of the two (and down into the bed)
local sideCam = nil
local function sideCamera(id)
  local spot = shared.yardIntro.spot and shared.yardIntro.spot()
  local st = vehicle.state(id)
  if not (camera and camera.hold and spot and st and st.pos) then return end
  local mid = (spot + st.pos) * 0.5
  local v = Vec(st.pos.x - spot.x, 0, st.pos.z - spot.z)
  local side = Vec(v.z, 0, -v.x):normalized()
  sideCam = mid + side * 8 + Vec(0, 3.5, 0)
  camera.hold(sideCam, mid + Vec(0, 0.8, 0), { blend = 0.6 })
  log("side camera at %s on Leo and the pickup", tostring(sideCam))
end
hook.Add("PickupGiven", "zz_yard_intro", function(id)
  sideCamera(id)
  local st = vehicle.state(id)
  log("keys given at f%d: pickup %s at %s yaw %.0f, S.vehicles.pickup %s", f, tostring(id), tostring(st and st.pos), st and st.yaw or 0,
      tostring(S.vehicles and S.vehicles.pickup))
end)
hook.Add("HelmetGiven", "zz_yard_intro", function() log("helmet given at f%d (S.helmet %s)", f, tostring(S.helmet)) end)
hook.Add("Think", "zz_yard_intro", function()
  f = f + 1
  if f == 20 then
    S.level, S.foremanGone, S.yardAccess, S.yardIntroDone, S.helmet = 2, true, true, nil, nil
    shared.yard.enter()
  end
  local spot = shared.yardIntro.spot and shared.yardIntro.spot()
  if f == 40 then log("Leo at %s", tostring(spot)) end
  if not spot or f < 60 then return end
  if phase == "go" then
    local d = Vec(spot.x - player.position().x, 0, spot.z - player.position().z)
    if d:length() < 1.8 or f > 600 then
      player.steer(nil)
      log("by Leo at f%d (%.1f m)", f, d:length())
      shared.yardIntro.press()
      phase, at = "talk", f
    else
      player.steer(d:normalized())
    end
  elseif phase == "talk" and (f - at) % 150 == 0 then
    if S.yardIntroDone then
      log("done at f%d: S.yardIntroDone %s, S.helmet %s", f, tostring(S.yardIntroDone), tostring(S.helmet))
      local id = shared.pickup and shared.pickup.id and shared.pickup.id()
      local paint = id and vehicle.paint and vehicle.paint(id)
      local c = shared.carts and shared.carts[1]
      local cs = c and cart.state(c.id)
      local st = id and vehicle.state(id)
      log("pickup %s: paint main %s (worn %s); barrow at %s, %.1f m from the pickup, %.2f m over it",
          tostring(id), tostring(paint and paint.main), tostring(S.pickupWorn), tostring(cs and cs.pos),
          (cs and st) and Vec(cs.pos.x - st.pos.x, 0, cs.pos.z - st.pos.z):length() or -1, (cs and st) and cs.pos.y - st.pos.y or -99)
      phase, at = "away", f
      if camera and camera.release then camera.release() end
    else
      shared.yardIntro.press()
    end
  end
  if phase == "away" then -- walk 25 m along the yard toward its computer (+x, on the yard's ground): Leo goes
    local d = Vec(player.position().x - spot.x, 0, player.position().z - spot.z)
    if d:length() > 25 or f - at > 600 then
      player.steer(nil)
      log("%.0f m from Leo at f%d: he has gone %s", d:length(), f, tostring(shared.yardIntro.gone and shared.yardIntro.gone()))
      phase = "done"
    else
      player.steer(Vec(1, 0, 0))
    end
  end
end)
