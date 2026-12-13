-- yard_intro.lua (test, G427): level 2, the foreman gone from the first house: at the yard Leo waits 2.6 m in front of you.
-- You walk up to him, press E, and E again for each line; the last one hands you the helmet. TEST lines: where he
-- stands, each line and its frame, the helmet, done. tests/run.sh yard_intro 1400
local f, S = 0, shared.state
local phase, at = "go", 0
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
hook.Add("YardIntro", "zz_yard_intro", function(n) log("Leo's line %d at f%d", n, f) end)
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
      phase = "done"
    else
      shared.yardIntro.press()
    end
  end
end)
